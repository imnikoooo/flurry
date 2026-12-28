// Copyright 2026 The Flurry Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/common/flurry_page_scripts.h"

#include <string>
#include <string_view>

#include "base/strings/utf_string_conversions.h"

namespace flurry {
namespace {

std::string EscapeForSingleQuotedJs(std::string_view input) {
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

std::u16string BuildBurnerEmailScript(std::string_view ipc_token) {
  std::string script = R"FLURRY_JS((function() {
  const NEW_TOKEN = ')FLURRY_JS";
  script += EscapeForSingleQuotedJs(ipc_token);
  script += R"FLURRY_JS(';
  if (window.__flurryBurnerInitialized) {
    if (window.__flurryBurnerSetToken) {
      window.__flurryBurnerSetToken(NEW_TOKEN);
    }
    return;
  }
  window.__flurryBurnerInitialized = true;

  let TOKEN = NEW_TOKEN;
  window.__flurryBurnerSetToken = function(t) {
    if (t) TOKEN = t;
  };
  const HOST_ID = '__flurry_burner_host';
  const root = document.documentElement || document.body;
  if (!root) return;

  function sendIpc(payload) {
    try {
      const jsonStr = JSON.stringify(payload);
      if (typeof window.__flurryMojoSend === 'function') {
        window.__flurryMojoSend(jsonStr, function(respStr) {
          if (!respStr) return;
          try {
            const parsed = JSON.parse(respStr);
            if (parsed && parsed.cmd && window.__flurryBurnerIpcCallback) {
              window.__flurryBurnerIpcCallback(parsed);
            }
          } catch (_) {}
        });
        return;
      }
      console.debug(TOKEN + jsonStr);
    } catch (_) {}
  }

  function getFieldLabelText(el) {
    const parts = [
      el.name || '',
      el.id || '',
      el.placeholder || '',
      el.getAttribute('autocomplete') || '',
      el.getAttribute('aria-label') || ''
    ];
    try {
      if (el.labels) {
        for (let i = 0; i < el.labels.length; i++) {
          parts.push(el.labels[i].innerText || '');
        }
      }
      const labelledBy = el.getAttribute('aria-labelledby');
      if (labelledBy) {
        for (const refId of labelledBy.split(/\s+/)) {
          const ref = document.getElementById(refId);
          if (ref) parts.push(ref.innerText || '');
        }
      }
      let wrap = el.parentElement;
      for (let d = 0; d < 2 && wrap; d++) {
        const txt = (wrap.innerText || '').trim();
        if (txt && txt.length <= 80) {
          parts.push(txt);
        }
        wrap = wrap.parentElement;
      }
    } catch (_) {}
    return parts.join(' ').toLowerCase();
  }

  function isEmailInput(el) {
    if (!(el instanceof HTMLInputElement)) return false;
    if (el.disabled || el.readOnly) return false;
    const type = (el.getAttribute('type') || 'text').toLowerCase().trim();
    if (type !== 'email' && type !== 'text' && type !== 'tel' && type !== '') {
      return false;
    }
    const meta = getFieldLabelText(el);
    if (/search|filter|query|coupon|promo|otp|passcode|verification|newsletter/.test(meta)) {
      return false;
    }
    if (type === 'tel' && !/email|e-mail/.test(meta)) {
      return false;
    }
    if (type !== 'email') {
      if (!/e[-_]?mail|mail_addr|emailaddress|contactpoint|mobile number or email/.test(meta)) {
        return false;
      }
    }
    const rect = el.getBoundingClientRect();
    return rect.width >= 120 && rect.height >= 22;
  }

  function isSignUpContext(el) {
    const scope =
        el.closest('form') ||
        el.closest('[role="dialog"], dialog, main, section') ||
        document.body ||
        document.documentElement;
    if (!scope) return false;

    const urlMeta =
        (location.pathname + ' ' + location.search + ' ' + location.hash)
            .toLowerCase();

    let hasNewPassword = false;
    let hasPassword = false;
    const inputs = scope.querySelectorAll('input');
    for (let i = 0; i < inputs.length; i++) {
      const inp = inputs[i];
      const ac = (inp.getAttribute('autocomplete') || '').toLowerCase();
      if (ac.includes('new-password')) hasNewPassword = true;
      if (inp.type === 'password') hasPassword = true;
    }
    if (hasNewPassword) return true;

    const docScope =
        el.closest('[role="dialog"], dialog, main, section') ||
        document.body ||
        scope;
    const headings = Array.from(
        docScope.querySelectorAll('h1, h2, h3, [role="heading"], header p'))
        .map(n => n.innerText || '')
        .join(' ')
        .toLowerCase();
    const formButtons = Array.from(
        scope.querySelectorAll('button, input[type="submit"], [role="button"]'))
        .map(n => n.innerText || n.value || '')
        .join(' ')
        .toLowerCase();
    const scopeSnippet = (docScope.innerText || '').slice(0, 350).toLowerCase();

    const signupUrl =
        /signup|sign[-_]?up|register|create[-_]?account|emailsignup|join|onboarding/
            .test(urlMeta);
    const loginUrl =
        /(^|\/)(login|signin|sign[-_]?in|log[-_]?in)(\/|$|\?)/.test(urlMeta);

    const signupHeadingOrCta =
        /sign\s*up|create.*account|get\s*started|register|join\s+now|create\s+your\s+free|new\s+account|continue\s+with\s+email/
            .test(headings + ' ' + formButtons + ' ' + scopeSnippet);

    const explicitLoginHeading =
        /log\s*into|log\s*in\s+to|sign\s*in\s+to|^\s*(log\s*in|sign\s*in)\b|forgot\s*password/
            .test(headings + ' ' + scopeSnippet.slice(0, 140));

    if (explicitLoginHeading && !signupUrl &&
        !/create.*account|get\s*started|sign\s*up|continue\s+with\s+email/.test(
            headings)) {
      return false;
    }

    if (signupUrl || signupHeadingOrCta) {
      return true;
    }

    if (loginUrl || hasPassword) {
      return false;
    }

    return false;
  }

  function fillInputValue(input, value) {
    if (!(input instanceof HTMLInputElement)) return;
    try {
      input.focus();
      const setter = Object.getOwnPropertyDescriptor(
          HTMLInputElement.prototype, 'value')?.set;
      if (setter) {
        setter.call(input, value);
      } else {
        input.value = value;
      }
      input.dispatchEvent(new Event('input', { bubbles: true }));
      input.dispatchEvent(new Event('change', { bubbles: true }));
    } catch (_) {}
  }

  const PROVIDERS = [
    { id: 'builtin', label: 'Built-in' },
    { id: 'ddg', label: 'DuckDuckGo' },
    { id: 'addy', label: 'Addy.io' },
    { id: 'simplelogin', label: 'SimpleLogin' },
    { id: 'custom', label: 'Custom domain' },
  ];

  const host = document.createElement('div');
  host.id = HOST_ID;
  host.style.position = 'fixed';
  host.style.inset = '0';
  host.style.zIndex = '2147483645';
  host.style.pointerEvents = 'none';

  const shadow = host.attachShadow({ mode: 'closed' });
  const cssText = `
    .trigger-icon-btn {
      position: fixed;
      display: none;
      align-items: center;
      justify-content: center;
      width: 24px;
      height: 24px;
      padding: 0;
      margin: 0;
      background: transparent;
      border: 1px solid transparent;
      border-radius: 999px;
      color: rgba(154, 158, 174, 0.72);
      cursor: pointer;
      pointer-events: auto;
      transition: background 140ms ease, color 140ms ease, border-color 140ms ease, opacity 140ms ease;
    }
    .trigger-icon-btn.visible {
      display: inline-flex;
    }
    .trigger-icon-btn:hover,
    .trigger-icon-btn.active {
      background: rgba(197, 180, 243, 0.14);
      border-color: rgba(197, 180, 243, 0.28);
      color: #c5b4f3;
    }
    .trigger-icon-btn svg {
      width: 14px;
      height: 14px;
      display: block;
    }
    @keyframes flurrySpin {
      from { transform: rotate(0deg); }
      to { transform: rotate(360deg); }
    }
    .trigger-icon-btn.creating svg {
      animation: flurrySpin 1.1s linear infinite;
      color: #c5b4f3;
    }

    .popup {
      position: fixed;
      right: 12px;
      bottom: 12px;
      width: 278px;
      max-width: calc(100vw - 24px);
      max-height: 290px;
      display: none;
      flex-direction: column;
      background: rgba(17, 22, 32, 0.96);
      backdrop-filter: blur(16px);
      -webkit-backdrop-filter: blur(16px);
      border: 1px solid rgba(255, 255, 255, 0.11);
      border-radius: 11px;
      color: #e8e6f0;
      font-family: 'Google Sans', 'Plus Jakarta Sans', 'Segoe UI', system-ui, sans-serif;
      font-size: 12px;
      box-shadow: 0 14px 36px rgba(0, 0, 0, 0.52);
      pointer-events: auto;
      overflow: hidden;
    }
    .popup.open {
      display: flex;
    }
    .popup-header {
      display: flex;
      align-items: center;
      justify-content: space-between;
      gap: 6px;
      padding: 7px 10px;
      border-bottom: 1px solid rgba(255, 255, 255, 0.07);
    }
    .popup-title {
      display: flex;
      align-items: center;
      gap: 6px;
      min-width: 0;
      font-size: 11.5px;
      font-weight: 600;
      color: #e8e6f0;
      white-space: nowrap;
    }
    .popup-status {
      font-weight: 400;
      color: #8b879c;
      font-size: 11px;
    }
    .header-actions {
      display: flex;
      align-items: center;
      gap: 3px;
      flex-shrink: 0;
    }
    .hdr-btn {
      appearance: none;
      background: transparent;
      border: 1px solid transparent;
      border-radius: 5px;
      color: #9b97ad;
      cursor: pointer;
      font-family: inherit;
      font-size: 11px;
      font-weight: 500;
      padding: 2px 6px;
      line-height: 1.2;
    }
    .hdr-btn:hover {
      background: rgba(255, 255, 255, 0.07);
      color: #e8e6f0;
    }

    .provider-row {
      position: relative;
      display: flex;
      align-items: center;
      justify-content: space-between;
      gap: 6px;
      padding: 6px 10px;
      border-bottom: 1px solid rgba(255, 255, 255, 0.06);
      background: rgba(255, 255, 255, 0.015);
    }
    .provider-btn {
      appearance: none;
      display: inline-flex;
      align-items: center;
      gap: 5px;
      background: rgba(255, 255, 255, 0.04);
      border: 1px solid rgba(255, 255, 255, 0.09);
      border-radius: 6px;
      color: #c5b4f3;
      cursor: pointer;
      font-family: inherit;
      font-size: 11px;
      font-weight: 500;
      padding: 3px 8px;
    }
    .provider-btn:hover {
      background: rgba(197, 180, 243, 0.12);
      border-color: rgba(197, 180, 243, 0.30);
    }
    .provider-menu {
      display: none;
      position: absolute;
      left: 10px;
      top: calc(100% + 2px);
      z-index: 10;
      min-width: 156px;
      background: #141925;
      border: 1px solid rgba(255, 255, 255, 0.14);
      border-radius: 8px;
      padding: 4px;
      box-shadow: 0 10px 26px rgba(0, 0, 0, 0.52);
    }
    .provider-menu.open {
      display: flex;
      flex-direction: column;
      gap: 2px;
    }
    .provider-opt {
      appearance: none;
      display: flex;
      align-items: center;
      justify-content: space-between;
      width: 100%;
      padding: 6px 8px;
      background: transparent;
      border: none;
      border-radius: 5px;
      color: #d7d4e4;
      cursor: pointer;
      font-family: inherit;
      font-size: 11.5px;
      text-align: left;
    }
    .provider-opt:hover {
      background: rgba(255, 255, 255, 0.06);
    }
    .provider-opt.selected {
      background: rgba(197, 180, 243, 0.14);
      color: #c5b4f3;
      font-weight: 600;
    }

    .addr-bar {
      display: flex;
      align-items: center;
      gap: 6px;
      padding: 7px 10px;
      background: #0d1119;
    }
    .addr-text {
      flex: 1;
      min-width: 0;
      overflow: hidden;
      text-overflow: ellipsis;
      white-space: nowrap;
      font-size: 11.5px;
      color: #e8e6f0;
      cursor: pointer;
    }
    .addr-text.err {
      color: #f28b82;
      white-space: normal;
      line-height: 1.35;
    }
    .copy-btn {
      appearance: none;
      background: rgba(255, 255, 255, 0.06);
      border: 1px solid rgba(255, 255, 255, 0.11);
      border-radius: 6px;
      color: #e8e6f0;
      cursor: pointer;
      font-family: inherit;
      font-size: 11px;
      font-weight: 500;
      padding: 3px 8px;
      line-height: 1.2;
      flex-shrink: 0;
    }
    .copy-btn:hover {
      background: rgba(197, 180, 243, 0.16);
      border-color: rgba(197, 180, 243, 0.35);
    }
    .fwd-note {
      display: none;
      padding: 8px 10px;
      font-size: 11px;
      color: #8b879c;
      border-top: 1px solid rgba(255, 255, 255, 0.06);
    }
    .fwd-note.visible {
      display: block;
    }
    .messages {
      display: none;
      flex-direction: column;
      max-height: 170px;
      overflow-y: auto;
      border-top: 1px solid rgba(255, 255, 255, 0.07);
    }
    .messages.has-items {
      display: flex;
    }
    .popup.collapsed .messages {
      display: none;
    }
    .msg-row {
      padding: 7px 10px;
      border-bottom: 1px solid rgba(255, 255, 255, 0.05);
      display: flex;
      flex-direction: column;
      gap: 3px;
    }
    .msg-row:last-child {
      border-bottom: none;
    }
    .msg-from {
      font-size: 10.5px;
      color: #8b879c;
      overflow: hidden;
      text-overflow: ellipsis;
      white-space: nowrap;
    }
    .msg-subject {
      font-size: 11.5px;
      font-weight: 600;
      color: #eceaf4;
      line-height: 1.3;
    }
    .msg-preview {
      font-size: 11px;
      color: #b5b0c7;
      line-height: 1.35;
      word-break: break-word;
    }
    .msg-chips {
      display: flex;
      flex-wrap: wrap;
      gap: 5px;
      margin-top: 3px;
    }
    .code-chip {
      appearance: none;
      background: rgba(197, 180, 243, 0.14);
      border: 1px solid rgba(197, 180, 243, 0.30);
      border-radius: 5px;
      color: #e8e6f0;
      cursor: pointer;
      font-family: inherit;
      font-size: 11px;
      font-weight: 600;
      padding: 3px 8px;
    }
    .code-chip:hover {
      background: rgba(197, 180, 243, 0.24);
    }
    .link-chip {
      color: #c5b4f3;
      font-size: 11px;
      text-decoration: underline;
      max-width: 100%;
      overflow: hidden;
      text-overflow: ellipsis;
      white-space: nowrap;
      display: inline-block;
      padding: 2px 0;
    }
  `;

  try {
    const sheet = new CSSStyleSheet();
    sheet.replaceSync(cssText);
    shadow.adoptedStyleSheets = [sheet];
  } catch (_) {
    const st = document.createElement('style');
    st.textContent = cssText;
    shadow.appendChild(st);
  }

  // Subtle native-feeling icon trigger inside focused/hovered signup email input.
  const triggerBtn = document.createElement('button');
  triggerBtn.type = 'button';
  triggerBtn.className = 'trigger-icon-btn';
  triggerBtn.title = 'Generate burner email (Flurry)';
  triggerBtn.setAttribute('aria-label', 'Generate burner email');
  triggerBtn.innerHTML =
    '<svg viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.35" stroke-linecap="round" stroke-linejoin="round">' +
      '<rect x="2" y="3.5" width="12" height="9" rx="1.8"/>' +
      '<path d="m2.6 4.4 5.4 4.1 5.4-4.1"/>' +
    '</svg>';

  const popup = document.createElement('div');
  popup.className = 'popup';

  const header = document.createElement('div');
  header.className = 'popup-header';
  const titleWrap = document.createElement('span');
  titleWrap.className = 'popup-title';
  const titleName = document.createElement('span');
  titleName.textContent = 'Burner Mail';
  const statusText = document.createElement('span');
  statusText.className = 'popup-status';
  statusText.textContent = '';
  titleWrap.appendChild(titleName);
  titleWrap.appendChild(statusText);

  const headerActions = document.createElement('div');
  headerActions.className = 'header-actions';
  const newBtn = document.createElement('button');
  newBtn.type = 'button';
  newBtn.className = 'hdr-btn';
  newBtn.textContent = 'New';
  const collapseBtn = document.createElement('button');
  collapseBtn.type = 'button';
  collapseBtn.className = 'hdr-btn';
  collapseBtn.title = 'Minimize / Expand';
  collapseBtn.textContent = '\u25be';
  collapseBtn.style.display = 'none';
  const closeBtn = document.createElement('button');
  closeBtn.type = 'button';
  closeBtn.className = 'hdr-btn';
  closeBtn.textContent = '\u00d7';
  headerActions.appendChild(newBtn);
  headerActions.appendChild(collapseBtn);
  headerActions.appendChild(closeBtn);
  header.appendChild(titleWrap);
  header.appendChild(headerActions);

  const providerRow = document.createElement('div');
  providerRow.className = 'provider-row';
  const providerBtn = document.createElement('button');
  providerBtn.type = 'button';
  providerBtn.className = 'provider-btn';
  providerBtn.textContent = 'Built-in \u25be';
  const providerMenu = document.createElement('div');
  providerMenu.className = 'provider-menu';
  const settingsLinkBtn = document.createElement('button');
  settingsLinkBtn.type = 'button';
  settingsLinkBtn.className = 'hdr-btn';
  settingsLinkBtn.textContent = 'Privacy settings';
  providerRow.appendChild(providerBtn);
  providerRow.appendChild(providerMenu);
  providerRow.appendChild(settingsLinkBtn);

  const addrBar = document.createElement('div');
  addrBar.className = 'addr-bar';
  const addrText = document.createElement('span');
  addrText.className = 'addr-text';
  addrText.textContent = 'Click icon to generate\u2026';
  const copyBtn = document.createElement('button');
  copyBtn.type = 'button';
  copyBtn.className = 'copy-btn';
  copyBtn.textContent = 'Copy';
  addrBar.appendChild(addrText);
  addrBar.appendChild(copyBtn);

  const fwdNote = document.createElement('div');
  fwdNote.className = 'fwd-note';
  fwdNote.textContent = 'Messages to this alias forward to your linked inbox.';

  const msgList = document.createElement('div');
  msgList.className = 'messages';

  popup.appendChild(header);
  popup.appendChild(providerRow);
  popup.appendChild(addrBar);
  popup.appendChild(fwdNote);
  popup.appendChild(msgList);

  shadow.appendChild(triggerBtn);
  shadow.appendChild(popup);
  root.appendChild(host);

  let burnerEnabled = true;
  let activeProvider = 'builtin';
  let supportsPolling = true;
  let activeInput = null;
  let hoveredInput = null;
  let targetInputForFill = null;
  let currentEmail = '';
  let pollTimer = null;
  let createTimer = null;
  let creating = false;
  let btnHovered = false;

  function renderProviderUi() {
    const found = PROVIDERS.find(p => p.id === activeProvider) || PROVIDERS[0];
    providerBtn.textContent = found.label + ' \u25be';
    providerMenu.textContent = '';
    for (const p of PROVIDERS) {
      const opt = document.createElement('button');
      opt.type = 'button';
      opt.className = 'provider-opt' + (p.id === activeProvider ? ' selected' : '');
      opt.textContent = p.label;
      opt.addEventListener('click', (e) => {
        e.stopPropagation();
        providerMenu.classList.remove('open');
        if (p.id !== activeProvider) {
          activeProvider = p.id;
          renderProviderUi();
          sendIpc({ cmd: 'burner_set_provider', provider: p.id });
          requestCreateMailbox(true);
        }
      });
      providerMenu.appendChild(opt);
    }
  }

  function isFieldActiveOrHovered(el) {
    if (!el) return false;
    if (document.activeElement === el) return true;
    if (hoveredInput === el || btnHovered) return true;
    if (currentEmail && el.value === currentEmail) return true;
    return false;
  }

  function positionTrigger() {
    if (!burnerEnabled || !activeInput || !document.contains(activeInput) ||
        window.__flurryEditPageToggleOff || !isEmailInput(activeInput) ||
        !isSignUpContext(activeInput) || !isFieldActiveOrHovered(activeInput)) {
      triggerBtn.classList.remove('visible');
      return;
    }
    const rect = activeInput.getBoundingClientRect();
    if (rect.width < 120 || rect.height < 22 || rect.bottom < 0 ||
        rect.top > window.innerHeight) {
      triggerBtn.classList.remove('visible');
      return;
    }
    triggerBtn.classList.toggle('active', Boolean(currentEmail && activeInput.value === currentEmail));
    triggerBtn.classList.add('visible');
    const bw = 24;
    const bh = 24;
    let left = Math.max(8, Math.min(rect.right - bw - 8, window.innerWidth - bw - 8));
    let top = Math.max(8, Math.min(rect.top + (rect.height - bh) / 2, window.innerHeight - bh - 8));
    triggerBtn.style.left = Math.round(left) + 'px';
    triggerBtn.style.top = Math.round(top) + 'px';
  }

  function scanForEmailInput() {
    if (!burnerEnabled) {
      triggerBtn.classList.remove('visible');
      popup.classList.remove('open');
      return;
    }
    if (document.activeElement instanceof HTMLInputElement &&
        isEmailInput(document.activeElement) &&
        isSignUpContext(document.activeElement)) {
      activeInput = document.activeElement;
      positionTrigger();
      return;
    }
    if (hoveredInput instanceof HTMLInputElement &&
        isEmailInput(hoveredInput) &&
        isSignUpContext(hoveredInput)) {
      activeInput = hoveredInput;
      positionTrigger();
      return;
    }
    if (activeInput && document.contains(activeInput) &&
        isEmailInput(activeInput) && isSignUpContext(activeInput)) {
      positionTrigger();
      return;
    }
    activeInput = null;
    triggerBtn.classList.remove('visible');
  }

  function startPolling() {
    if (pollTimer) clearInterval(pollTimer);
    if (!supportsPolling) return;
    pollTimer = setInterval(() => {
      if (popup.classList.contains('open') && currentEmail && supportsPolling) {
        sendIpc({ cmd: 'burner_poll' });
      }
    }, 3000);
  }

  function stopPolling() {
    if (pollTimer) {
      clearInterval(pollTimer);
      pollTimer = null;
    }
  }

  function requestCreateMailbox(force) {
    if (!burnerEnabled) return;
    if (creating && !force) return;
    if (createTimer) {
      clearTimeout(createTimer);
      createTimer = null;
    }
    creating = true;
    currentEmail = '';
    stopPolling();
    renderMessages([]);
    fwdNote.classList.remove('visible');
    addrText.classList.remove('err');
    triggerBtn.classList.add('creating');
    statusText.textContent = '\u00b7 Creating\u2026';
    addrText.textContent = 'Creating address\u2026';
    popup.classList.add('open');
    popup.classList.remove('collapsed');
    sendIpc({
      cmd: 'burner_create',
      provider: activeProvider,
      hostname: location.hostname || '',
    });
    createTimer = setTimeout(() => {
      if (!creating) return;
      creating = false;
      triggerBtn.classList.remove('creating');
      statusText.textContent = '\u00b7 Timed out';
      addrText.textContent = 'Timed out \u2014 click New';
    }, 14000);
  }

  function extractCodes(text) {
    const out = [];
    if (!text) return out;
    const seen = new Set();
    const contextual = text.match(/(?:code|otp|pin|verification|confirm|passcode)[^\d]{0,18}(\d{4,8})\b/gi);
    if (contextual) {
      for (const m of contextual) {
        const d = m.match(/\d{4,8}/);
        if (d && !seen.has(d[0])) {
          seen.add(d[0]);
          out.push(d[0]);
        }
      }
    }
    if (out.length === 0) {
      const multiDigits = text.match(/\b\d{5,6}\b/g);
      if (multiDigits) {
        for (const c of multiDigits.slice(0, 2)) {
          if (!seen.has(c)) {
            seen.add(c);
            out.push(c);
          }
        }
      }
    }
    return out.slice(0, 3);
  }

  function extractLinks(text) {
    const out = [];
    if (!text) return out;
    const matches = text.match(/https?:\/\/[^\s"'<>()]+/gi);
    if (!matches) return out;
    const seen = new Set();
    for (const raw of matches) {
      const clean = raw.replace(/[.,;!?)]+$/, '');
      if (seen.has(clean)) continue;
      if (/unsubscribe|privacy|terms|w3\.org/i.test(clean)) continue;
      seen.add(clean);
      out.push(clean);
      if (out.length >= 3) break;
    }
    return out;
  }

  function renderMessages(messages) {
    msgList.textContent = '';
    if (!supportsPolling) {
      msgList.classList.remove('has-items');
      collapseBtn.style.display = 'none';
      return;
    }
    if (!messages || messages.length === 0) {
      msgList.classList.remove('has-items');
      collapseBtn.style.display = 'none';
      if (currentEmail) {
        statusText.textContent = '\u00b7 Waiting\u2026';
      }
      return;
    }
    msgList.classList.add('has-items');
    collapseBtn.style.display = '';
    statusText.textContent =
        messages.length === 1 ? '\u00b7 1 mail' : '\u00b7 ' + messages.length + ' mails';
    for (const msg of messages) {
      const row = document.createElement('div');
      row.className = 'msg-row';

      const fromEl = document.createElement('div');
      fromEl.className = 'msg-from';
      fromEl.textContent = msg.from || 'Unknown sender';

      const subjEl = document.createElement('div');
      subjEl.className = 'msg-subject';
      subjEl.textContent = msg.subject || '(No subject)';

      const bodyText = (msg.text || '').trim();
      const previewEl = document.createElement('div');
      previewEl.className = 'msg-preview';
      previewEl.textContent = bodyText.length > 220 ? bodyText.slice(0, 220) + '\u2026' : bodyText;

      row.appendChild(fromEl);
      row.appendChild(subjEl);
      if (bodyText) row.appendChild(previewEl);

      const fullSearch = (msg.subject || '') + '\n' + bodyText;
      const codes = extractCodes(fullSearch);
      const links = extractLinks(bodyText);
      if (codes.length > 0 || links.length > 0) {
        const chips = document.createElement('div');
        chips.className = 'msg-chips';
        for (const code of codes) {
          const btn = document.createElement('button');
          btn.type = 'button';
          btn.className = 'code-chip';
          btn.textContent = 'Copy code: ' + code;
          btn.addEventListener('click', () => {
            navigator.clipboard?.writeText(code).catch(() => {});
            btn.textContent = 'Copied';
            setTimeout(() => { btn.textContent = 'Copy code: ' + code; }, 1200);
          });
          chips.appendChild(btn);
        }
        for (const url of links) {
          if (!/^https?:\/\//i.test(url)) continue;
          const a = document.createElement('a');
          a.className = 'link-chip';
          a.href = url;
          a.target = '_blank';
          a.rel = 'noopener noreferrer';
          a.textContent = url.replace(/^https?:\/\//i, '');
          chips.appendChild(a);
        }
        row.appendChild(chips);
      }
      msgList.appendChild(row);
    }
  }

  window.__flurryBurnerIpcCallback = function(res) {
    if (!res || typeof res !== 'object') return;
    if (typeof res.enabled === 'boolean') {
      burnerEnabled = res.enabled;
      if (!burnerEnabled) {
        stopPolling();
        triggerBtn.classList.remove('visible');
        popup.classList.remove('open');
        return;
      }
    }
    if (typeof res.provider === 'string' && res.provider) {
      activeProvider = res.provider;
      renderProviderUi();
    }
    if (typeof res.polling === 'boolean') {
      supportsPolling = res.polling;
    }

    if (res.cmd === 'burner_create') {
      if (createTimer) {
        clearTimeout(createTimer);
        createTimer = null;
      }
      creating = false;
      triggerBtn.classList.remove('creating');
      if (res.ok && res.email) {
        currentEmail = res.email;
        addrText.classList.remove('err');
        addrText.textContent = res.email;
        if (targetInputForFill) {
          fillInputValue(targetInputForFill, res.email);
        }
        renderMessages([]);
        if (supportsPolling) {
          fwdNote.classList.remove('visible');
          statusText.textContent = '\u00b7 Waiting\u2026';
          startPolling();
          sendIpc({ cmd: 'burner_poll' });
        } else {
          stopPolling();
          statusText.textContent = '\u00b7 Ready';
          fwdNote.classList.add('visible');
        }
        positionTrigger();
      } else {
        statusText.textContent = '\u00b7 Setup needed';
        addrText.classList.add('err');
        addrText.textContent = res.error || 'Could not create burner address';
        fwdNote.classList.remove('visible');
      }
    } else if (res.cmd === 'burner_poll') {
      if (res.ok) {
        renderMessages(res.messages || []);
      }
    } else if (res.cmd === 'burner_state') {
      if (res.email) {
        currentEmail = res.email;
        addrText.classList.remove('err');
        addrText.textContent = res.email;
        positionTrigger();
      }
      const isTopFrame = (window === window.top);
      if (res.open && res.email && Boolean(res.inTop) === isTopFrame) {
        popup.classList.add('open');
        popup.classList.remove('collapsed');
        if (supportsPolling) {
          fwdNote.classList.remove('visible');
          renderMessages(res.messages || []);
          startPolling();
          sendIpc({ cmd: 'burner_poll' });
        } else {
          statusText.textContent = '\u00b7 Ready';
          fwdNote.classList.add('visible');
        }
      }
    }
  };

  triggerBtn.addEventListener('mouseenter', () => { btnHovered = true; positionTrigger(); });
  triggerBtn.addEventListener('mouseleave', () => { btnHovered = false; setTimeout(positionTrigger, 120); });
  triggerBtn.addEventListener('mousedown', (e) => {
    e.preventDefault();
    e.stopPropagation();
  });

  triggerBtn.addEventListener('click', (e) => {
    e.preventDefault();
    e.stopPropagation();
    targetInputForFill = activeInput;
    if (currentEmail) {
      fillInputValue(targetInputForFill, currentEmail);
      popup.classList.add('open');
      popup.classList.remove('collapsed');
      sendIpc({ cmd: 'burner_open' });
      if (supportsPolling) {
        startPolling();
        sendIpc({ cmd: 'burner_poll' });
      }
      positionTrigger();
      return;
    }
    requestCreateMailbox(false);
  });

  providerBtn.addEventListener('click', (e) => {
    e.stopPropagation();
    providerMenu.classList.toggle('open');
  });

  settingsLinkBtn.addEventListener('click', () => {
    sendIpc({ cmd: 'burner_open_settings' });
  });

  newBtn.addEventListener('click', () => {
    requestCreateMailbox(true);
  });

  collapseBtn.addEventListener('click', () => {
    const collapsed = popup.classList.toggle('collapsed');
    collapseBtn.textContent = collapsed ? '\u25b4' : '\u25be';
  });

  function copyAddress() {
    if (!currentEmail) return;
    navigator.clipboard?.writeText(currentEmail).catch(() => {});
    copyBtn.textContent = 'Copied';
    setTimeout(() => { copyBtn.textContent = 'Copy'; }, 1200);
  }
  copyBtn.addEventListener('click', copyAddress);
  addrText.addEventListener('click', copyAddress);

  closeBtn.addEventListener('click', () => {
    popup.classList.remove('open');
    stopPolling();
    sendIpc({ cmd: 'burner_close' });
  });

  document.addEventListener('click', () => {
    providerMenu.classList.remove('open');
  });

  document.addEventListener('focusin', (e) => {
    if (e.target instanceof HTMLInputElement && isEmailInput(e.target) &&
        isSignUpContext(e.target)) {
      activeInput = e.target;
      positionTrigger();
    } else {
      setTimeout(positionTrigger, 60);
    }
  }, true);

  document.addEventListener('mouseover', (e) => {
    if (e.target instanceof HTMLInputElement && isEmailInput(e.target) &&
        isSignUpContext(e.target)) {
      hoveredInput = e.target;
      activeInput = e.target;
      positionTrigger();
    } else if (hoveredInput && e.target !== hoveredInput) {
      hoveredInput = null;
      setTimeout(positionTrigger, 180);
    }
  }, true);

  window.addEventListener('scroll', positionTrigger, true);
  window.addEventListener('resize', positionTrigger);
  window.addEventListener('popstate', () => { setTimeout(scanForEmailInput, 250); });

  let scanTimer = null;
  const obs = new MutationObserver(() => {
    if (scanTimer) return;
    scanTimer = setTimeout(() => {
      scanTimer = null;
      scanForEmailInput();
    }, 280);
  });
  obs.observe(root, { childList: true, subtree: true });

  renderProviderUi();
  scanForEmailInput();
  sendIpc({ cmd: 'burner_state' });
})();)FLURRY_JS";

  return base::UTF8ToUTF16(script);
}

}  // namespace flurry
