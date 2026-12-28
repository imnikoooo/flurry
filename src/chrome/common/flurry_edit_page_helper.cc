// Copyright 2026 The Flurry Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/common/flurry_edit_page_helper.h"

#include <cctype>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/files/file_util.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/no_destructor.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/values.h"

namespace flurry {
namespace {

constexpr char kShortcutsFileName[] = "flurry_shortcuts.json";
constexpr char kEditPageShortcutJsonKey[] = "edit_page_text";

struct KeyMapping {
  const char* token;
  ui::KeyboardCode code;
};

constexpr KeyMapping kSpecialKeyMappings[] = {
    {"MINUS", ui::VKEY_OEM_MINUS},
    {"-", ui::VKEY_OEM_MINUS},
    {"EQUAL", ui::VKEY_OEM_PLUS},
    {"=", ui::VKEY_OEM_PLUS},
    {"[", ui::VKEY_OEM_4},
    {"]", ui::VKEY_OEM_6},
    {"\\", ui::VKEY_OEM_5},
    {";", ui::VKEY_OEM_1},
    {"'", ui::VKEY_OEM_7},
    {",", ui::VKEY_OEM_COMMA},
    {".", ui::VKEY_OEM_PERIOD},
    {"/", ui::VKEY_OEM_2},
    {"`", ui::VKEY_OEM_3},
    {"SPACE", ui::VKEY_SPACE},
    {"INSERT", ui::VKEY_INSERT},
    {"DELETE", ui::VKEY_DELETE},
    {"HOME", ui::VKEY_HOME},
    {"END", ui::VKEY_END},
    {"PAGEUP", ui::VKEY_PRIOR},
    {"PAGEDOWN", ui::VKEY_NEXT},
    {"TAB", ui::VKEY_TAB},
};

struct ConflictEntry {
  const char* shortcut;
  const char* label;
};

constexpr ConflictEntry kBuiltinConflicts[] = {
    {"Ctrl+T", "New tab"},
    {"Ctrl+W", "Close tab"},
    {"Ctrl+N", "New window"},
    {"Ctrl+Shift+N", "New incognito window"},
    {"Ctrl+Shift+T", "Reopen closed tab"},
    {"Ctrl+Shift+W", "Close window"},
    {"Ctrl+Shift+I", "Developer Tools"},
    {"Ctrl+Shift+J", "DevTools Console"},
    {"Ctrl+Shift+C", "Inspect Element"},
    {"Ctrl+L", "Focus address bar"},
    {"Ctrl+R", "Reload page"},
    {"Ctrl+Shift+R", "Hard reload"},
    {"Ctrl+F", "Find on page"},
    {"Ctrl+H", "History"},
    {"Ctrl+J", "Downloads"},
    {"Ctrl+D", "Bookmark this tab"},
    {"Ctrl+Shift+D", "Bookmark all tabs"},
    {"Ctrl+P", "Print"},
    {"Ctrl+S", "Save page"},
    {"Ctrl+U", "View page source"},
    {"Ctrl+O", "Open file"},
    {"Ctrl+G", "Find next"},
    {"Ctrl+Shift+G", "Find previous"},
    {"Ctrl+Shift+B", "Bookmarks bar"},
    {"Ctrl+Shift+O", "Bookmark Manager"},
    {"Ctrl+Shift+Delete", "Clear browsing data"},
    {"Ctrl+C", "Copy"},
    {"Ctrl+V", "Paste"},
    {"Ctrl+X", "Cut"},
    {"Ctrl+Z", "Undo"},
    {"Ctrl+Y", "Redo"},
    {"Ctrl+A", "Select all"},
    {"F1", "Help"},
    {"F3", "Find next"},
    {"F5", "Reload page"},
    {"F11", "Full screen"},
    {"F12", "Developer Tools"},
};

struct ShortcutCacheEntry {
  std::string shortcut;
  ParsedEditPageShortcut parsed;
  bool valid = false;
};

std::map<base::FilePath, ShortcutCacheEntry>& GetShortcutCache() {
  static base::NoDestructor<std::map<base::FilePath, ShortcutCacheEntry>> cache;
  return *cache;
}

bool ParseKeyToken(std::string_view raw_token,
                   ui::KeyboardCode* out_code,
                   std::string* out_canonical) {
  std::string upper = base::ToUpperASCII(
      base::TrimWhitespaceASCII(raw_token, base::TRIM_ALL));
  if (upper.empty()) {
    return false;
  }

  if (upper.size() == 1) {
    char c = upper[0];
    if (c >= 'A' && c <= 'Z') {
      *out_code = static_cast<ui::KeyboardCode>(ui::VKEY_A + (c - 'A'));
      *out_canonical = upper;
      return true;
    }
    if (c >= '0' && c <= '9') {
      *out_code = static_cast<ui::KeyboardCode>(ui::VKEY_0 + (c - '0'));
      *out_canonical = upper;
      return true;
    }
  }

  if (upper[0] == 'F' && upper.size() >= 2 && upper.size() <= 3) {
    int f_num = 0;
    if (base::StringToInt(std::string_view(upper).substr(1), &f_num) &&
        f_num >= 1 && f_num <= 12) {
      *out_code = static_cast<ui::KeyboardCode>(ui::VKEY_F1 + (f_num - 1));
      *out_canonical = upper;
      return true;
    }
  }

  for (const auto& entry : kSpecialKeyMappings) {
    if (upper == entry.token) {
      *out_code = entry.code;
      if (upper == "MINUS") {
        *out_canonical = "-";
      } else if (upper == "EQUAL") {
        *out_canonical = "=";
      } else if (upper == "SPACE") {
        *out_canonical = "Space";
      } else if (upper == "INSERT") {
        *out_canonical = "Insert";
      } else if (upper == "DELETE") {
        *out_canonical = "Delete";
      } else if (upper == "HOME") {
        *out_canonical = "Home";
      } else if (upper == "END") {
        *out_canonical = "End";
      } else if (upper == "PAGEUP") {
        *out_canonical = "PageUp";
      } else if (upper == "PAGEDOWN") {
        *out_canonical = "PageDown";
      } else if (upper == "TAB") {
        *out_canonical = "Tab";
      } else {
        *out_canonical = upper;
      }
      return true;
    }
  }

  return false;
}

bool IsFunctionKey(ui::KeyboardCode code) {
  return code >= ui::VKEY_F1 && code <= ui::VKEY_F12;
}

std::string EscapeJsString(std::string_view input) {
  std::string out;
  out.reserve(input.size() + 8);
  for (char c : input) {
    if (c == '\\') {
      out += "\\\\";
    } else if (c == '\'') {
      out += "\\'";
    } else if (c == '\n') {
      out += "\\n";
    } else if (c == '\r') {
      out += "\\r";
    } else {
      out += c;
    }
  }
  return out;
}

}  // namespace

base::FilePath GetShortcutsFilePath(const base::FilePath& profile_path) {
  return profile_path.AppendASCII(kShortcutsFileName);
}

bool ParseEditPageShortcut(std::string_view shortcut,
                           ParsedEditPageShortcut* out) {
  if (shortcut.empty()) {
    return false;
  }

  std::vector<std::string_view> parts = base::SplitStringPiece(
      shortcut, "+", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY);
  if (parts.empty()) {
    return false;
  }

  ParsedEditPageShortcut parsed;
  bool has_key = false;

  for (std::string_view part : parts) {
    std::string upper = base::ToUpperASCII(part);
    if (upper == "CTRL" || upper == "CONTROL") {
      parsed.ctrl = true;
    } else if (upper == "ALT" || upper == "OPTION") {
      parsed.alt = true;
    } else if (upper == "SHIFT") {
      parsed.shift = true;
    } else {
      if (has_key) {
        return false;
      }
      if (!ParseKeyToken(part, &parsed.key_code, &parsed.key_token)) {
        return false;
      }
      has_key = true;
    }
  }

  if (!has_key) {
    return false;
  }
  if (!parsed.ctrl && !parsed.alt && !IsFunctionKey(parsed.key_code)) {
    return false;
  }

  if (out) {
    *out = parsed;
  }
  return true;
}

std::string NormalizeEditPageShortcut(std::string_view raw_shortcut) {
  ParsedEditPageShortcut parsed;
  if (!ParseEditPageShortcut(raw_shortcut, &parsed)) {
    return std::string();
  }
  std::string out;
  if (parsed.ctrl) {
    out += "Ctrl+";
  }
  if (parsed.alt) {
    out += "Alt+";
  }
  if (parsed.shift) {
    out += "Shift+";
  }
  out += parsed.key_token;
  return out;
}

std::string LoadEditPageShortcut(const base::FilePath& profile_path) {
  if (profile_path.empty()) {
    return std::string(kDefaultEditPageShortcut);
  }

  auto& cache = GetShortcutCache();
  auto it = cache.find(profile_path);
  if (it != cache.end() && it->second.valid) {
    return it->second.shortcut;
  }

  std::string result(kDefaultEditPageShortcut);
  std::string contents;
  if (base::ReadFileToString(GetShortcutsFilePath(profile_path), &contents)) {
    std::optional<base::DictValue> dict =
        base::JSONReader::ReadDict(contents, base::JSON_PARSE_CHROMIUM_EXTENSIONS);
    if (dict) {
      if (const std::string* stored =
              dict->FindString(kEditPageShortcutJsonKey)) {
        std::string normalized = NormalizeEditPageShortcut(*stored);
        if (!normalized.empty()) {
          result = std::move(normalized);
        }
      }
    }
  }

  ShortcutCacheEntry entry;
  entry.shortcut = result;
  entry.valid = ParseEditPageShortcut(result, &entry.parsed);
  cache[profile_path] = std::move(entry);
  return result;
}

std::string SaveEditPageShortcut(const base::FilePath& profile_path,
                                 std::string_view raw_shortcut) {
  std::string normalized = NormalizeEditPageShortcut(raw_shortcut);
  if (normalized.empty()) {
    normalized = kDefaultEditPageShortcut;
  }

  if (!profile_path.empty()) {
    base::DictValue root;
    std::string existing;
    if (base::ReadFileToString(GetShortcutsFilePath(profile_path), &existing)) {
      if (auto parsed = base::JSONReader::ReadDict(
              existing, base::JSON_PARSE_CHROMIUM_EXTENSIONS)) {
        root = std::move(*parsed);
      }
    }
    root.Set(kEditPageShortcutJsonKey, normalized);
    if (auto json = base::WriteJsonWithOptions(
            root, base::OPTIONS_PRETTY_PRINT)) {
      base::WriteFile(GetShortcutsFilePath(profile_path), *json);
    }

    ShortcutCacheEntry entry;
    entry.shortcut = normalized;
    entry.valid = ParseEditPageShortcut(normalized, &entry.parsed);
    GetShortcutCache()[profile_path] = std::move(entry);
  }

  return normalized;
}

bool MatchesEditPageShortcut(const base::FilePath& profile_path,
                             const ui::Accelerator& accelerator) {
  if (accelerator.key_state() != ui::Accelerator::KeyState::PRESSED ||
      accelerator.IsRepeat()) {
    return false;
  }

  if (profile_path.empty()) {
    return accelerator.IsCtrlDown() && accelerator.IsShiftDown() &&
           !accelerator.IsAltDown() && accelerator.key_code() == ui::VKEY_E;
  }

  LoadEditPageShortcut(profile_path);
  const auto& cache = GetShortcutCache();
  auto it = cache.find(profile_path);
  if (it == cache.end() || !it->second.valid) {
    return false;
  }

  const ParsedEditPageShortcut& target = it->second.parsed;
  return accelerator.IsCtrlDown() == target.ctrl &&
         accelerator.IsShiftDown() == target.shift &&
         accelerator.IsAltDown() == target.alt &&
         !accelerator.IsCmdDown() &&
         accelerator.key_code() == target.key_code;
}

std::string GetEditPageShortcutConflict(std::string_view shortcut) {
  std::string normalized = NormalizeEditPageShortcut(shortcut);
  if (normalized.empty()) {
    return std::string();
  }
  for (const auto& entry : kBuiltinConflicts) {
    if (normalized == entry.shortcut) {
      return entry.label;
    }
  }
  return std::string();
}

std::u16string BuildEditPageTextScript(std::string_view shortcut,
                                       std::string_view ipc_token) {
  ParsedEditPageShortcut parsed;
  if (!ParseEditPageShortcut(shortcut, &parsed)) {
    ParseEditPageShortcut(kDefaultEditPageShortcut, &parsed);
  }

  std::string script = R"JS((function() {
  const HOST_ID = '__flurry_edit_page_host';
  const STYLE_ID = '__flurry_edit_page_override';
  const IPC_TOKEN = ')JS";
  script += EscapeJsString(ipc_token);
  script += R"JS(';
  const existing = document.getElementById(HOST_ID);
  if (typeof window.__flurryEditPageToggleOff === 'function') {
    window.__flurryEditPageToggleOff(false);
    return;
  }
  if (existing) {
    if (existing.parentNode) existing.parentNode.removeChild(existing);
    const oldStyle = document.getElementById(STYLE_ID);
    if (oldStyle && oldStyle.parentNode) oldStyle.parentNode.removeChild(oldStyle);
    document.designMode = 'off';
    return;
  }

  const root = document.documentElement || document.body;
  if (!root) return;

  function sendSafeEditIpc(cmd) {
    if (!IPC_TOKEN) return;
    try {
      console.debug(IPC_TOKEN + JSON.stringify({ cmd: cmd }));
    } catch (_) {}
  }

  const targetShortcut = {
    ctrl: )JS";
  script += parsed.ctrl ? "true" : "false";
  script += ",\n    alt: ";
  script += parsed.alt ? "true" : "false";
  script += ",\n    shift: ";
  script += parsed.shift ? "true" : "false";
  script += ",\n    key: '";
  script += EscapeJsString(parsed.key_token);
  script += R"JS('
  };

  function matchesShortcut(e) {
    if (e.repeat) return false;
    if (Boolean(e.ctrlKey && !e.metaKey) !== targetShortcut.ctrl) return false;
    if (Boolean(e.altKey) !== targetShortcut.alt) return false;
    if (Boolean(e.shiftKey) !== targetShortcut.shift) return false;
    const t = targetShortcut.key.toUpperCase();
    const code = e.code || '';
    if (t.length === 1 && t >= 'A' && t <= 'Z') {
      return code === ('Key' + t) || (e.key && e.key.toUpperCase() === t);
    }
    if (t.length === 1 && t >= '0' && t <= '9') {
      return code === ('Digit' + t) || e.key === t;
    }
    if (/^F([1-9]|1[0-2])$/.test(t)) {
      return (e.key && e.key.toUpperCase() === t) || code === t;
    }
    const codeMap = {
      '-': 'Minus', '=': 'Equal', '[': 'BracketLeft', ']': 'BracketRight',
      '\\': 'Backslash', ';': 'Semicolon', "'": 'Quote', ',': 'Comma',
      '.': 'Period', '/': 'Slash', '`': 'Backquote', 'SPACE': 'Space',
      'INSERT': 'Insert', 'DELETE': 'Delete', 'HOME': 'Home', 'END': 'End',
      'PAGEUP': 'PageUp', 'PAGEDOWN': 'PageDown', 'TAB': 'Tab'
    };
    return (codeMap[t] && code === codeMap[t]) ||
           (e.key && e.key.toUpperCase() === t);
  }

  const overrideStyle = document.createElement('style');
  overrideStyle.id = STYLE_ID;
  overrideStyle.textContent = `
    :not(#__flurry_edit_page_host) {
      user-select: text !important;
      -webkit-user-select: text !important;
    }
    [data-flurry-editable="1"]:hover,
    img:hover,
    [data-flurry-bg-img="1"]:hover {
      outline: 1px dashed rgba(197, 180, 243, 0.35) !important;
      outline-offset: 2px !important;
    }
  `;
  (document.head || root).appendChild(overrideStyle);

  const host = document.createElement('div');
  host.id = HOST_ID;
  host.setAttribute('contenteditable', 'false');
  host.style.position = 'fixed';
  host.style.inset = '0';
  host.style.zIndex = '2147483647';
  host.style.pointerEvents = 'none';
  host.style.userSelect = 'none';

  const shadow = host.attachShadow({ mode: 'closed' });
  const cssText = `
    .bar-wrap {
      position: fixed;
      bottom: 20px;
      left: 50%;
      transform: translateX(-50%);
      pointer-events: auto;
      z-index: 2;
    }
    .bar {
      display: inline-flex;
      align-items: center;
      gap: 12px;
      padding: 5px 6px 5px 14px;
      background: rgba(12, 15, 21, 0.78);
      backdrop-filter: blur(18px) saturate(140%);
      -webkit-backdrop-filter: blur(18px) saturate(140%);
      border: 1px solid rgba(255, 255, 255, 0.13);
      border-radius: 999px;
      box-shadow: 0 12px 32px rgba(0, 0, 0, 0.48), inset 0 1px 0 rgba(255, 255, 255, 0.06);
      font-family: 'Google Sans', 'Plus Jakarta Sans', 'Segoe UI', system-ui, sans-serif;
      font-size: 12.5px;
      line-height: 1;
      color: #e8e6f0;
      white-space: nowrap;
      user-select: none;
      -webkit-user-select: none;
      opacity: 0;
      transform: translateY(10px) scale(0.98);
      transition: opacity 160ms cubic-bezier(0.2, 0.8, 0.2, 1),
                  transform 160ms cubic-bezier(0.2, 0.8, 0.2, 1);
    }
    .bar.visible {
      opacity: 1;
      transform: translateY(0) scale(1);
    }
    .label {
      color: rgba(232, 230, 240, 0.92);
      font-weight: 500;
      letter-spacing: -0.01em;
    }
    .actions {
      display: inline-flex;
      align-items: center;
      gap: 5px;
    }
    .btn {
      appearance: none;
      border-radius: 999px;
      font-family: inherit;
      font-size: 12px;
      line-height: 1;
      padding: 6px 12px;
      cursor: pointer;
      user-select: none;
      transition: background 140ms ease, color 140ms ease, border-color 140ms ease;
    }
    .btn-reset {
      background: rgba(255, 255, 255, 0.06);
      color: #c2bece;
      border: 1px solid rgba(255, 255, 255, 0.10);
      font-weight: 500;
    }
    .btn-reset:hover {
      background: rgba(255, 255, 255, 0.12);
      color: #e8e6f0;
    }
    .btn-done {
      background: #c5b4f3;
      color: #0c0f15;
      border: 1px solid transparent;
      font-weight: 600;
      padding: 6px 13px;
    }
    .btn-done:hover {
      background: #d3c5f8;
    }
    .img-popover {
      position: fixed;
      display: none;
      align-items: center;
      gap: 6px;
      padding: 6px;
      background: rgba(12, 15, 21, 0.94);
      backdrop-filter: blur(12px);
      -webkit-backdrop-filter: blur(12px);
      border: 1px solid rgba(197, 180, 243, 0.32);
      border-radius: 12px;
      box-shadow: 0 12px 32px rgba(0, 0, 0, 0.50), 0 2px 8px rgba(0, 0, 0, 0.32);
      font-family: 'Google Sans', 'Plus Jakarta Sans', 'Segoe UI', system-ui, sans-serif;
      font-size: 12px;
      color: #e8e6f0;
      pointer-events: auto;
      user-select: none;
      -webkit-user-select: none;
      z-index: 3;
    }
    .img-popover.open {
      display: inline-flex;
    }
    .pop-btn {
      appearance: none;
      background: rgba(255, 255, 255, 0.06);
      border: 1px solid rgba(255, 255, 255, 0.11);
      border-radius: 8px;
      color: #e8e6f0;
      cursor: pointer;
      font-family: inherit;
      font-size: 12px;
      font-weight: 500;
      line-height: 1;
      padding: 7px 11px;
      white-space: nowrap;
      transition: background 140ms ease, border-color 140ms ease, color 140ms ease;
    }
    .pop-btn:hover {
      background: rgba(197, 180, 243, 0.16);
      border-color: rgba(197, 180, 243, 0.35);
    }
    .pop-btn-remove {
      color: #e4a39d;
    }
    .pop-btn-remove:hover {
      background: rgba(242, 139, 130, 0.14);
      border-color: rgba(242, 139, 130, 0.35);
      color: #f28b82;
    }
  `;

  try {
    const sheet = new CSSStyleSheet();
    sheet.replaceSync(cssText);
    shadow.adoptedStyleSheets = [sheet];
  } catch (_) {
    const styleEl = document.createElement('style');
    styleEl.textContent = cssText;
    shadow.appendChild(styleEl);
  }

  const barWrap = document.createElement('div');
  barWrap.className = 'bar-wrap';

  const bar = document.createElement('div');
  bar.className = 'bar';
  bar.setAttribute('role', 'region');
  bar.setAttribute('aria-label', 'Edit Page Text');

  const label = document.createElement('span');
  label.className = 'label';
  label.textContent = "You're in editing mode";

  const actions = document.createElement('div');
  actions.className = 'actions';

  const resetBtn = document.createElement('button');
  resetBtn.type = 'button';
  resetBtn.className = 'btn btn-reset';
  resetBtn.textContent = 'Reset';

  const doneBtn = document.createElement('button');
  doneBtn.type = 'button';
  doneBtn.className = 'btn btn-done';
  doneBtn.textContent = 'Done';

  actions.appendChild(resetBtn);
  actions.appendChild(doneBtn);
  bar.appendChild(label);
  bar.appendChild(actions);
  barWrap.appendChild(bar);

  const imgPopover = document.createElement('div');
  imgPopover.className = 'img-popover';
  imgPopover.setAttribute('role', 'dialog');
  imgPopover.setAttribute('aria-label', 'Image actions');

  const replaceImgBtn = document.createElement('button');
  replaceImgBtn.type = 'button';
  replaceImgBtn.className = 'pop-btn';
  replaceImgBtn.textContent = 'Replace image';

  const removeImgBtn = document.createElement('button');
  removeImgBtn.type = 'button';
  removeImgBtn.className = 'pop-btn pop-btn-remove';
  removeImgBtn.textContent = 'Remove image';

  const fileInput = document.createElement('input');
  fileInput.type = 'file';
  fileInput.accept = 'image/*';
  fileInput.style.display = 'none';

  imgPopover.appendChild(replaceImgBtn);
  imgPopover.appendChild(removeImgBtn);
  imgPopover.appendChild(fileInput);

  shadow.appendChild(barWrap);
  shadow.appendChild(imgPopover);
  root.appendChild(host);

  function hasDirectText(el) {
    for (let i = 0; i < el.childNodes.length; i++) {
      const n = el.childNodes[i];
      if (n.nodeType === Node.TEXT_NODE && n.textContent && n.textContent.trim().length > 0) {
        return true;
      }
    }
    return false;
  }

  function hasBgImageUrl(el) {
    try {
      const bg = window.getComputedStyle(el).backgroundImage;
      return Boolean(bg && bg !== 'none' && /url\(/i.test(bg));
    } catch (_) {
      return false;
    }
  }

  const TEXT_TAGS = new Set([
    'H1', 'H2', 'H3', 'H4', 'H5', 'H6',
    'P', 'SPAN', 'A', 'LI', 'TD', 'TH',
    'LABEL', 'BUTTON', 'STRONG', 'EM', 'B', 'I',
    'SMALL', 'CODE', 'DT', 'DD', 'FIGCAPTION', 'CAPTION', 'BLOCKQUOTE'
  ]);
  const SKIP_TAGS = new Set([
    'INPUT', 'TEXTAREA', 'SELECT', 'OPTION',
    'SCRIPT', 'STYLE', 'NOSCRIPT', 'IMG', 'VIDEO', 'AUDIO', 'CANVAS', 'SVG', 'IFRAME'
  ]);

  const editedNodes = [];
  const bgImgNodes = [];

  try {
    const scope = document.body || root;
    const all = scope.querySelectorAll('*');
    for (let i = 0; i < all.length; i++) {
      const el = all[i];
      if (!(el instanceof HTMLElement)) continue;
      if (el.id === HOST_ID || host.contains(el)) continue;
      if (SKIP_TAGS.has(el.tagName)) continue;
      if (el.closest && el.closest('#' + HOST_ID)) continue;

      const isTextTarget =
          TEXT_TAGS.has(el.tagName) ||
          (el.tagName === 'DIV' && hasDirectText(el));
      if (isTextTarget) {
        editedNodes.push({
          el: el,
          prevAttr: el.getAttribute('contenteditable')
        });
        el.setAttribute('contenteditable', 'true');
        el.setAttribute('data-flurry-editable', '1');
      } else if (el.tagName !== 'BODY' && el.tagName !== 'HTML' &&
                 hasBgImageUrl(el)) {
        el.setAttribute('data-flurry-bg-img', '1');
        bgImgNodes.push(el);
      }
    }
  } catch (_) {}

  document.designMode = 'on';

  let activeImageTarget = null;

  function closeImageMenu() {
    imgPopover.classList.remove('open');
    activeImageTarget = null;
  }

  function openImageMenu(target, clientX, clientY) {
    activeImageTarget = target;
    imgPopover.style.visibility = 'hidden';
    imgPopover.classList.add('open');

    const popW = imgPopover.offsetWidth || 220;
    const popH = imgPopover.offsetHeight || 40;
    const rect = target.el.getBoundingClientRect();
    const anchorX = clientX || (rect.left + rect.width / 2);
    const anchorY = clientY || (rect.top + Math.min(rect.height / 2, 48));

    let left = Math.round(anchorX - popW / 2);
    left = Math.max(12, Math.min(left, window.innerWidth - popW - 12));

    let top = Math.round(anchorY + 12);
    if (top + popH > window.innerHeight - 12) {
      top = Math.max(12, Math.round(anchorY - popH - 12));
    }

    imgPopover.style.left = left + 'px';
    imgPopover.style.top = top + 'px';
    imgPopover.style.visibility = 'visible';
  }

  function findImageTarget(node) {
    if (!(node instanceof Element)) return null;
    if (node.id === HOST_ID || host.contains(node)) return null;
    if (node instanceof HTMLImageElement) {
      return { el: node, kind: 'img' };
    }
    if (node !== document.documentElement && node !== document.body &&
        !node.hasAttribute('data-flurry-editable') && hasBgImageUrl(node)) {
      return { el: node, kind: 'bg' };
    }
    return null;
  }

  function onBeforeUnload(e) {
    e.preventDefault();
    e.returnValue = '';
    return '';
  }

  function turnOff(notifyHost) {
    if (window.__flurryEditPageToggleOff === turnOff) {
      delete window.__flurryEditPageToggleOff;
    }
    window.removeEventListener('keydown', onKeyDown, true);
    window.removeEventListener('beforeunload', onBeforeUnload, true);
    window.removeEventListener('submit', onBlockSubmit, true);
    window.removeEventListener('auxclick', onDocClick, true);
    document.removeEventListener('mousedown', onDocMouseDown, true);
    window.removeEventListener('click', onDocClick, true);
    closeImageMenu();

    for (let i = 0; i < editedNodes.length; i++) {
      const item = editedNodes[i];
      if (item.prevAttr === null) {
        item.el.removeAttribute('contenteditable');
      } else {
        item.el.setAttribute('contenteditable', item.prevAttr);
      }
      item.el.removeAttribute('data-flurry-editable');
    }
    for (let i = 0; i < bgImgNodes.length; i++) {
      bgImgNodes[i].removeAttribute('data-flurry-bg-img');
    }

    if (overrideStyle.parentNode) {
      overrideStyle.parentNode.removeChild(overrideStyle);
    }

    document.designMode = 'off';
    try {
      const sel = window.getSelection();
      if (sel) sel.removeAllRanges();
      if (document.activeElement && typeof document.activeElement.blur === 'function') {
        document.activeElement.blur();
      }
    } catch (_) {}
    if (notifyHost !== false) {
      sendSafeEditIpc('safe_edit_done');
    }
    bar.classList.remove('visible');
    setTimeout(() => {
      if (host.parentNode) host.parentNode.removeChild(host);
    }, 180);
  }

  function onKeyDown(e) {
    if (matchesShortcut(e)) {
      e.preventDefault();
      e.stopPropagation();
      turnOff(true);
      return;
    }
    if (e.key === 'Escape' && activeImageTarget) {
      e.preventDefault();
      e.stopPropagation();
      closeImageMenu();
    }
  }

  function isEventInsideHost(e) {
    if (e.composedPath && e.composedPath().includes(host)) {
      return true;
    }
    return e.target === host || (e.target instanceof Node && host.contains(e.target));
  }

  function onDocMouseDown(e) {
    if (isEventInsideHost(e)) {
      return;
    }
    if (activeImageTarget && !findImageTarget(e.target)) {
      closeImageMenu();
    }
  }

  function onBlockSubmit(e) {
    if (isEventInsideHost(e)) {
      return;
    }
    e.preventDefault();
    e.stopPropagation();
    if (e.stopImmediatePropagation) e.stopImmediatePropagation();
  }

  function onDocClick(e) {
    if (isEventInsideHost(e)) {
      return;
    }
    const imgTarget = findImageTarget(e.target);
    if (imgTarget) {
      e.preventDefault();
      e.stopPropagation();
      if (e.stopImmediatePropagation) e.stopImmediatePropagation();
      openImageMenu(imgTarget, e.clientX, e.clientY);
      return;
    }
    closeImageMenu();
    if (e.target instanceof Element &&
        e.target.closest(
            'a, [href], button, [role="button"], [role="link"], [type="submit"], [tabindex]')) {
      e.preventDefault();
      e.stopPropagation();
      if (e.stopImmediatePropagation) e.stopImmediatePropagation();
    }
  }

  barWrap.addEventListener('mousedown', (e) => {
    e.preventDefault();
    e.stopPropagation();
  });

  imgPopover.addEventListener('mousedown', (e) => {
    e.preventDefault();
    e.stopPropagation();
  });

  replaceImgBtn.addEventListener('click', (e) => {
    e.preventDefault();
    e.stopPropagation();
    fileInput.click();
  });

  fileInput.addEventListener('change', () => {
    const file = fileInput.files && fileInput.files[0];
    const target = activeImageTarget;
    fileInput.value = '';
    closeImageMenu();
    if (!file || !target) return;
    const url = URL.createObjectURL(file);
    if (target.kind === 'img') {
      target.el.removeAttribute('srcset');
      target.el.removeAttribute('sizes');
      target.el.src = url;
      const pic = target.el.parentElement;
      if (pic && pic.tagName === 'PICTURE') {
        const sources = pic.querySelectorAll('source');
        for (let i = 0; i < sources.length; i++) {
          sources[i].removeAttribute('srcset');
        }
      }
    } else {
      target.el.style.setProperty('background-image', `url("${url}")`, 'important');
    }
  });

  removeImgBtn.addEventListener('click', (e) => {
    e.preventDefault();
    e.stopPropagation();
    if (activeImageTarget && activeImageTarget.el) {
      activeImageTarget.el.style.setProperty('display', 'none', 'important');
    }
    closeImageMenu();
  });

  resetBtn.addEventListener('click', (e) => {
    e.preventDefault();
    e.stopPropagation();
    window.removeEventListener('beforeunload', onBeforeUnload, true);
    document.designMode = 'off';
    if (IPC_TOKEN) {
      sendSafeEditIpc('safe_edit_reset');
    } else {
      location.reload();
    }
  });

  doneBtn.addEventListener('click', (e) => {
    e.preventDefault();
    e.stopPropagation();
    turnOff(true);
  });

  window.__flurryEditPageToggleOff = turnOff;
  window.addEventListener('keydown', onKeyDown, true);
  window.addEventListener('beforeunload', onBeforeUnload, true);
  window.addEventListener('submit', onBlockSubmit, true);
  window.addEventListener('auxclick', onDocClick, true);
  document.addEventListener('mousedown', onDocMouseDown, true);
  window.addEventListener('click', onDocClick, true);

  requestAnimationFrame(() => {
    requestAnimationFrame(() => {
      bar.classList.add('visible');
    });
  });
})();)JS";

  return base::UTF8ToUTF16(script);
}

std::string NormalizeBurnerProvider(std::string_view provider) {
  std::string lower = base::ToLowerASCII(
      base::TrimWhitespaceASCII(provider, base::TRIM_ALL));
  if (lower == "ddg" || lower == "duckduckgo") {
    return "ddg";
  }
  if (lower == "addy" || lower == "anonaddy") {
    return "addy";
  }
  if (lower == "simplelogin" || lower == "sl") {
    return "simplelogin";
  }
  if (lower == "custom" || lower == "domain") {
    return "custom";
  }
  return "builtin";
}

BurnerEmailConfig LoadBurnerEmailConfig(const base::FilePath& profile_path) {
  BurnerEmailConfig cfg;
  if (profile_path.empty()) {
    return cfg;
  }
  std::string contents;
  if (base::ReadFileToString(GetShortcutsFilePath(profile_path), &contents)) {
    if (auto dict = base::JSONReader::ReadDict(
            contents, base::JSON_PARSE_CHROMIUM_EXTENSIONS)) {
      cfg.enabled = dict->FindBool("burner_enabled").value_or(true);
      if (const std::string* p = dict->FindString("burner_provider")) {
        cfg.provider = NormalizeBurnerProvider(*p);
      }
      if (const std::string* dom = dict->FindString("burner_custom_domain")) {
        cfg.custom_domain =
            std::string(base::TrimWhitespaceASCII(*dom, base::TRIM_ALL));
      }
      if (const std::string* tok = dict->FindString("burner_api_token")) {
        cfg.api_token =
            std::string(base::TrimWhitespaceASCII(*tok, base::TRIM_ALL));
      }
    }
  }
  return cfg;
}

BurnerEmailConfig SaveBurnerEmailConfig(const base::FilePath& profile_path,
                                        const BurnerEmailConfig& config) {
  BurnerEmailConfig out;
  out.enabled = config.enabled;
  out.provider = NormalizeBurnerProvider(config.provider);
  out.custom_domain = std::string(
      base::TrimWhitespaceASCII(config.custom_domain, base::TRIM_ALL));
  out.api_token =
      std::string(base::TrimWhitespaceASCII(config.api_token, base::TRIM_ALL));

  if (!profile_path.empty()) {
    base::DictValue root;
    std::string existing;
    if (base::ReadFileToString(GetShortcutsFilePath(profile_path), &existing)) {
      if (auto parsed = base::JSONReader::ReadDict(
              existing, base::JSON_PARSE_CHROMIUM_EXTENSIONS)) {
        root = std::move(*parsed);
      }
    }
    root.Set("burner_enabled", out.enabled);
    root.Set("burner_provider", out.provider);
    root.Set("burner_custom_domain", out.custom_domain);
    root.Set("burner_api_token", out.api_token);
    if (auto json =
            base::WriteJsonWithOptions(root, base::OPTIONS_PRETTY_PRINT)) {
      base::WriteFile(GetShortcutsFilePath(profile_path), *json);
    }
  }
  return out;
}

bool LoadVirusTotalDisclaimerAccepted(const base::FilePath& profile_path) {
  if (profile_path.empty()) {
    return false;
  }
  std::string contents;
  if (base::ReadFileToString(GetShortcutsFilePath(profile_path), &contents)) {
    if (auto dict = base::JSONReader::ReadDict(
            contents, base::JSON_PARSE_CHROMIUM_EXTENSIONS)) {
      return dict->FindBool("virustotal_disclaimer_accepted").value_or(false);
    }
  }
  return false;
}

void SaveVirusTotalDisclaimerAccepted(const base::FilePath& profile_path,
                                      bool accepted) {
  if (profile_path.empty()) {
    return;
  }
  base::DictValue root;
  std::string existing;
  if (base::ReadFileToString(GetShortcutsFilePath(profile_path), &existing)) {
    if (auto parsed = base::JSONReader::ReadDict(
            existing, base::JSON_PARSE_CHROMIUM_EXTENSIONS)) {
      root = std::move(*parsed);
    }
  }
  root.Set("virustotal_disclaimer_accepted", accepted);
  if (auto json =
          base::WriteJsonWithOptions(root, base::OPTIONS_PRETTY_PRINT)) {
    base::WriteFile(GetShortcutsFilePath(profile_path), *json);
  }
}

}  // namespace flurry
