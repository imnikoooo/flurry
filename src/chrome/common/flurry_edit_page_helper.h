// Copyright 2026 The Flurry Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_COMMON_FLURRY_EDIT_PAGE_HELPER_H_
#define CHROME_COMMON_FLURRY_EDIT_PAGE_HELPER_H_

#include <string>
#include <string_view>

#include "base/files/file_path.h"
#include "ui/base/accelerators/accelerator.h"
#include "ui/events/keycodes/keyboard_codes.h"

namespace flurry {

inline constexpr char kDefaultEditPageShortcut[] = "Ctrl+Shift+E";

struct ParsedEditPageShortcut {
  bool ctrl = false;
  bool shift = false;
  bool alt = false;
  ui::KeyboardCode key_code = ui::VKEY_UNKNOWN;
  std::string key_token;
};

// Returns the path to flurry_shortcuts.json inside the profile directory.
base::FilePath GetShortcutsFilePath(const base::FilePath& profile_path);

// Normalizes a raw shortcut string into canonical form (e.g. "Ctrl+Shift+E"),
// or returns empty string if invalid.
std::string NormalizeEditPageShortcut(std::string_view raw_shortcut);

// Parses a canonical or raw shortcut string. Returns false if invalid.
bool ParseEditPageShortcut(std::string_view shortcut,
                           ParsedEditPageShortcut* out);

// Loads the Edit Page Text shortcut from memory cache / flurry_shortcuts.json.
std::string LoadEditPageShortcut(const base::FilePath& profile_path);

// Saves the normalized shortcut to flurry_shortcuts.json and updates the cache.
// Returns the normalized saved shortcut (or default if invalid).
std::string SaveEditPageShortcut(const base::FilePath& profile_path,
                                 std::string_view raw_shortcut);

// Returns true if |accelerator| matches the configured Edit Page Text shortcut
// for |profile_path|.
bool MatchesEditPageShortcut(const base::FilePath& profile_path,
                             const ui::Accelerator& accelerator);

// Returns the conflicting built-in browser shortcut description if
// |shortcut| collides with a common built-in shortcut, or empty string.
std::string GetEditPageShortcutConflict(std::string_view shortcut);

struct BurnerEmailConfig {
  bool enabled = true;
  std::string provider = "builtin";  // builtin | ddg | addy | simplelogin | custom
  std::string custom_domain;
  std::string api_token;
};

std::string NormalizeBurnerProvider(std::string_view provider);

BurnerEmailConfig LoadBurnerEmailConfig(const base::FilePath& profile_path);

BurnerEmailConfig SaveBurnerEmailConfig(const base::FilePath& profile_path,
                                        const BurnerEmailConfig& config);

bool LoadVirusTotalDisclaimerAccepted(const base::FilePath& profile_path);

void SaveVirusTotalDisclaimerAccepted(const base::FilePath& profile_path,
                                      bool accepted);

// Builds the Shadow-DOM toggle script for Edit Page Text (Safe Edit Mode),
// binding |shortcut| and sending lifecycle signals with |ipc_token|.
std::u16string BuildEditPageTextScript(std::string_view shortcut,
                                       std::string_view ipc_token = "");

}  // namespace flurry

#endif  // CHROME_COMMON_FLURRY_EDIT_PAGE_HELPER_H_
