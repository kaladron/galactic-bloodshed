// SPDX-License-Identifier: Apache-2.0

/// \file session_stream_fuzz.cc
/// \brief libFuzzer harness for Session Telnet decoding, line framing, and
/// wire-line sanitization.

import asio;
import dallib;
import gb.entities;
import gb.log;
import gb.services;
import session;
import std;

namespace {

struct NullStreamBuf final : std::streambuf {
  int overflow(int ch) override {
    return ch;
  }
};

struct FuzzEnv {
  NullStreamBuf null_buf;
  std::ostream null_out{&null_buf};
  GB::log::ScopedSink sink{null_out};
  Database db{":memory:"};
  EntityManager em{db};
  NullSessionRegistry reg;

  FuzzEnv() {
    initialize_schema(db);
  }
};

void verify_sanitized_line(std::string_view line) {
  if (line.empty() || line.size() > static_cast<std::size_t>(MAX_COMMAND_LEN)) {
    std::abort();
  }
  for (const char ch : line) {
    const auto byte = static_cast<unsigned char>(ch);
    if (byte < 0x20U || byte == 0x7fU) {
      std::abort();
    }
  }
}

void run_session(FuzzEnv& env, std::string_view input, std::size_t chunk_size) {
  asio::io_context io;
  asio::ip::tcp::socket sock(io);
  auto sess = Session::create(std::move(sock), env.em, env.reg);
  for (std::size_t offset = 0; offset < input.size(); offset += chunk_size) {
    const bool keep_reading =
        sess->feed_input_bytes(input.substr(offset, chunk_size));
    while (sess->has_pending_input()) {
      verify_sanitized_line(sess->pop_input());
    }
    if (!keep_reading) {
      break;
    }
  }
  while (sess->has_pending_input()) {
    verify_sanitized_line(sess->pop_input());
  }
  io.poll();
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size) {
  static FuzzEnv env;
  if (size == 0) {
    return 0;
  }
  const std::size_t chunk_size = (data[0] % 31U) + 1U;
  const std::string_view payload(reinterpret_cast<const char*>(data + 1),
                                 size - 1);
  run_session(env, payload, payload.empty() ? 1U : payload.size());
  run_session(env, payload, chunk_size);
  return 0;
}
