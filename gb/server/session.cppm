// SPDX-License-Identifier: Apache-2.0

/// \file session.cppm
/// \brief Client session management for the game server
///
/// Part of the Service Layer. Provides:
/// - Session: Individual client connection with async I/O
/// - SessionRegistry interface is in gblib (cross-cutting concern)

export module session;

import gb.entities;
import gb.services;
import gb.presentation.core;
import asio;
import std;

// SessionRegistry interface and helpers are in gblib as cross-cutting concerns
// Commands should import gblib to access them

/// Represents a single client connection
export class Session final : public std::enable_shared_from_this<Session> {
  struct PrivateToken {
    explicit PrivateToken() = default;
  };

public:
  [[nodiscard]] static std::shared_ptr<Session>
  create(asio::ip::tcp::socket socket, EntityManager& em,
         SessionRegistry& registry);

  Session(PrivateToken, asio::ip::tcp::socket socket, EntityManager& em,
          SessionRegistry& registry);
  ~Session() = default;

  // Non-copyable, non-movable (prevent socket duplication)
  Session(const Session&) = delete (
      "Session owns an active TCP socket; pass by shared_ptr or reference");
  Session& operator=(const Session&) = delete (
      "Session owns an active TCP socket; pass by shared_ptr or reference");
  Session(Session&&) = delete (
      "Session owns an active TCP socket; pass by shared_ptr or reference");
  Session& operator=(Session&&) = delete (
      "Session owns an active TCP socket; pass by shared_ptr or reference");

  /// Start async read loop
  void start();

  /// Send plain-text output (wrapped as `"message"` stanzas in `UiMode::JSON`).
  void send(std::string_view message);

  /// Send trusted server-serialized NDJSON stanzas directly without wrapping.
  void send_json(std::string_view ndjson);

  /// Send a typed `OutputBuffer`, preserving structured NDJSON spans vs plain
  /// text spans.
  void send(const OutputBuffer& buffer);

  /// Read-only view of buffered output awaiting flush to network
  [[nodiscard]] std::string_view pending_output() const noexcept {
    return out_buffer_;
  }

  /// Check if there's pending output to flush
  bool has_pending_output() const;

  /// Get total size of write queue
  std::size_t write_queue_size() const;

  /// Buffer RFC 1091 `IAC DO TTYPE` into pending output once for non-JSON
  /// sessions (no-op if disconnected, already requested, or already
  /// negotiated).
  void request_terminal_type();

  /// Flush output buffer to network (called by Server after commands)
  /// Disconnects client if write queue exceeds MAX_WRITE_QUEUE_SIZE (slow
  /// client)
  void flush_to_network();

  /// Graceful disconnect
  void disconnect();

  /// Check if this session has been disconnected and awaits reaping by Server
  [[nodiscard]] bool is_disconnected() const noexcept {
    return disconnected_;
  }

  // Connection state
  /// Check if this session has completed authentication and owns a `GameObj`.
  /// Remains true after `disconnect()` until the session is reaped so departure
  /// logging and Deity-departure broadcasts can inspect its identity.
  [[nodiscard]] bool authenticated() const noexcept {
    return std::holds_alternative<GameObj>(state_);
  }

  /// Check if this session is both authenticated and still open (not
  /// disconnected / awaiting reap).
  [[nodiscard]] bool is_active() const noexcept {
    return !disconnected_ && authenticated();
  }

  /// Transitions an unauthenticated session to an authenticated `GameObj`,
  /// carrying over pre-login `ui_mode` and `color` preferences. Throws
  /// `std::logic_error` if already authenticated, `std::invalid_argument` if
  /// `player <= 0`, or `EntityNotFoundError` if no race exists for `player`
  /// (leaving `state_` unchanged in all failure cases).
  GameObj& authenticate(player_t player, governor_t governor, bool god);

  [[nodiscard]] player_t player() const {
    return game_obj().player();
  }
  [[nodiscard]] governor_t governor() const {
    return game_obj().governor();
  }
  [[nodiscard]] player_t real_player() const {
    return game_obj().real_player();
  }
  [[nodiscard]] governor_t real_governor() const {
    return game_obj().real_governor();
  }
  [[nodiscard]] bool is_emulating() const {
    return game_obj().is_emulating();
  }
  [[nodiscard]] bool god() const {
    return game_obj().god();
  }
  [[nodiscard]] starnum_t snum() const {
    return game_obj().snum();
  }
  [[nodiscard]] planetnum_t pnum() const {
    return game_obj().pnum();
  }
  [[nodiscard]] shipnum_t shipno() const {
    return game_obj().shipno();
  }
  [[nodiscard]] ScopeLevel level() const {
    return game_obj().level();
  }
  [[nodiscard]] UiMode ui_mode() const noexcept {
    if (const auto* g = std::get_if<GameObj>(&state_)) {
      return g->ui_mode();
    }
    return std::get_if<PreLoginPrefs>(&state_)->ui_mode;
  }
  [[nodiscard]] bool color() const noexcept {
    if (const auto* g = std::get_if<GameObj>(&state_)) {
      return g->color();
    }
    return std::get_if<PreLoginPrefs>(&state_)->color;
  }
  [[nodiscard]] std::string_view terminal_type() const noexcept {
    return terminal_type_;
  }
  [[nodiscard]] GB::presentation::TerminalCapabilities
  terminal_capabilities() const noexcept {
    return terminal_capabilities_;
  }

  void set_ui_mode(UiMode mode) noexcept {
    if (auto* g = std::get_if<GameObj>(&state_)) {
      g->set_ui_mode(mode);
    } else {
      std::get_if<PreLoginPrefs>(&state_)->ui_mode = mode;
    }
  }
  void set_color(bool c) noexcept {
    if (auto* g = std::get_if<GameObj>(&state_)) {
      g->set_color(c);
    } else {
      std::get_if<PreLoginPrefs>(&state_)->color = c;
    }
  }

  /// Access the authenticated command execution context owned by this session.
  /// Throws `std::bad_variant_access` if called before `authenticate()`.
  [[nodiscard]] GameObj& game_obj() {
    return std::get<GameObj>(state_);
  }
  [[nodiscard]] const GameObj& game_obj() const {
    return std::get<GameObj>(state_);
  }

  // Access EntityManager for commands and pre-login authentication
  EntityManager& entity_manager() noexcept {
    return entity_manager_;
  }

  // Access SessionRegistry for cross-player notifications and login checks
  SessionRegistry& registry() noexcept {
    return registry_;
  }

  // Rate limiting
  int quota() const {
    return quota_;
  }
  void add_quota(int n) {
    quota_ = std::min(quota_ + n, COMMAND_BURST_SIZE);
  }
  void use_quota() {
    if (quota_ > 0) --quota_;
  }

  /// Ingest raw wire bytes through Telnet decoding, line splitting, and
  /// sanitization. Returns false if the session was disconnected (e.g. flood
  /// or line-length limit exceeded).
  bool feed_input_bytes(std::string_view raw);

  // Input queue access (for command processing)
  bool has_pending_input() const {
    return !input_queue_.empty();
  }
  std::string pop_input();
  void clear_pending_input() noexcept {
    input_queue_.clear();
  }

  // Last activity time (monotonic steady_clock)
  [[nodiscard]] std::chrono::steady_clock::time_point
  last_time() const noexcept {
    return last_time_;
  }
  void touch(std::chrono::steady_clock::time_point now =
                 std::chrono::steady_clock::now()) noexcept {
    last_time_ = now;
  }

private:
  struct PreLoginPrefs {
    UiMode ui_mode{UiMode::ASCII};
    bool color{false};
  };

  enum class TelnetState : std::uint8_t {
    Data,
    Iac,
    IacOption,
    Subnegotiation,
    SubnegotiationIac,
  };

  void do_read();
  void do_write();
  void queue_for_write(std::string content);  // Internal: add to write queue
  std::string process_telnet_sequences(std::string_view raw);
  void process_telnet_byte(unsigned char byte, std::string& clean);
  void handle_telnet_iac(unsigned char byte, std::string& clean);
  void handle_telnet_subneg_byte(unsigned char byte);
  void handle_telnet_subneg_iac(unsigned char byte);
  void finish_telnet_subnegotiation();
  bool enqueue_complete_lines();

  static constexpr std::size_t read_chunk_buffer_size =
      static_cast<std::size_t>(MAX_COMMAND_LEN) * 16;
  // RFC 1091 caps TTYPE names at 40 bytes; 128 bytes comfortably covers the
  // option/subcommand prefix and any real terminal name without unbounded
  // buffering on malformed subnegotiations.
  static constexpr std::size_t max_telnet_subneg_len = 128;

  asio::ip::tcp::socket socket_;
  std::array<char, read_chunk_buffer_size> read_chunk_{};
  std::string line_buffer_;
  std::string telnet_subneg_buffer_;
  TelnetState telnet_state_ = TelnetState::Data;
  unsigned char telnet_command_ = 0;
  bool telnet_subneg_overflow_ = false;
  bool ttype_do_sent_ = false;
  bool ttype_send_sent_ = false;
  std::string out_buffer_;               // Where send() writes go
  std::deque<std::string> write_queue_;  // Pending async writes (internal)
  std::deque<std::string> input_queue_;

  EntityManager& entity_manager_;
  SessionRegistry& registry_;
  // Pre-login connections hold only UI/color preferences until authenticate()
  // emplaces an authenticated GameObj in place (never valueless_by_exception).
  std::variant<PreLoginPrefs, GameObj> state_;
  std::string terminal_type_;
  GB::presentation::TerminalCapabilities terminal_capabilities_{};
  bool disconnected_ = false;
  bool writing_ = false;
  int quota_ = COMMAND_BURST_SIZE;
  std::chrono::steady_clock::time_point last_time_;
};
