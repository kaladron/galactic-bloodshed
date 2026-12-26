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
    : socket_(std::move(socket)), entity_manager_(em), registry_(registry) {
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

GameObj& Session::authenticate(player_t player, governor_t governor, bool god) {
  if (authenticated()) {
    throw std::logic_error("Session is already authenticated");
  }
  if (player <= 0) {
    throw std::invalid_argument(
        "Session::authenticate requires positive player ID");
  }
  // Validate race existence before emplacing so a throwing GameObj constructor
  // cannot leave state_ valueless_by_exception.
  std::ignore = entity_manager_.peek_race(player);
  const PreLoginPrefs prefs = *std::get_if<PreLoginPrefs>(&state_);
  auto& g =
      state_.emplace<GameObj>(entity_manager_, registry_, player, governor);
  g.set_ui_mode(prefs.ui_mode);
  g.set_color(prefs.color);
  g.set_god(god);
  return g;
}

void Session::request_terminal_type() {
  if (ui_mode() == UiMode::JSON || disconnected_ || ttype_do_sent_) {
    return;
  }
  ttype_do_sent_ = true;
  out_buffer_.append("\xff\xfd\x18", 3);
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
constexpr unsigned char telnet_se = 0xF0;
constexpr unsigned char telnet_sb = 0xFA;
constexpr unsigned char telnet_will = 0xFB;
constexpr unsigned char telnet_wont = 0xFC;
constexpr unsigned char telnet_do = 0xFD;
constexpr unsigned char telnet_dont = 0xFE;
constexpr unsigned char telnet_iac = 0xFF;
constexpr unsigned char telnet_opt_ttype = 0x18;
constexpr unsigned char telnet_ttype_is = 0x00;

[[nodiscard]] constexpr bool is_telnet_option_cmd(unsigned char cmd) noexcept {
  return cmd == telnet_will || cmd == telnet_wont || cmd == telnet_do ||
         cmd == telnet_dont;
}

[[nodiscard]] constexpr bool in_range(unsigned char byte, unsigned char lo,
                                      unsigned char hi) noexcept {
  return byte >= lo && byte <= hi;
}

[[nodiscard]] constexpr bool is_utf8_cont(unsigned char byte) noexcept {
  return (byte & 0xC0U) == 0x80U;
}

[[nodiscard]] constexpr bool is_valid_utf8_2(std::string_view text) noexcept {
  return text.size() >= 2U && is_utf8_cont(static_cast<unsigned char>(text[1]));
}

[[nodiscard]] constexpr bool is_valid_utf8_3(std::string_view text) noexcept {
  if (text.size() < 3U) return false;
  const auto b0 = static_cast<unsigned char>(text[0]);
  const auto b1 = static_cast<unsigned char>(text[1]);
  const auto b2 = static_cast<unsigned char>(text[2]);
  const unsigned char lo = (b0 == 0xE0U) ? 0xA0U : 0x80U;
  const unsigned char hi = (b0 == 0xEDU) ? 0x9FU : 0xBFU;
  return in_range(b1, lo, hi) && is_utf8_cont(b2);
}

[[nodiscard]] constexpr bool is_valid_utf8_4(std::string_view text) noexcept {
  if (text.size() < 4U) return false;
  const auto b0 = static_cast<unsigned char>(text[0]);
  const auto b1 = static_cast<unsigned char>(text[1]);
  const auto b2 = static_cast<unsigned char>(text[2]);
  const auto b3 = static_cast<unsigned char>(text[3]);
  const unsigned char lo = (b0 == 0xF0U) ? 0x90U : 0x80U;
  const unsigned char hi = (b0 == 0xF4U) ? 0x8FU : 0xBFU;
  return in_range(b1, lo, hi) && is_utf8_cont(b2) && is_utf8_cont(b3);
}

// Returns the byte length of a valid RFC 3629 UTF-8 scalar value at the start
// of a non-empty view, or 0 if the leading sequence is malformed or truncated.
[[nodiscard]] constexpr std::size_t
utf8_sequence_length(std::string_view text) noexcept {
  const auto lead = static_cast<unsigned char>(text[0]);
  if (lead < 0x80U) return 1U;
  if (in_range(lead, 0xC2U, 0xDFU)) return is_valid_utf8_2(text) ? 2U : 0U;
  if (in_range(lead, 0xE0U, 0xEFU)) return is_valid_utf8_3(text) ? 3U : 0U;
  if (in_range(lead, 0xF0U, 0xF4U)) return is_valid_utf8_4(text) ? 4U : 0U;
  return 0U;
}

// Matches C0 (U+0000..U+001F), DEL (U+007F), and C1 (U+0080..U+009F) controls.
[[nodiscard]] constexpr bool is_control_scalar(std::string_view seq,
                                               std::size_t len) noexcept {
  if (len == 1U) {
    return !in_range(static_cast<unsigned char>(seq[0]), 0x20U, 0x7EU);
  }
  if (len == 2U) {
    return static_cast<unsigned char>(seq[0]) == 0xC2U &&
           static_cast<unsigned char>(seq[1]) <= 0x9FU;
  }
  return false;
}

[[nodiscard]] std::string sanitize_wire_line(std::string_view raw) {
  std::string clean;
  clean.reserve(raw.size());
  std::size_t pos = 0;
  while (pos < raw.size()) {
    const std::string_view rest = raw.substr(pos);
    const std::size_t len = utf8_sequence_length(rest);
    if (len == 0U) {
      // Drop malformed bytes one at a time so adjacent valid text survives.
      ++pos;
      continue;
    }
    if (!is_control_scalar(rest, len)) {
      clean.append(rest.substr(0, len));
    }
    pos += len;
  }
  return clean;
}
}  // namespace

std::string Session::process_telnet_sequences(std::string_view raw) {
  // Fast path only when not already inside a split Telnet sequence.
  if (telnet_state_ == TelnetState::Data &&
      raw.find(static_cast<char>(telnet_iac)) == std::string_view::npos) {
    return std::string(raw);
  }

  std::string clean;
  clean.reserve(raw.size());
  for (char ch : raw) {
    process_telnet_byte(static_cast<unsigned char>(ch), clean);
  }
  return clean;
}

void Session::process_telnet_byte(unsigned char byte, std::string& clean) {
  switch (telnet_state_) {
    case TelnetState::Data:
      if (byte == telnet_iac) {
        telnet_state_ = TelnetState::Iac;
      } else {
        clean.push_back(static_cast<char>(byte));
      }
      return;
    case TelnetState::Iac:
      handle_telnet_iac(byte, clean);
      return;
    case TelnetState::IacOption:
      if (telnet_command_ == telnet_will && byte == telnet_opt_ttype &&
          ui_mode() != UiMode::JSON && !ttype_send_sent_) {
        ttype_send_sent_ = true;
        ttype_do_sent_ = true;
        queue_for_write(std::string("\xff\xfa\x18\x01\xff\xf0", 6));
      }
      telnet_command_ = 0;
      telnet_state_ = TelnetState::Data;
      return;
    case TelnetState::Subnegotiation:
      if (byte == telnet_iac) {
        telnet_state_ = TelnetState::SubnegotiationIac;
      } else {
        handle_telnet_subneg_byte(byte);
      }
      return;
    case TelnetState::SubnegotiationIac:
      handle_telnet_subneg_iac(byte);
      return;
  }
}

void Session::handle_telnet_iac(unsigned char byte, std::string& clean) {
  if (byte == telnet_iac) {
    clean.push_back(static_cast<char>(telnet_iac));
    telnet_state_ = TelnetState::Data;
    return;
  }
  if (is_telnet_option_cmd(byte)) {
    telnet_command_ = byte;
    telnet_state_ = TelnetState::IacOption;
    return;
  }
  if (byte == telnet_sb) {
    telnet_subneg_buffer_.clear();
    telnet_subneg_overflow_ = false;
    telnet_state_ = TelnetState::Subnegotiation;
    return;
  }
  // Two-byte Telnet command (e.g. NOP, GA, AYT): consume and return to data.
  telnet_state_ = TelnetState::Data;
}

void Session::handle_telnet_subneg_byte(unsigned char byte) {
  if (telnet_subneg_buffer_.size() < max_telnet_subneg_len) {
    telnet_subneg_buffer_.push_back(static_cast<char>(byte));
  } else {
    telnet_subneg_overflow_ = true;
  }
}

void Session::handle_telnet_subneg_iac(unsigned char byte) {
  if (byte == telnet_se) {
    finish_telnet_subnegotiation();
    telnet_state_ = TelnetState::Data;
    return;
  }
  if (byte == telnet_iac) {
    handle_telnet_subneg_byte(telnet_iac);
    telnet_state_ = TelnetState::Subnegotiation;
    return;
  }
  // Ignore embedded two-byte Telnet command inside subnegotiation (RFC 854).
  telnet_state_ = TelnetState::Subnegotiation;
}

void Session::finish_telnet_subnegotiation() {
  if (!telnet_subneg_overflow_ && telnet_subneg_buffer_.size() >= 2 &&
      static_cast<unsigned char>(telnet_subneg_buffer_[0]) ==
          telnet_opt_ttype &&
      static_cast<unsigned char>(telnet_subneg_buffer_[1]) == telnet_ttype_is) {
    terminal_type_.assign(telnet_subneg_buffer_.data() + 2,
                          telnet_subneg_buffer_.size() - 2);
    terminal_capabilities_ =
        GB::presentation::detect_terminal_capabilities(terminal_type_);
    set_color(terminal_capabilities_.color);
    ttype_do_sent_ = true;
  }
  telnet_subneg_buffer_.clear();
  telnet_subneg_overflow_ = false;
}

bool Session::enqueue_complete_lines() {
  constexpr auto max_command_len = static_cast<std::size_t>(MAX_COMMAND_LEN);
  for (auto newline_pos = line_buffer_.find('\n');
       newline_pos != std::string::npos;
       newline_pos = line_buffer_.find('\n')) {
    if (input_queue_.size() >= MAX_INPUT_QUEUE_SIZE) {
      GB::log::warn("Disconnecting flooding client (input queue overflow)");
      disconnect();
      return false;
    }

    std::string_view raw =
        std::string_view(line_buffer_).substr(0, newline_pos);
    if (raw.ends_with('\r')) {
      raw.remove_suffix(1);
    }
    // Enforce MAX_COMMAND_LEN before stripping so oversized control-byte lines
    // still disconnect instead of shrinking to empty.
    if (raw.size() > max_command_len) {
      GB::log::warn("Disconnecting client (command exceeds MAX_COMMAND_LEN)");
      line_buffer_.erase(0, newline_pos + 1);
      disconnect();
      return false;
    }

    std::string line = sanitize_wire_line(raw);
    line_buffer_.erase(0, newline_pos + 1);
    if (!line.empty()) {
      input_queue_.push_back(std::move(line));
    }
  }

  // Allow one extra trailing '\r' in an unterminated line so a split '\r\n'
  // terminating an exact MAX_COMMAND_LEN command stays buffered.
  const std::size_t max_unterminated =
      max_command_len + (line_buffer_.ends_with('\r') ? 1U : 0U);
  if (line_buffer_.size() > max_unterminated) {
    GB::log::warn("Disconnecting client (command exceeds MAX_COMMAND_LEN)");
    line_buffer_.clear();
    disconnect();
    return false;
  }
  return true;
}

bool Session::feed_input_bytes(std::string_view raw) {
  if (disconnected_) return false;
  line_buffer_.append(process_telnet_sequences(raw));
  return enqueue_complete_lines();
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

        if (feed_input_bytes(
                std::string_view(read_chunk_.data(), bytes_transferred))) {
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
      const std::string remaining = std::exchange(out_buffer_, {});
      // Best-effort single non-blocking flush so a stalled peer with a full
      // socket buffer cannot block io_context on disconnect.
      if (!socket_.non_blocking(true, ec)) {
        (void)socket_.write_some(asio::buffer(remaining), ec);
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
