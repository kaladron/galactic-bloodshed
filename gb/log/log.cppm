// SPDX-License-Identifier: Apache-2.0

/// \file log.cppm
/// \brief Zero-dependency Tier 1 structured logger writing UTC records
/// (systemd-journald priority-prefixed or plain text) to stderr or a
/// redirected stream.

export module gb.log;

import std;

export namespace GB::log {

/// Severity levels mapped to systemd-journald / syslog priority prefixes.
enum class Level : std::uint8_t {
  Info,
  Warn,
  Error,
  Fatal,
};

/// Wire prefix formatting for emitted log records.
enum class RecordFormat : std::uint8_t {
  Journald,  ///< Prepend `<N>` systemd-journald priority prefix (stderr)
  Plain,     ///< Omit `<N>` prefix for plain-text log files
};

/// Return the systemd-journald priority prefix (`<6>`, `<4>`, `<3>`, `<2>`).
[[nodiscard]] constexpr std::string_view journald_prefix(Level level) noexcept {
  switch (level) {
    case Level::Info:
      return "<6>";
    case Level::Warn:
      return "<4>";
    case Level::Error:
      return "<3>";
    case Level::Fatal:
      break;
  }
  return "<2>";
}

/// Return the human-readable bracketed severity label.
[[nodiscard]] constexpr std::string_view level_label(Level level) noexcept {
  switch (level) {
    case Level::Info:
      return "[INFO]";
    case Level::Warn:
      return "[WARN]";
    case Level::Error:
      return "[ERROR]";
    case Level::Fatal:
      break;
  }
  return "[FATAL]";
}

namespace detail {

[[nodiscard]] inline bool is_control_byte(char ch) noexcept {
  const auto byte = static_cast<unsigned char>(ch);
  return byte < 0x20U || byte == 0x7FU;
}

// Escape ASCII control bytes so untrusted text cannot forge extra log lines or
// emit terminal escape sequences.
[[nodiscard]] inline std::string escape_control_bytes(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  for (const char ch : text) {
    if (ch == '\n') {
      out += "\\n";
    } else if (ch == '\r') {
      out += "\\r";
    } else if (ch == '\t') {
      out += "\\t";
    } else if (is_control_byte(ch)) {
      std::format_to(std::back_inserter(out), "\\x{:02x}",
                     static_cast<unsigned char>(ch));
    } else {
      out.push_back(ch);
    }
  }
  return out;
}

struct SinkState {
  std::ostream* stream{&std::cerr};
  RecordFormat format{RecordFormat::Journald};
};

inline SinkState& active_sink() noexcept {
  static thread_local SinkState state{};
  return state;
}

}  // namespace detail

/// Format a complete newline-terminated log record for an explicit UTC time,
/// escaping any embedded ASCII control characters.
[[nodiscard]] inline std::string
format_record(Level level, std::chrono::sys_seconds timestamp,
              std::string_view message,
              RecordFormat format = RecordFormat::Journald) {
  if (message.ends_with('\n')) {
    message.remove_suffix(1);
  }
  const std::string_view prefix =
      (format == RecordFormat::Journald) ? journald_prefix(level) : "";
  if (std::ranges::any_of(message, detail::is_control_byte)) {
    return std::format("{}{:%FT%TZ} {} {}\n", prefix, timestamp,
                       level_label(level),
                       detail::escape_control_bytes(message));
  }
  return std::format("{}{:%FT%TZ} {} {}\n", prefix, timestamp,
                     level_label(level), message);
}

/// RAII guard temporarily redirecting current-thread log output to a stream.
class ScopedSink {
public:
  explicit ScopedSink(std::ostream& stream,
                      RecordFormat format = RecordFormat::Journald) noexcept
      : previous_(std::exchange(detail::active_sink(), {&stream, format})) {}

  ~ScopedSink() {
    detail::active_sink() = previous_;
  }

  ScopedSink(const ScopedSink&) =
      delete ("ScopedSink is a stack-scoped log redirect guard");
  ScopedSink& operator=(const ScopedSink&) =
      delete ("ScopedSink is a stack-scoped log redirect guard");

private:
  detail::SinkState previous_;
};

/// Emit a single pre-formatted record atomically and flush the active sink.
inline void write_line(Level level, std::string_view message,
                       std::chrono::sys_seconds timestamp =
                           std::chrono::floor<std::chrono::seconds>(
                               std::chrono::system_clock::now())) {
  const detail::SinkState& sink = detail::active_sink();
  const std::string line =
      format_record(level, timestamp, message, sink.format);
  sink.stream->write(line.data(), static_cast<std::streamsize>(line.size()));
  sink.stream->flush();
}

/// Log an informational daemon event (`<6>` / `[INFO]`).
template <typename... Args>
void info(std::format_string<Args...> fmt, Args&&... args) {
  write_line(Level::Info, std::format(fmt, std::forward<Args>(args)...));
}

/// Log a warning or recoverable invariant anomaly (`<4>` / `[WARN]`).
template <typename... Args>
void warn(std::format_string<Args...> fmt, Args&&... args) {
  write_line(Level::Warn, std::format(fmt, std::forward<Args>(args)...));
}

/// Log an operational error (`<3>` / `[ERROR]`).
template <typename... Args>
void error(std::format_string<Args...> fmt, Args&&... args) {
  write_line(Level::Error, std::format(fmt, std::forward<Args>(args)...));
}

/// Log an unrecoverable fatal crash condition (`<2>` / `[FATAL]`).
template <typename... Args>
void fatal(std::format_string<Args...> fmt, Args&&... args) {
  write_line(Level::Fatal, std::format(fmt, std::forward<Args>(args)...));
}

}  // namespace GB::log
