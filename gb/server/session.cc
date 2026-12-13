// SPDX-License-Identifier: Apache-2.0

/// \file session.cc
/// \brief Client session connection and async I/O implementation.

module;

import asio;
import gb.log;
import gb.presentation;
import std;

module session;

std::shared_ptr<Session> Session::create(asio::ip::tcp::socket socket,
                                         EntityManager& em,
                                         SessionRegistry& registry) {
  return std::make_shared<Session>(PrivateToken{}, std::move(socket), em,
                                   registry);
}

Session::Session(PrivateToken, asio::ip::tcp::socket socket, EntityManager& em,
                 SessionRegistry& registry)
    : socket_(std::move(socket)), game_obj_(em, registry) {
  // Log connection (get peer address)
  asio::error_code ec;
  auto endpoint = socket_.remote_endpoint(ec);
  if (!ec) {
    GB::log::info("NEW CONNECTION from {}", endpoint.address().to_string());
  }
}

void Session::start() {
  do_read();
}

void Session::send(std::string_view message) {
  if (ui_mode() != UiMode::JSON) {
    out_buffer_.append(message);
    return;
  }

  while (!message.empty()) {
    const auto nl_pos = message.find('\n');
    std::string_view line = (nl_pos == std::string_view::npos)
                                ? message
                                : message.substr(0, nl_pos);
    if (!line.empty() && line.back() == '\r') {
      line.remove_suffix(1);
    }

    out_buffer_.append(GB::presentation::render_json_message(
        GB::presentation::make_output_message(std::string(line))));

    if (nl_pos == std::string_view::npos) {
      break;
    }
    message.remove_prefix(nl_pos + 1);
  }
}

void Session::send_json(std::string_view ndjson) {
  out_buffer_.append(ndjson);
}

void Session::send(const OutputBuffer& buffer) {
  if (ui_mode() != UiMode::JSON) {
    out_buffer_.append(buffer.view());
    return;
  }
  for (const auto& span : buffer.spans()) {
    const std::string_view text = buffer.span_view(span);
    if (span.is_json) {
      send_json(text);
    } else {
      send(text);
    }
  }
}

namespace {
struct ByteReader {
  std::string_view rem;

  [[nodiscard]] bool empty() const noexcept {
    return rem.empty();
  }
  [[nodiscard]] std::size_t size() const noexcept {
    return rem.size();
  }

  [[nodiscard]] std::optional<unsigned char>
  peek(std::size_t offset = 0) const noexcept {
    if (offset >= rem.size()) return std::nullopt;
    return static_cast<unsigned char>(rem[offset]);
  }

  void consume(std::size_t count = 1) noexcept {
    rem.remove_prefix(std::min(count, rem.size()));
  }
};
}  // namespace

std::string Session::process_telnet_sequences(std::string_view raw) {
  static constexpr unsigned char TELNET_IAC = 0xFF;
  static constexpr unsigned char TELNET_SB = 0xFA;
  static constexpr unsigned char TELNET_WILL = 0xFB;
  static constexpr unsigned char TELNET_WONT = 0xFC;
  static constexpr unsigned char TELNET_DO = 0xFD;
  static constexpr unsigned char TELNET_DONT = 0xFE;
  static constexpr unsigned char TELNET_OPT_TTYPE = 0x18;
  static constexpr unsigned char TELNET_TTYPE_IS = 0x00;

  if (raw.find(static_cast<char>(TELNET_IAC)) == std::string_view::npos) {
    return std::string(raw);
  }

  std::string clean;
  clean.reserve(raw.size());
  ByteReader reader{raw};

  while (!reader.empty()) {
    const auto byte = *reader.peek(0);
    if (byte != TELNET_IAC) {
      clean.push_back(static_cast<char>(byte));
      reader.consume(1);
      continue;
    }

    if (reader.size() < 2) {
      // Trailing lone IAC
      reader.consume(1);
      break;
    }

    const auto cmd = *reader.peek(1);
    if (cmd == TELNET_IAC) {
      clean.push_back(static_cast<char>(TELNET_IAC));
      reader.consume(2);
      continue;
    }

    if (cmd == TELNET_WILL || cmd == TELNET_WONT || cmd == TELNET_DO ||
        cmd == TELNET_DONT) {
      if (reader.size() >= 3) {
        const auto opt = *reader.peek(2);
        if (cmd == TELNET_WILL && opt == TELNET_OPT_TTYPE) {
          queue_for_write(std::string("\xff\xfa\x18\x01\xff\xf0", 6));
        }
        reader.consume(3);
      } else {
        reader.consume(reader.size());
      }
      continue;
    }

    if (cmd == TELNET_SB) {
      constexpr std::string_view iac_se{"\xff\xf0", 2};
      const auto se_pos = reader.rem.find(iac_se);
      if (se_pos == std::string_view::npos) {
        // Unterminated IAC SB: consume remaining bytes without updating
        // terminal type
        reader.consume(reader.size());
        continue;
      }

      if (se_pos >= 4 && *reader.peek(2) == TELNET_OPT_TTYPE &&
          *reader.peek(3) == TELNET_TTYPE_IS) {
        terminal_type_.assign(reader.rem.substr(4, se_pos - 4));
        terminal_capabilities_ =
            GB::presentation::detect_terminal_capabilities(terminal_type_);
        game_obj_.set_color(terminal_capabilities_.color);
      }

      reader.consume(se_pos + iac_se.size());
      continue;
    }

    reader.consume(2);
  }

  return clean;
}

bool Session::enqueue_complete_lines() {
  for (auto newline_pos = line_buffer_.find('\n');
       newline_pos != std::string::npos;
       newline_pos = line_buffer_.find('\n')) {
    if (input_queue_.size() >= MAX_INPUT_QUEUE_SIZE) {
      GB::log::warn("Disconnecting flooding client (input queue overflow)");
      disconnect();
      return false;
    }

    std::string line = line_buffer_.substr(0, newline_pos);
    line_buffer_.erase(0, newline_pos + 1);

    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    if (line.size() > MAX_COMMAND_LEN) {
      GB::log::warn("Disconnecting client (command exceeds MAX_COMMAND_LEN)");
      disconnect();
      return false;
    }
    if (!line.empty()) {
      input_queue_.push_back(std::move(line));
    }
  }
  return true;
}

void Session::do_read() {
  auto self = shared_from_this();
  socket_.async_read_some(
      asio::buffer(read_chunk_),
      [this, self](asio::error_code ec, std::size_t bytes_transferred) {
        if (ec) {
          disconnect();
          return;
        }

        line_buffer_.append(process_telnet_sequences(
            std::string_view(read_chunk_.data(), bytes_transferred)));
        if (enqueue_complete_lines()) {
          do_read();
        }
      });
}

bool Session::has_pending_output() const {
  return !out_buffer_.empty();
}

std::size_t Session::write_queue_size() const {
  return std::ranges::fold_left(
      write_queue_, std::size_t{0},
      [](std::size_t total, const std::string& s) noexcept {
        return total + s.size();
      });
}

void Session::flush_to_network() {
  if (!has_pending_output()) return;

  // Check for slow client - if queue is too large, disconnect
  if (write_queue_size() > MAX_WRITE_QUEUE_SIZE) {
    GB::log::warn("Disconnecting slow client (queue overflow)");
    disconnect();
    return;
  }

  queue_for_write(std::exchange(out_buffer_, {}));
}

void Session::queue_for_write(std::string content) {
  bool was_empty = write_queue_.empty();
  write_queue_.push_back(std::move(content));
  if (was_empty && !writing_) {
    do_write();
  }
}

void Session::do_write() {
  if (write_queue_.empty()) {
    writing_ = false;
    return;
  }
  writing_ = true;
  auto self = shared_from_this();
  asio::async_write(socket_, asio::buffer(write_queue_.front()),
                    [this, self](asio::error_code ec, std::size_t) {
                      if (ec) {
                        disconnect();
                        return;
                      }
                      write_queue_.pop_front();
                      do_write();  // Continue with next message or stop
                    });
}

void Session::disconnect() {
  if (disconnected_) return;
  disconnected_ = true;
  if (socket_.is_open()) {
    asio::error_code ec;
    if (has_pending_output()) {
      std::string remaining = std::exchange(out_buffer_, {});
      std::size_t offset = 0;
      while (offset < remaining.size() && !ec) {
        offset += socket_.write_some(
            asio::buffer(remaining.data() + offset, remaining.size() - offset),
            ec);
      }
    }
    // Errors during disconnect are ignored - socket may already be closed
    (void)socket_.shutdown(asio::ip::tcp::socket::shutdown_both, ec);
    (void)socket_.close(ec);
  }
}

std::string Session::pop_input() {
  if (input_queue_.empty()) return "";
  std::string line = std::move(input_queue_.front());
  input_queue_.pop_front();
  return line;
}
