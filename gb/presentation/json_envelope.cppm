// SPDX-License-Identifier: Apache-2.0

/// \file json_envelope.cppm
/// \brief Internal Glaze JSON envelope and combat-event serialization helpers
/// for `gb.presentation` implementation units.

export module gb.presentation.json;

import glaze.json;
import gb.repositories.glaze;
import std;

export namespace GB::presentation {

/// Wire-protocol JSON envelope wrapping a typed command result, view model, or
/// asynchronous domain event without copying the payload.
template <typename T>
struct JsonEnvelope {
  std::string_view type;
  const T* data{nullptr};
};

/// Glaze serialization options for wire-protocol JSON envelopes, escaping C0
/// control characters (`0x00`–`0x1F`) to valid RFC 8259 sequences.
struct JsonEnvelopeOpts : glz::opts {
  bool escape_control_characters = true;
};

/// Serializes `data` into a newline-delimited JSON envelope:
/// `{"type":"<type>","data":<json>}\n`.
/// Uses a single named return variable (`out`) for guaranteed NRVO.
template <typename T>
[[nodiscard]] std::string render_json_envelope(std::string_view type,
                                               const T& data) {
  std::string out;
  const JsonEnvelope<T> envelope{.type = type, .data = &data};
  if (const auto ec = glz::write<JsonEnvelopeOpts{}>(envelope, out); !ec) {
    out.push_back('\n');
  }
  return out;
}

/// Canonical envelope payload for transient combat mechanics ("type":
/// "combat_event").
template <typename Detail>
struct CombatEventView {
  std::string kind;
  std::string summary;
  Detail detail{};
};

/// Formats a transient combat mechanics result into the canonical
/// "combat_event" JSON stanza.
template <typename Detail>
[[nodiscard]] std::string render_json_combat_event(std::string_view kind,
                                                   std::string_view summary,
                                                   const Detail& detail) {
  return render_json_envelope("combat_event",
                              CombatEventView<Detail>{
                                  .kind = std::string(kind),
                                  .summary = std::string(summary),
                                  .detail = detail,
                              });
}

}  // namespace GB::presentation
