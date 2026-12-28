// Copyright 2026 The Flurry Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_COMMON_FLURRY_PAGE_SCRIPTS_H_
#define CHROME_COMMON_FLURRY_PAGE_SCRIPTS_H_

#include <string>
#include <string_view>

namespace flurry {

// Builds the isolated-world script that detects <input type="email"> and
// email-like sign-up fields, injects a subtle inline trigger icon inside the
// field, and renders a live-polling burner inbox popup.
std::u16string BuildBurnerEmailScript(std::string_view ipc_token);

}  // namespace flurry

#endif  // CHROME_COMMON_FLURRY_PAGE_SCRIPTS_H_
