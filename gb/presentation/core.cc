// SPDX-License-Identifier: Apache-2.0

/// \file core.cc
/// \brief Out-of-line JSON envelope renderers for core presentation views.

module gb.presentation.core;

import gb.presentation.json;
import std;

namespace GB::presentation {

std::string render_json_message(const MessageView& vm) {
  return render_json_envelope("message", vm);
}

std::string render_json_error(const ErrorView& vm) {
  return render_json_envelope("error", vm);
}

}  // namespace GB::presentation
