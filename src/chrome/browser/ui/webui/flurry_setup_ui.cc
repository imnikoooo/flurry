// Copyright 2026 The Flurry Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/webui/flurry_setup_ui.h"

#include <stdint.h>

#include <memory>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/ref_counted_memory.h"
#include "base/memory/weak_ptr.h"
#include "base/values.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/importer/external_process_importer_host.h"
#include "chrome/browser/importer/importer_list.h"
#include "chrome/browser/importer/importer_progress_observer.h"
#include "chrome/browser/importer/profile_writer.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/search_engines/template_url_service_factory.h"
#include "chrome/browser/ui/webui/theme_source.h"
#include "chrome/common/pref_names.h"
#include "chrome/grit/chrome_unscaled_resources.h"
#include "components/prefs/pref_service.h"
#include "components/search_engines/template_url.h"
#include "components/search_engines/template_url_service.h"
#include "components/user_data_importer/common/importer_data_types.h"
#include "content/public/browser/url_data_source.h"
#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_data_source.h"
#include "content/public/browser/web_ui_message_handler.h"
#include "extensions/browser/disable_reason.h"
#include "extensions/browser/extension_registrar.h"
#include "extensions/browser/extension_registry.h"
#include "services/network/public/mojom/content_security_policy.mojom.h"
#include "ui/base/resource/resource_bundle.h"

namespace {

constexpr char kUBlockOriginId[] = "bojdighgpaidomfijbljemplcdipgahm";

std::string GetSetupHtml() {
  return R"HTML(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Welcome to Flurry</title>
<style>
  :root {
    color-scheme: dark;
    --bg: #0c0f15;
    --surface: #111620;
    --surface-row: #141a26;
    --surface-hover: #192030;
    --surface-selected: rgba(197, 180, 243, 0.08);
    --border: rgba(255, 255, 255, 0.08);
    --border-hover: rgba(255, 255, 255, 0.16);
    --border-active: rgba(197, 180, 243, 0.48);
    --divider: rgba(255, 255, 255, 0.06);
    --text: #e8e6f0;
    --text-soft: #c3bed2;
    --muted: #8b879c;
    --accent: #c5b4f3;
    --accent-text: #0c0f15;
  }
  * {
    box-sizing: border-box;
    scrollbar-width: thin;
    scrollbar-color: rgba(197, 180, 243, 0.28) transparent;
  }
  ::-webkit-scrollbar {
    width: 6px;
    height: 6px;
  }
  ::-webkit-scrollbar-track {
    background: transparent;
  }
  ::-webkit-scrollbar-thumb {
    background: rgba(197, 180, 243, 0.25);
    border-radius: 999px;
  }
  ::-webkit-scrollbar-thumb:hover {
    background: rgba(197, 180, 243, 0.45);
  }
  ::-webkit-scrollbar-button {
    display: none;
    width: 0;
    height: 0;
  }
  html, body {
    margin: 0;
    padding: 0;
    min-height: 100vh;
    color: var(--text);
    font-family: 'Google Sans', 'Plus Jakarta Sans', 'Segoe UI', system-ui, sans-serif;
    background-color: var(--bg);
    background-image:
      radial-gradient(ellipse 80% 50% at 50% -10%, rgba(197, 180, 243, 0.07), transparent 70%);
    -webkit-font-smoothing: antialiased;
  }
  body {
    display: flex;
    align-items: center;
    justify-content: center;
    padding: 36px 20px;
  }

  /* Centered Welcome card */
  .welcome {
    width: 100%;
    max-width: 480px;
    background: var(--surface);
    border: 1px solid var(--border);
    border-radius: 16px;
    padding: 44px 38px 38px;
    text-align: center;
    box-shadow: 0 24px 64px rgba(0, 0, 0, 0.45);
  }
  .welcome.hidden { display: none; }
  .welcome-logo {
    width: 64px;
    height: 64px;
    border-radius: 16px;
    display: block;
    margin: 0 auto 22px;
  }
  .welcome h1 {
    margin: 0 0 10px;
    font-size: 26px;
    font-weight: 600;
    letter-spacing: -0.025em;
  }
  .welcome p {
    margin: 0 0 28px;
    font-size: 14px;
    line-height: 1.6;
    color: var(--muted);
  }
  .welcome-actions {
    display: flex;
    justify-content: center;
    gap: 10px;
  }
  .welcome-meta {
    margin-top: 22px;
    padding-top: 18px;
    border-top: 1px solid var(--divider);
    display: flex;
    justify-content: center;
    gap: 18px;
    font-size: 12px;
    color: var(--muted);
  }

  /* Configuration shell */
  .shell {
    width: 100%;
    max-width: 720px;
    background: var(--surface);
    border: 1px solid var(--border);
    border-radius: 16px;
    padding: 26px 32px 28px;
    box-shadow: 0 24px 64px rgba(0, 0, 0, 0.45);
    display: none;
  }
  .shell.visible { display: block; }

  .topbar {
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 16px;
    padding-bottom: 16px;
    border-bottom: 1px solid var(--divider);
    flex-wrap: wrap;
  }
  .brand {
    display: flex;
    align-items: center;
    gap: 10px;
    font-size: 14.5px;
    font-weight: 600;
    letter-spacing: -0.01em;
  }
  .brand-icon {
    width: 22px;
    height: 22px;
    border-radius: 6px;
    display: block;
  }
  .steps {
    display: flex;
    align-items: center;
    gap: 4px;
    flex-wrap: wrap;
  }
  .step-pill {
    border: 1px solid transparent;
    background: transparent;
    color: var(--muted);
    font-family: inherit;
    font-size: 12px;
    font-weight: 500;
    padding: 5px 10px;
    border-radius: 999px;
    cursor: pointer;
    transition: background 0.14s ease, border-color 0.14s ease, color 0.14s ease;
  }
  .step-pill:hover {
    color: var(--text);
    background: rgba(255, 255, 255, 0.04);
  }
  .step-pill.active {
    border-color: var(--border-active);
    color: var(--accent);
    background: var(--surface-selected);
  }
  .step-pill.done {
    color: var(--text-soft);
  }

  .progress-rail {
    height: 2px;
    width: 100%;
    background: rgba(255, 255, 255, 0.05);
    border-radius: 2px;
    margin: 0 0 24px;
    overflow: hidden;
  }
  .progress-fill {
    height: 100%;
    width: 20%;
    background: var(--accent);
    border-radius: 2px;
    transition: width 220ms cubic-bezier(0.2, 0.8, 0.2, 1);
  }

  h2 {
    margin: 0 0 6px;
    font-size: 20px;
    font-weight: 600;
    letter-spacing: -0.02em;
  }
  .subtitle {
    margin: 0 0 20px;
    font-size: 13.5px;
    line-height: 1.55;
    color: var(--muted);
  }

  .panel { display: none; }
  .panel.active {
    display: block;
    animation: fadeIn 140ms ease;
  }
  @keyframes fadeIn {
    from { opacity: 0; transform: translateY(3px); }
    to { opacity: 1; transform: translateY(0); }
  }

  /* Search engine list */
  .engine-list {
    display: flex;
    flex-direction: column;
    gap: 6px;
    margin-bottom: 22px;
    max-height: 360px;
    overflow-y: auto;
    padding-right: 2px;
  }
  .engine-row {
    display: flex;
    align-items: center;
    gap: 12px;
    width: 100%;
    padding: 10px 13px;
    background: var(--surface-row);
    border: 1px solid var(--border);
    border-radius: 10px;
    color: var(--text);
    font-family: inherit;
    text-align: left;
    cursor: pointer;
    transition: background 0.12s ease, border-color 0.12s ease;
  }
  .engine-row:hover {
    background: var(--surface-hover);
    border-color: var(--border-hover);
  }
  .engine-row.selected {
    border-color: var(--border-active);
    background: var(--surface-selected);
  }
  .item-glyph {
    width: 30px;
    height: 30px;
    border-radius: 8px;
    flex-shrink: 0;
    display: inline-flex;
    align-items: center;
    justify-content: center;
    background: rgba(255, 255, 255, 0.03);
    border: 1px solid var(--border);
    color: var(--muted);
  }
  .engine-row.selected .item-glyph {
    border-color: var(--border-active);
    color: var(--accent);
    background: rgba(197, 180, 243, 0.10);
  }
  .item-glyph svg {
    width: 15px;
    height: 15px;
    display: block;
  }
  .engine-body {
    flex: 1;
    min-width: 0;
  }
  .engine-top {
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 8px;
  }
  .engine-name {
    font-size: 13.5px;
    font-weight: 600;
  }
  .engine-meta {
    font-size: 11px;
    font-weight: 500;
    padding: 2px 8px;
    border-radius: 999px;
    border: 1px solid var(--border);
    color: var(--text-soft);
    background: rgba(255, 255, 255, 0.02);
    white-space: nowrap;
  }
  .engine-meta.meta-tracks {
    color: var(--muted);
    border-color: rgba(255, 255, 255, 0.06);
  }
  .engine-desc {
    font-size: 12px;
    color: var(--muted);
    margin-top: 2px;
  }

  /* Layout density cards */
  .layout-grid {
    display: grid;
    grid-template-columns: repeat(2, minmax(0, 1fr));
    gap: 12px;
    margin-bottom: 24px;
  }
  .layout-card {
    background: var(--surface-row);
    border: 1px solid var(--border);
    border-radius: 12px;
    padding: 14px;
    color: var(--text);
    font-family: inherit;
    text-align: left;
    cursor: pointer;
    transition: background 0.14s ease, border-color 0.14s ease;
  }
  .layout-card:hover {
    background: var(--surface-hover);
    border-color: var(--border-hover);
  }
  .layout-card.selected {
    border-color: var(--border-active);
    background: var(--surface-selected);
  }
  .layout-preview {
    width: 100%;
    height: 76px;
    border-radius: 8px;
    background: #0b0e14;
    border: 1px solid var(--border);
    padding: 8px;
    margin-bottom: 12px;
    display: flex;
    align-items: center;
    justify-content: center;
    color: var(--muted);
  }
  .layout-card.selected .layout-preview {
    border-color: rgba(197, 180, 243, 0.28);
    color: var(--accent);
  }
  .layout-preview svg {
    width: 100%;
    height: 100%;
    display: block;
  }
  .layout-title {
    font-size: 13.5px;
    font-weight: 600;
    margin-bottom: 4px;
  }
  .layout-desc {
    font-size: 12px;
    line-height: 1.4;
    color: var(--muted);
  }

  /* Privacy group cards */
  .privacy-stack {
    display: flex;
    flex-direction: column;
    gap: 14px;
    margin-bottom: 22px;
  }
  .privacy-group {
    background: var(--surface-row);
    border: 1px solid var(--border);
    border-radius: 12px;
    padding: 15px 16px;
  }
  .privacy-head {
    display: flex;
    align-items: flex-start;
    justify-content: space-between;
    gap: 12px;
    margin-bottom: 10px;
  }
  .privacy-head-left {
    display: flex;
    align-items: flex-start;
    gap: 11px;
  }
  .privacy-title {
    font-size: 13.5px;
    font-weight: 600;
    color: var(--text);
  }
  .privacy-sub {
    font-size: 12px;
    line-height: 1.45;
    color: var(--muted);
    margin-top: 2px;
  }

  .pill-switch {
    appearance: none;
    position: relative;
    width: 38px;
    height: 22px;
    border-radius: 999px;
    border: 1px solid var(--border-hover);
    background: #10141e;
    cursor: pointer;
    flex-shrink: 0;
    transition: background 0.15s ease, border-color 0.15s ease;
  }
  .pill-switch::after {
    content: "";
    position: absolute;
    top: 2px;
    left: 2px;
    width: 16px;
    height: 16px;
    border-radius: 50%;
    background: var(--muted);
    transition: transform 0.15s ease, background 0.15s ease;
  }
  .pill-switch[aria-checked="true"] {
    background: rgba(197, 180, 243, 0.22);
    border-color: var(--border-active);
  }
  .pill-switch[aria-checked="true"]::after {
    transform: translateX(16px);
    background: var(--accent);
  }

  .choice-row {
    display: grid;
    grid-template-columns: 1fr 1fr;
    gap: 10px;
  }
  .choice-btn {
    background: var(--surface);
    border: 1px solid var(--border);
    border-radius: 9px;
    padding: 12px 13px;
    cursor: pointer;
    color: var(--text);
    font-family: inherit;
    text-align: left;
    transition: border-color 0.12s ease, background 0.12s ease;
  }
  .choice-btn:hover { background: var(--surface-hover); border-color: var(--border-hover); }
  .choice-btn.selected { border-color: var(--border-active); background: var(--surface-selected); }
  .choice-btn strong { display: block; font-size: 13px; font-weight: 600; margin-bottom: 3px; }
  .choice-btn span { display: block; font-size: 12px; color: var(--muted); line-height: 1.4; }

  /* Password managers grid */
  .pm-grid {
    display: grid;
    grid-template-columns: repeat(2, minmax(0, 1fr));
    gap: 10px;
    margin-bottom: 24px;
  }
  .pm-card {
    display: flex;
    align-items: center;
    gap: 12px;
    background: var(--surface-row);
    border: 1px solid var(--border);
    border-radius: 10px;
    padding: 13px 14px;
    text-decoration: none;
    color: var(--text);
    transition: background 0.12s ease, border-color 0.12s ease;
  }
  .pm-card:hover { background: var(--surface-hover); border-color: var(--border-hover); }
  .pm-title { font-size: 13.5px; font-weight: 600; margin-bottom: 2px; }
  .pm-desc { font-size: 12px; color: var(--muted); line-height: 1.35; }

  /* Custom dark-graphite Import box */
  .import-box {
    background: var(--surface-row);
    border: 1px solid var(--border);
    border-radius: 12px;
    padding: 16px;
    margin-bottom: 24px;
  }
  .field-label {
    display: block;
    font-size: 12px;
    color: var(--muted);
    margin-bottom: 6px;
  }
  .custom-select {
    position: relative;
    margin-bottom: 14px;
  }
  .custom-select-trigger {
    width: 100%;
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 10px;
    background: var(--surface);
    color: var(--text);
    border: 1px solid var(--border);
    border-radius: 8px;
    padding: 9px 12px;
    font-family: inherit;
    font-size: 13px;
    text-align: left;
    cursor: pointer;
    transition: border-color 0.12s ease, background 0.12s ease;
  }
  .custom-select-trigger:hover {
    border-color: var(--border-hover);
    background: var(--surface-hover);
  }
  .custom-select.open .custom-select-trigger {
    border-color: var(--border-active);
  }
  .custom-select-trigger svg {
    width: 14px;
    height: 14px;
    color: var(--muted);
    flex-shrink: 0;
    transition: transform 0.15s ease;
  }
  .custom-select.open .custom-select-trigger svg {
    transform: rotate(180deg);
  }
  .custom-select-menu {
    display: none;
    position: absolute;
    left: 0;
    right: 0;
    top: calc(100% + 4px);
    z-index: 20;
    background: #131823;
    border: 1px solid var(--border-hover);
    border-radius: 8px;
    padding: 4px;
    max-height: 210px;
    overflow-y: auto;
    box-shadow: 0 12px 28px rgba(0, 0, 0, 0.45);
  }
  .custom-select.open .custom-select-menu {
    display: block;
  }
  .custom-select-option {
    width: 100%;
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 8px;
    padding: 8px 10px;
    background: transparent;
    border: none;
    border-radius: 6px;
    color: var(--text);
    font-family: inherit;
    font-size: 13px;
    text-align: left;
    cursor: pointer;
  }
  .custom-select-option:hover {
    background: var(--surface-hover);
  }
  .custom-select-option.selected {
    background: var(--surface-selected);
  }
  .custom-select-option svg {
    width: 14px;
    height: 14px;
    opacity: 0;
    color: var(--accent);
  }
  .custom-select-option.selected svg {
    opacity: 1;
  }

  .checks {
    display: grid;
    grid-template-columns: repeat(2, minmax(0, 1fr));
    gap: 8px;
    margin-bottom: 14px;
  }
  .chk-btn {
    display: flex;
    align-items: center;
    gap: 10px;
    padding: 9px 11px;
    background: var(--surface);
    border: 1px solid var(--border);
    border-radius: 8px;
    color: var(--text);
    font-family: inherit;
    font-size: 13px;
    text-align: left;
    cursor: pointer;
    transition: background 0.12s ease, border-color 0.12s ease;
  }
  .chk-btn:hover {
    background: var(--surface-hover);
    border-color: var(--border-hover);
  }
  .chk-btn[aria-checked="true"] {
    border-color: var(--border-active);
    background: var(--surface-selected);
  }
  .chk-box {
    width: 16px;
    height: 16px;
    border-radius: 4px;
    border: 1px solid rgba(255, 255, 255, 0.2);
    background: #0d1119;
    display: inline-flex;
    align-items: center;
    justify-content: center;
    flex-shrink: 0;
    transition: background 0.12s ease, border-color 0.12s ease;
  }
  .chk-btn[aria-checked="true"] .chk-box {
    background: var(--accent);
    border-color: var(--accent);
  }
  .chk-box svg {
    width: 11px;
    height: 11px;
    opacity: 0;
    color: #0c0f15;
  }
  .chk-btn[aria-checked="true"] .chk-box svg {
    opacity: 1;
  }

  .import-actions {
    display: flex;
    gap: 8px;
    flex-wrap: wrap;
  }
  .status-line {
    font-size: 12px;
    color: var(--muted);
    min-height: 18px;
    margin-top: 8px;
  }
  .consent-note {
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 12px;
    padding: 12px 14px;
    background: var(--surface);
    border: 1px solid var(--border);
    border-radius: 9px;
    margin-bottom: 14px;
    font-size: 12.5px;
    line-height: 1.45;
    color: var(--text-soft);
  }
  .modal-backdrop {
    position: fixed;
    inset: 0;
    background: rgba(6, 8, 13, 0.72);
    backdrop-filter: blur(8px);
    -webkit-backdrop-filter: blur(8px);
    display: none;
    align-items: center;
    justify-content: center;
    padding: 20px;
    z-index: 100;
  }
  .modal-backdrop.open {
    display: flex;
  }
  .modal-card {
    width: 100%;
    max-width: 440px;
    background: #121722;
    border: 1px solid rgba(197, 180, 243, 0.24);
    border-radius: 14px;
    padding: 24px 24px 20px;
    box-shadow: 0 24px 64px rgba(0, 0, 0, 0.60);
  }
  .modal-card h3 {
    margin: 0 0 8px;
    font-size: 17px;
    font-weight: 600;
    letter-spacing: -0.015em;
    color: var(--text);
  }
  .modal-card p {
    margin: 0 0 10px;
    font-size: 13px;
    line-height: 1.55;
    color: var(--text-soft);
  }
  .modal-privacy {
    font-size: 12px !important;
    color: var(--muted) !important;
    background: rgba(255, 255, 255, 0.03);
    border: 1px solid var(--border);
    border-radius: 8px;
    padding: 9px 11px;
    margin-bottom: 18px !important;
  }
  .modal-actions {
    display: flex;
    justify-content: flex-end;
    gap: 8px;
  }

  /* Restrained dark buttons & footer */
  .footer {
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 12px;
    padding-top: 18px;
    border-top: 1px solid var(--divider);
  }
  .footer-right {
    display: flex;
    align-items: center;
    gap: 8px;
  }
  .btn {
    border: 1px solid var(--border);
    background: var(--surface-row);
    color: var(--text);
    font-family: inherit;
    border-radius: 9px;
    padding: 8px 16px;
    font-size: 13px;
    font-weight: 500;
    cursor: pointer;
    transition: background 0.12s ease, border-color 0.12s ease, color 0.12s ease;
  }
  .btn:hover:not(:disabled) {
    background: var(--surface-hover);
    border-color: var(--border-hover);
  }
  .btn:disabled {
    opacity: 0.45;
    cursor: default;
  }
  .btn-primary {
    background: rgba(197, 180, 243, 0.16);
    border-color: var(--border-active);
    color: #f0ecf9;
    font-weight: 500;
  }
  .btn-primary:hover:not(:disabled) {
    background: rgba(197, 180, 243, 0.24);
    border-color: rgba(197, 180, 243, 0.65);
  }
  .btn-accent {
    background: var(--accent);
    border-color: transparent;
    color: var(--accent-text);
    font-weight: 600;
  }
  .btn-accent:hover:not(:disabled) {
    background: #d3c5f8;
  }
  .btn-ghost {
    background: transparent;
    border-color: transparent;
    color: var(--muted);
  }
  .btn-ghost:hover:not(:disabled) {
    background: rgba(255, 255, 255, 0.04);
    border-color: transparent;
    color: var(--text);
  }

  @media (max-width: 620px) {
    .layout-grid, .choice-row, .pm-grid, .checks {
      grid-template-columns: 1fr;
    }
  }
</style>
</head>
<body>
  <!-- Welcome screen: Welcome to Flurry -->
  <div class="welcome" id="welcomeScreen">
    <img class="welcome-logo" src="chrome://flurry-setup/logo.png" alt="Flurry">
    <h1>Welcome to Flurry</h1>
    <p>A quiet, ungoogled browser with built-in ad blocking, clean link copying, and flexible layouts. Start immediately with sensible defaults or tailor it in under a minute.</p>
    <div class="welcome-actions">
      <button type="button" class="btn" onclick="useDefaults()">Use defaults</button>
      <button type="button" class="btn btn-accent" onclick="startConfigure()">Get started &rarr;</button>
    </div>
    <div class="welcome-meta">
      <span>Zero telemetry</span>
      <span>&middot;</span>
      <span>uBlock Origin ready</span>
      <span>&middot;</span>
      <span>Clean links</span>
    </div>
  </div>

  <!-- Step-by-step configuration -->
  <div class="shell" id="configShell">
    <div class="topbar">
      <div class="brand">
        <img class="brand-icon" src="chrome://flurry-setup/logo64.png" alt="Flurry">
        <span>Flurry</span>
      </div>
      <div class="steps" id="stepPills">
        <button type="button" class="step-pill active" data-step="1">1 &middot; Search</button>
        <button type="button" class="step-pill" data-step="2">2 &middot; Layout</button>
        <button type="button" class="step-pill" data-step="3">3 &middot; Privacy</button>
        <button type="button" class="step-pill" data-step="4">4 &middot; Passwords</button>
        <button type="button" class="step-pill" data-step="5">5 &middot; Import</button>
      </div>
    </div>
    <div class="progress-rail"><div class="progress-fill" id="progressFill"></div></div>

    <!-- Step 1: Search engine -->
    <div class="panel active" id="step1">
      <h2>Search engine</h2>
      <p class="subtitle">Applied immediately to your address bar. Ordered from privacy-first engines to services that log queries.</p>
      <div class="engine-list" id="engineList"></div>
      <div class="footer">
        <button type="button" class="btn btn-ghost" onclick="backToWelcome()">&larr; Back</button>
        <div class="footer-right">
          <button type="button" class="btn btn-primary" onclick="goStep(2)">Next &rarr;</button>
        </div>
      </div>
    </div>

    <!-- Step 2: Layout density -->
    <div class="panel" id="step2">
      <h2>Workspace layout</h2>
      <p class="subtitle">Pick how your tabs and toolbar stack. Changes apply live so you can preview right away.</p>
      <div class="layout-grid">
        <button type="button" class="layout-card" id="layoutCompact" onclick="chooseLayout('compact')">
          <div class="layout-preview" aria-hidden="true">
            <svg viewBox="0 0 180 60" fill="none">
              <rect x="4" y="6" width="172" height="48" rx="6" stroke="currentColor" stroke-opacity="0.32" stroke-width="1.2"/>
              <rect x="10" y="12" width="14" height="10" rx="2.5" fill="currentColor" fill-opacity="0.24"/>
              <rect x="28" y="12" width="52" height="10" rx="5" stroke="currentColor" stroke-opacity="0.7" stroke-width="1.2"/>
              <rect x="86" y="12" width="28" height="10" rx="3" fill="currentColor" fill-opacity="0.4"/>
              <rect x="118" y="12" width="24" height="10" rx="3" fill="currentColor" fill-opacity="0.18"/>
              <rect x="156" y="13" width="14" height="8" rx="2" fill="currentColor" fill-opacity="0.2"/>
              <line x1="5" y1="27" x2="175" y2="27" stroke="currentColor" stroke-opacity="0.2"/>
            </svg>
          </div>
          <div class="layout-title">Compact</div>
          <div class="layout-desc">Tabs and compact address bar share a single clean top row.</div>
        </button>

        <button type="button" class="layout-card" id="layoutDynamic" onclick="chooseLayout('dynamic')">
          <div class="layout-preview" aria-hidden="true">
            <svg viewBox="0 0 180 60" fill="none">
              <rect x="4" y="6" width="172" height="48" rx="6" stroke="currentColor" stroke-opacity="0.32" stroke-width="1.2"/>
              <rect x="10" y="11" width="18" height="9" rx="2.5" fill="currentColor" fill-opacity="0.22"/>
              <rect x="34" y="11" width="104" height="9" rx="4.5" stroke="currentColor" stroke-opacity="0.7" stroke-width="1.2"/>
              <rect x="154" y="11" width="16" height="9" rx="2" fill="currentColor" fill-opacity="0.2"/>
              <line x1="5" y1="24" x2="175" y2="24" stroke="currentColor" stroke-opacity="0.2"/>
              <rect x="10" y="28" width="44" height="9" rx="3" fill="currentColor" fill-opacity="0.4"/>
              <rect x="58" y="28" width="44" height="9" rx="3" fill="currentColor" fill-opacity="0.18"/>
              <line x1="5" y1="40" x2="175" y2="40" stroke="currentColor" stroke-opacity="0.15"/>
            </svg>
          </div>
          <div class="layout-title">Dynamic</div>
          <div class="layout-desc">Full-width toolbar at top, with a dedicated tab strip beneath it.</div>
        </button>

        <button type="button" class="layout-card" id="layoutClassic" onclick="chooseLayout('classic')">
          <div class="layout-preview" aria-hidden="true">
            <svg viewBox="0 0 180 60" fill="none">
              <rect x="4" y="6" width="172" height="48" rx="6" stroke="currentColor" stroke-opacity="0.32" stroke-width="1.2"/>
              <rect x="10" y="11" width="46" height="9" rx="3" fill="currentColor" fill-opacity="0.4"/>
              <rect x="60" y="11" width="46" height="9" rx="3" fill="currentColor" fill-opacity="0.18"/>
              <rect x="154" y="11" width="16" height="9" rx="2" fill="currentColor" fill-opacity="0.2"/>
              <line x1="5" y1="24" x2="175" y2="24" stroke="currentColor" stroke-opacity="0.15"/>
              <rect x="10" y="28" width="18" height="9" rx="2.5" fill="currentColor" fill-opacity="0.22"/>
              <rect x="34" y="28" width="136" height="9" rx="4.5" stroke="currentColor" stroke-opacity="0.7" stroke-width="1.2"/>
              <line x1="5" y1="40" x2="175" y2="40" stroke="currentColor" stroke-opacity="0.2"/>
            </svg>
          </div>
          <div class="layout-title">Classic</div>
          <div class="layout-desc">Familiar Chromium order with tabs on top and toolbar below.</div>
        </button>

        <button type="button" class="layout-card" id="layoutVertical" onclick="chooseLayout('vertical')">
          <div class="layout-preview" aria-hidden="true">
            <svg viewBox="0 0 180 60" fill="none">
              <rect x="4" y="6" width="172" height="48" rx="6" stroke="currentColor" stroke-opacity="0.32" stroke-width="1.2"/>
              <rect x="10" y="11" width="136" height="8" rx="4" stroke="currentColor" stroke-opacity="0.7" stroke-width="1.2"/>
              <rect x="154" y="11" width="16" height="8" rx="2" fill="currentColor" fill-opacity="0.2"/>
              <line x1="5" y1="23" x2="175" y2="23" stroke="currentColor" stroke-opacity="0.18"/>
              <rect x="10" y="27" width="38" height="7" rx="2.5" fill="currentColor" fill-opacity="0.4"/>
              <rect x="10" y="37" width="38" height="7" rx="2.5" fill="currentColor" fill-opacity="0.18"/>
              <line x1="54" y1="23" x2="54" y2="54" stroke="currentColor" stroke-opacity="0.18"/>
            </svg>
          </div>
          <div class="layout-title">Vertical</div>
          <div class="layout-desc">Sidebar tab strip along the left edge with a clean top omnibox.</div>
        </button>
      </div>
      <div class="footer">
        <button type="button" class="btn btn-ghost" onclick="goStep(1)">&larr; Back</button>
        <div class="footer-right">
          <button type="button" class="btn btn-primary" onclick="goStep(3)">Next &rarr;</button>
        </div>
      </div>
    </div>

    <!-- Step 3: Core privacy defaults -->
    <div class="panel" id="step3">
      <h2>Privacy defaults</h2>
      <p class="subtitle">Configure ad blocking, link tracking cleanup, and WebRTC IP protection. Everything stays toggleable in Settings.</p>
      <div class="privacy-stack">
        <!-- uBlock Origin -->
        <div class="privacy-group">
          <div class="privacy-head" style="margin-bottom: 0;">
            <div class="privacy-head-left">
              <span class="item-glyph" aria-hidden="true">
                <svg viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.4"><path d="M8 1.8 13 3.6v4.1c0 3.3-2.1 5.6-5 6.5-2.9-.9-5-3.2-5-6.5V3.6L8 1.8Z"/><path d="m6 8.1 1.4 1.4 2.8-3"/></svg>
              </span>
              <div>
                <div class="privacy-title">Block ads &amp; trackers with uBlock Origin</div>
                <div class="privacy-sub">Pre-bundled content blocker to stop intrusive ads and tracking scripts.</div>
              </div>
            </div>
            <button type="button" class="pill-switch" role="switch" id="swAdBlock" aria-checked="true" aria-label="Block ads with uBlock Origin" onclick="toggleAdBlocker()"></button>
          </div>
        </div>

        <!-- Clean links -->
        <div class="privacy-group">
          <div class="privacy-head">
            <div class="privacy-head-left">
              <span class="item-glyph" aria-hidden="true">
                <svg viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.4"><path d="M6.6 9.4a3 3 0 0 0 4.2 0l1.9-1.9a3 3 0 0 0-4.2-4.2L7.4 4.4"/><path d="M9.4 6.6a3 3 0 0 0-4.2 0L3.3 8.5a3 3 0 0 0 4.2 4.2l1.1-1.1"/></svg>
              </span>
              <div>
                <div class="privacy-title">Link tracking cleanup</div>
                <div class="privacy-sub">Strips UTM tags, click IDs (<code>fbclid</code>, <code>gclid</code>), redirect wrappers, and Amazon query tails.</div>
              </div>
            </div>
            <button type="button" class="pill-switch" role="switch" id="swStripTracking" aria-checked="true" aria-label="Enable link tracking cleanup" onclick="toggleStripTracking()"></button>
          </div>
          <div class="choice-row" id="trackingModeRow">
            <button type="button" class="choice-btn" id="btnTrackAuto" onclick="chooseTrackingMode('auto')">
              <strong>Automatic on copy</strong>
              <span>Strips trackers automatically whenever you copy a link or address bar URL.</span>
            </button>
            <button type="button" class="choice-btn" id="btnTrackManual" onclick="chooseTrackingMode('manual')">
              <strong>Manual one-click</strong>
              <span>Leaves regular copy untouched; clean via omnibox button or right-click menu.</span>
            </button>
          </div>
        </div>

        <!-- WebRTC -->
        <div class="privacy-group">
          <div class="privacy-head">
            <div class="privacy-head-left">
              <span class="item-glyph" aria-hidden="true">
                <svg viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.4"><rect x="3" y="7" width="10" height="6.8" rx="1.6"/><path d="M5.2 7V5a2.8 2.8 0 0 1 5.6 0v2"/></svg>
              </span>
              <div>
                <div class="privacy-title">WebRTC IP leak protection</div>
                <div class="privacy-sub">Prevents voice/video calls from exposing your real IP over VPNs.</div>
              </div>
            </div>
          </div>
          <div class="choice-row">
            <button type="button" class="choice-btn" id="btnWebRtcPrivate" onclick="chooseWebRtc('disable_non_proxied_udp')">
              <strong>Private (recommended)</strong>
              <span>Blocks non-proxied UDP IP leaks over VPN (may affect some browser calls).</span>
            </button>
            <button type="button" class="choice-btn" id="btnWebRtcCompat" onclick="chooseWebRtc('default')">
              <strong>Compatible calls</strong>
              <span>Best compatibility for Discord, Meet, and peer-to-peer web calls.</span>
            </button>
          </div>
        </div>
      </div>

      <div class="footer">
        <button type="button" class="btn btn-ghost" onclick="goStep(2)">&larr; Back</button>
        <div class="footer-right">
          <button type="button" class="btn btn-primary" onclick="goStep(4)">Next &rarr;</button>
        </div>
      </div>
    </div>

    <!-- Step 4: Password managers -->
    <div class="panel" id="step4">
      <h2>Dedicated password managers</h2>
      <p class="subtitle">Flurry removes Chrome's built-in autofill and password manager bloat. Pair a dedicated vault below or skip this step.</p>
      <div class="pm-grid">
        <a class="pm-card" href="https://bitwarden.com/download/" target="_blank" rel="noopener">
          <span class="item-glyph" aria-hidden="true">
            <svg viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.4"><path d="M8 1.8 13 3.6v4.1c0 3.3-2.1 5.6-5 6.5-2.9-.9-5-3.2-5-6.5V3.6L8 1.8Z"/></svg>
          </span>
          <div>
            <div class="pm-title">Bitwarden</div>
            <div class="pm-desc">Open-source, audited cloud or self-hosted vault.</div>
          </div>
        </a>
        <a class="pm-card" href="https://proton.me/pass/download" target="_blank" rel="noopener">
          <span class="item-glyph" aria-hidden="true">
            <svg viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.4"><rect x="3" y="7" width="10" height="7" rx="1.5"/><path d="M5.2 7V5a2.8 2.8 0 0 1 5.6 0v2"/></svg>
          </span>
          <div>
            <div class="pm-title">Proton Pass</div>
            <div class="pm-desc">End-to-end encrypted credentials and aliases.</div>
          </div>
        </a>
        <a class="pm-card" href="https://1password.com/downloads" target="_blank" rel="noopener">
          <span class="item-glyph" aria-hidden="true">
            <svg viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.4"><rect x="3.5" y="2.5" width="9" height="11" rx="2"/><circle cx="8" cy="8" r="1.8"/></svg>
          </span>
          <div>
            <div class="pm-title">1Password</div>
            <div class="pm-desc">Cross-platform vault for personal and shared keys.</div>
          </div>
        </a>
        <a class="pm-card" href="https://keepassxc.org/download/" target="_blank" rel="noopener">
          <span class="item-glyph" aria-hidden="true">
            <svg viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.4"><circle cx="5.5" cy="8" r="2.6"/><path d="M8.1 8h5.4M11.3 8v2.2M13.5 8v1.6"/></svg>
          </span>
          <div>
            <div class="pm-title">KeePassXC</div>
            <div class="pm-desc">Local offline encrypted database file.</div>
          </div>
        </a>
        <a class="pm-card" href="https://support.apple.com/icloud" target="_blank" rel="noopener">
          <span class="item-glyph" aria-hidden="true">
            <svg viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.4"><path d="M4.5 12h7.2a2.6 2.6 0 0 0 .4-5.17 3.7 3.7 0 0 0-7.1-.7A2.9 2.9 0 0 0 4.5 12Z"/></svg>
          </span>
          <div>
            <div class="pm-title">iCloud Passwords</div>
            <div class="pm-desc">Sync passwords across Apple devices.</div>
          </div>
        </a>
        <a class="pm-card" href="https://www.dashlane.com/download" target="_blank" rel="noopener">
          <span class="item-glyph" aria-hidden="true">
            <svg viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.4"><rect x="2.5" y="4" width="11" height="8" rx="2"/><path d="M5.5 8h5"/></svg>
          </span>
          <div>
            <div class="pm-title">Dashlane</div>
            <div class="pm-desc">Credential autofill and breach alerts.</div>
          </div>
        </a>
      </div>
      <div class="footer">
        <button type="button" class="btn btn-ghost" onclick="goStep(3)">&larr; Back</button>
        <div class="footer-right">
          <button type="button" class="btn" onclick="goStep(5)">Skip</button>
          <button type="button" class="btn btn-primary" onclick="goStep(5)">Next &rarr;</button>
        </div>
      </div>
    </div>

    <!-- Step 5: Import from other browsers -->
    <div class="panel" id="step5">
      <h2>Import your data</h2>
      <p class="subtitle">Bring existing bookmarks, history, or search engines into Flurry, or jump straight into browsing.</p>
      <div class="import-box">
        <div class="consent-note" id="importConsentBanner">
          <span id="importConsentBannerText">Local profile detection has not run yet. Allow a local scan to find browsers installed on this PC.</span>
          <button type="button" class="btn btn-primary" id="btnScanProfiles" onclick="openImportConsent()">Scan PC</button>
        </div>
        <div id="importControlsWrap" style="display: none;">
          <span class="field-label">Detected browser profile</span>
          <div class="custom-select" id="browserDropdown">
            <button type="button" class="custom-select-trigger" id="browserSelectTrigger" aria-haspopup="listbox" aria-expanded="false">
              <span id="browserSelectLabel">No external browser profiles detected</span>
              <svg viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.5"><path d="m4 6 4 4 4-4"/></svg>
            </button>
            <div class="custom-select-menu" id="browserSelectMenu" role="listbox"></div>
          </div>
          <div class="checks">
            <button type="button" class="chk-btn" role="checkbox" id="impFavorites" aria-checked="false" onclick="toggleImportCheck('impFavorites')">
              <span class="chk-box" aria-hidden="true"><svg viewBox="0 0 12 12" fill="none" stroke="currentColor" stroke-width="1.8"><path d="m2.3 6.2 2.4 2.4 5-5"/></svg></span>
              <span>Bookmarks</span>
            </button>
            <button type="button" class="chk-btn" role="checkbox" id="impHistory" aria-checked="false" onclick="toggleImportCheck('impHistory')">
              <span class="chk-box" aria-hidden="true"><svg viewBox="0 0 12 12" fill="none" stroke="currentColor" stroke-width="1.8"><path d="m2.3 6.2 2.4 2.4 5-5"/></svg></span>
              <span>History</span>
            </button>
            <button type="button" class="chk-btn" role="checkbox" id="impPasswords" aria-checked="false" onclick="toggleImportCheck('impPasswords')">
              <span class="chk-box" aria-hidden="true"><svg viewBox="0 0 12 12" fill="none" stroke="currentColor" stroke-width="1.8"><path d="m2.3 6.2 2.4 2.4 5-5"/></svg></span>
              <span>Saved passwords</span>
            </button>
            <button type="button" class="chk-btn" role="checkbox" id="impSearch" aria-checked="false" onclick="toggleImportCheck('impSearch')">
              <span class="chk-box" aria-hidden="true"><svg viewBox="0 0 12 12" fill="none" stroke="currentColor" stroke-width="1.8"><path d="m2.3 6.2 2.4 2.4 5-5"/></svg></span>
              <span>Search engines</span>
            </button>
          </div>
          <div class="import-actions">
            <button type="button" class="btn btn-primary" id="btnRunImport" onclick="runImport()">Import selected</button>
            <button type="button" class="btn" onclick="rescanImportSources()">Rescan PC</button>
            <button type="button" class="btn" onclick="openImportSettings()">Open full import dialog</button>
          </div>
        </div>
        <div class="status-line" id="importStatus"></div>
      </div>
      <div class="footer">
        <button type="button" class="btn btn-ghost" onclick="goStep(4)">&larr; Back</button>
        <div class="footer-right">
          <button type="button" class="btn btn-accent" onclick="finishSetup()">Start browsing</button>
        </div>
      </div>
    </div>
  </div>

  <!-- Local Profile Scan Consent Dialog -->
  <div class="modal-backdrop" id="importConsentModal" role="dialog" aria-modal="true" aria-labelledby="consentTitle">
    <div class="modal-card">
      <h3 id="consentTitle">Scan this PC for browser profiles?</h3>
      <p>Do you consent to Flurry searching your computer for installed browser profiles so you can import your bookmarks, history, or search engines?</p>
      <p class="modal-privacy">This scan runs 100% locally on your device. Nothing is sent to external servers, and detected profile data is never stored or logged anywhere unless you explicitly choose to import it.</p>
      <div class="modal-actions">
        <button type="button" class="btn" onclick="declineImportConsent()">Not now</button>
        <button type="button" class="btn btn-accent" onclick="grantImportConsent()">Allow local scan</button>
      </div>
    </div>
  </div>

<script>
// Clean generic monochrome glyphs (avoiding third-party trademarked logos).
const GLYPH_SEARCH = '<svg viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.4"><circle cx="7.2" cy="7.2" r="4.2"/><path d="m10.4 10.4 2.8 2.8"/></svg>';
const GLYPH_SHIELD = '<svg viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.4"><path d="M8 2 12.8 3.7v3.9c0 3.1-2 5.3-4.8 6.2C5.2 12.9 3.2 10.7 3.2 7.6V3.7L8 2Z"/></svg>';
const GLYPH_COMPASS = '<svg viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.4"><circle cx="8" cy="8" r="5.5"/><polygon points="10.2,5.8 8.9,8.9 5.8,10.2 7.1,7.1" stroke-linejoin="round"/></svg>';
const GLYPH_GLOBE = '<svg viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.4"><circle cx="8" cy="8" r="5.5"/><path d="M2.8 8h10.4M8 2.5a8.5 8.5 0 0 1 0 11M8 2.5a8.5 8.5 0 0 0 0 11"/></svg>';
const GLYPH_LEAF = '<svg viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.4"><path d="M12.5 3.5C7 3.5 4 6.5 4 11.5c5 0 8.5-3 8.5-8Z"/><path d="M4 12.5c1.8-2 4-3.8 6.5-5.3"/></svg>';
const GLYPH_PULSE = '<svg viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.4"><rect x="2.5" y="3" width="11" height="10" rx="2.5"/><path d="M5 8.5h1.8l1.2-2.6 1.5 4.2 1.1-1.6H11.5"/></svg>';

const ENGINES = [
  { id: 92,  name: 'DuckDuckGo',     tag: 'Privacy-focused',  tracks: false, desc: 'No search history tracking or personal profiling.', svg: GLYPH_SHIELD },
  { id: 115, name: 'Kagi',           tag: 'Privacy-focused',  tracks: false, desc: 'Ad-free private search without tracking (account required).', svg: GLYPH_SEARCH },
  { id: 113, name: 'Startpage',      tag: 'Privacy-focused',  tracks: false, desc: 'Search results proxied without tracking or query logs.', svg: GLYPH_COMPASS },
  { id: 109, name: 'Brave Search',   tag: 'Privacy-focused',  tracks: false, desc: 'Independent search index with zero user profiling.', svg: GLYPH_SHIELD },
  { id: 101, name: 'Ecosia',         tag: 'Partner results',  tracks: false, desc: 'Funds reforestation via search partner indices.', svg: GLYPH_LEAF },
  { id: 94,  name: 'Qwant',          tag: 'Privacy-focused',  tracks: false, desc: 'European privacy-first search engine with no tracking.', svg: GLYPH_GLOBE },
  { id: 103, name: 'Mojeek',         tag: 'Privacy-focused',  tracks: false, desc: 'Independent web crawler with a strict no-tracking policy.', svg: GLYPH_COMPASS },
  { id: 3,   name: 'Microsoft Bing', tag: 'Data collection',  tracks: true,  desc: 'Logs search history, telemetry, and builds ad profiles.', svg: GLYPH_PULSE },
  { id: 1,   name: 'Google',         tag: 'Tracks & profiles', tracks: true, desc: 'Extensive search tracking, profiling, and ad targeting.', svg: GLYPH_GLOBE },
];

let selectedEngineId = 92;
let selectedLayoutMode = 'classic';
let adBlockerEnabled = true;
let stripTrackingEnabled = true;
let stripTrackingMode = 'auto';
let webRtcPolicy = 'disable_non_proxied_udp';
let importSources = [];
let selectedImportIndex = -1;
let currentStep = 1;
let importConsentState = 'pending'; // pending | declined | granted

function startConfigure() {
  document.getElementById('welcomeScreen').classList.add('hidden');
  document.getElementById('configShell').classList.add('visible');
  goStep(1);
}

function backToWelcome() {
  document.getElementById('configShell').classList.remove('visible');
  document.getElementById('welcomeScreen').classList.remove('hidden');
}

function useDefaults() {
  chrome.send('setSearchEngine', [92]);
  chrome.send('setLayoutMode', ['classic']);
  chrome.send('setAdBlockerEnabled', [true]);
  chrome.send('setTrackingProtection', [true, 'auto']);
  chrome.send('setWebRtcPolicy', ['disable_non_proxied_udp']);
  finishSetup();
}

function renderEngines() {
  const list = document.getElementById('engineList');
  list.innerHTML = '';
  for (const e of ENGINES) {
    const row = document.createElement('button');
    row.type = 'button';
    row.className = 'engine-row' + (e.id === selectedEngineId ? ' selected' : '');
    row.innerHTML =
      '<span class="item-glyph" aria-hidden="true">' + e.svg + '</span>' +
      '<div class="engine-body">' +
        '<div class="engine-top">' +
          '<span class="engine-name">' + e.name + '</span>' +
          '<span class="engine-meta' + (e.tracks ? ' meta-tracks' : '') + '">' + e.tag + '</span>' +
        '</div>' +
        '<div class="engine-desc">' + e.desc + '</div>' +
      '</div>';
    row.onclick = () => selectEngine(e.id);
    list.appendChild(row);
  }
}

function selectEngine(id) {
  selectedEngineId = id;
  renderEngines();
  chrome.send('setSearchEngine', [id]);
}

function renderLayoutMode() {
  document.getElementById('layoutCompact').classList.toggle('selected', selectedLayoutMode === 'compact');
  document.getElementById('layoutDynamic').classList.toggle('selected', selectedLayoutMode === 'dynamic');
  document.getElementById('layoutClassic').classList.toggle('selected', selectedLayoutMode === 'classic' || !selectedLayoutMode);
  document.getElementById('layoutVertical').classList.toggle('selected', selectedLayoutMode === 'vertical');
}

function chooseLayout(mode) {
  selectedLayoutMode = mode;
  renderLayoutMode();
  chrome.send('setLayoutMode', [mode]);
}

function renderPrivacy() {
  document.getElementById('swAdBlock').setAttribute('aria-checked', adBlockerEnabled ? 'true' : 'false');
  document.getElementById('swStripTracking').setAttribute('aria-checked', stripTrackingEnabled ? 'true' : 'false');

  const row = document.getElementById('trackingModeRow');
  row.style.opacity = stripTrackingEnabled ? '1' : '0.45';
  row.style.pointerEvents = stripTrackingEnabled ? 'auto' : 'none';
  document.getElementById('btnTrackAuto').classList.toggle('selected', stripTrackingMode !== 'manual');
  document.getElementById('btnTrackManual').classList.toggle('selected', stripTrackingMode === 'manual');

  document.getElementById('btnWebRtcPrivate').classList.toggle('selected', webRtcPolicy !== 'default');
  document.getElementById('btnWebRtcCompat').classList.toggle('selected', webRtcPolicy === 'default');
}

function toggleAdBlocker() {
  adBlockerEnabled = !adBlockerEnabled;
  renderPrivacy();
  chrome.send('setAdBlockerEnabled', [adBlockerEnabled]);
}

function toggleStripTracking() {
  stripTrackingEnabled = !stripTrackingEnabled;
  renderPrivacy();
  chrome.send('setTrackingProtection', [stripTrackingEnabled, stripTrackingMode]);
}

function chooseTrackingMode(mode) {
  stripTrackingMode = mode === 'manual' ? 'manual' : 'auto';
  renderPrivacy();
  chrome.send('setTrackingProtection', [stripTrackingEnabled, stripTrackingMode]);
}

function chooseWebRtc(policy) {
  webRtcPolicy = policy === 'default' ? 'default' : 'disable_non_proxied_udp';
  renderPrivacy();
  chrome.send('setWebRtcPolicy', [webRtcPolicy]);
}

function goStep(step) {
  currentStep = step;
  closeImportDropdown();
  for (let i = 1; i <= 5; i++) {
    document.getElementById('step' + i).classList.toggle('active', i === step);
  }
  document.querySelectorAll('.step-pill').forEach(pill => {
    const s = Number(pill.dataset.step);
    pill.classList.toggle('active', s === step);
    pill.classList.toggle('done', s < step);
  });
  document.getElementById('progressFill').style.width = (step * 20) + '%';
  if (step === 5 && importConsentState === 'pending') {
    openImportConsent();
  }
}

function openImportConsent() {
  document.getElementById('importConsentModal').classList.add('open');
}

function closeImportConsent() {
  document.getElementById('importConsentModal').classList.remove('open');
}

function declineImportConsent() {
  importConsentState = 'declined';
  closeImportConsent();
  document.getElementById('importConsentBanner').style.display = 'flex';
  document.getElementById('importConsentBannerText').textContent =
      'Local profile scan skipped. You can scan whenever you want or start browsing right away.';
  document.getElementById('importControlsWrap').style.display = 'none';
}

function grantImportConsent() {
  importConsentState = 'granted';
  closeImportConsent();
  document.getElementById('importConsentBanner').style.display = 'none';
  document.getElementById('importControlsWrap').style.display = 'block';
  rescanImportSources();
}

function rescanImportSources() {
  document.getElementById('importStatus').textContent = 'Scanning locally for browser profiles...';
  chrome.send('detectImportSources');
}

document.querySelectorAll('.step-pill').forEach(pill => {
  pill.onclick = () => goStep(Number(pill.dataset.step));
});

function toggleImportCheck(id) {
  const btn = document.getElementById(id);
  const next = btn.getAttribute('aria-checked') !== 'true';
  btn.setAttribute('aria-checked', next ? 'true' : 'false');
}

function closeImportDropdown() {
  const dd = document.getElementById('browserDropdown');
  const trig = document.getElementById('browserSelectTrigger');
  if (dd) dd.classList.remove('open');
  if (trig) trig.setAttribute('aria-expanded', 'false');
}

document.getElementById('browserSelectTrigger').onclick = (e) => {
  e.stopPropagation();
  const dd = document.getElementById('browserDropdown');
  const next = !dd.classList.contains('open');
  dd.classList.toggle('open', next);
  document.getElementById('browserSelectTrigger').setAttribute('aria-expanded', next ? 'true' : 'false');
};

document.addEventListener('click', (e) => {
  const dd = document.getElementById('browserDropdown');
  if (dd && !dd.contains(e.target)) {
    closeImportDropdown();
  }
});

document.addEventListener('keydown', (e) => {
  if (e.key === 'Escape') {
    closeImportDropdown();
    return;
  }
  const shell = document.getElementById('configShell');
  if (!shell.classList.contains('visible')) return;
  if (e.target && (e.target.tagName === 'INPUT' || e.target.tagName === 'TEXTAREA')) return;
  if (e.key === 'ArrowRight' && currentStep < 5) goStep(currentStep + 1);
  if (e.key === 'ArrowLeft' && currentStep > 1) goStep(currentStep - 1);
});

function getImportSourceLabel(src) {
  return src.profileName ? (src.name + ' (' + src.profileName + ')') : src.name;
}

function renderImportSources() {
  const menu = document.getElementById('browserSelectMenu');
  const label = document.getElementById('browserSelectLabel');
  const runBtn = document.getElementById('btnRunImport');
  menu.innerHTML = '';

  if (!importSources.length) {
    selectedImportIndex = -1;
    label.textContent = 'No external browser profiles detected';
    runBtn.disabled = true;
    const emptyOpt = document.createElement('button');
    emptyOpt.type = 'button';
    emptyOpt.className = 'custom-select-option selected';
    emptyOpt.setAttribute('role', 'option');
    emptyOpt.setAttribute('aria-selected', 'true');
    emptyOpt.innerHTML = '<span>No external browser profiles detected</span>' +
      '<svg viewBox="0 0 12 12" fill="none" stroke="currentColor" stroke-width="1.8"><path d="m2.3 6.2 2.4 2.4 5-5"/></svg>';
    emptyOpt.onclick = () => closeImportDropdown();
    menu.appendChild(emptyOpt);
    return;
  }

  if (!importSources.some(s => s.index === selectedImportIndex)) {
    selectedImportIndex = importSources[0].index;
  }
  runBtn.disabled = false;

  for (const src of importSources) {
    const isSel = src.index === selectedImportIndex;
    const text = getImportSourceLabel(src);
    if (isSel) label.textContent = text;
    const opt = document.createElement('button');
    opt.type = 'button';
    opt.className = 'custom-select-option' + (isSel ? ' selected' : '');
    opt.setAttribute('role', 'option');
    opt.setAttribute('aria-selected', isSel ? 'true' : 'false');
    const span = document.createElement('span');
    span.textContent = text;
    opt.appendChild(span);
    const checkSvg = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
    checkSvg.setAttribute('viewBox', '0 0 12 12');
    checkSvg.setAttribute('fill', 'none');
    checkSvg.setAttribute('stroke', 'currentColor');
    checkSvg.setAttribute('stroke-width', '1.8');
    checkSvg.innerHTML = '<path d="m2.3 6.2 2.4 2.4 5-5"/>';
    opt.appendChild(checkSvg);
    opt.onclick = () => {
      selectedImportIndex = src.index;
      renderImportSources();
      closeImportDropdown();
    };
    menu.appendChild(opt);
  }
}

function runImport() {
  if (selectedImportIndex < 0) return;
  document.getElementById('importStatus').textContent = 'Importing data...';
  chrome.send('importBrowserData', [
    selectedImportIndex,
    document.getElementById('impFavorites').getAttribute('aria-checked') === 'true',
    document.getElementById('impHistory').getAttribute('aria-checked') === 'true',
    document.getElementById('impPasswords').getAttribute('aria-checked') === 'true',
    document.getElementById('impSearch').getAttribute('aria-checked') === 'true',
  ]);
}

function openImportSettings() {
  window.open('chrome://settings/importData', '_blank');
}

function finishSetup() {
  chrome.send('completeSetup');
  window.location.href = 'chrome://newtab/';
}

window.flurrySetup = {
  onInit(state) {
    if (state && typeof state.searchEngineId === 'number' && state.searchEngineId > 0) {
      selectedEngineId = state.searchEngineId;
    }
    if (state && typeof state.layoutMode === 'string') {
      selectedLayoutMode = state.layoutMode;
    }
    if (state && typeof state.adBlockerEnabled === 'boolean') {
      adBlockerEnabled = state.adBlockerEnabled;
    }
    if (state && typeof state.stripTrackingEnabled === 'boolean') {
      stripTrackingEnabled = state.stripTrackingEnabled;
    }
    if (state && typeof state.stripTrackingMode === 'string') {
      stripTrackingMode = state.stripTrackingMode;
    }
    if (state && typeof state.webRtcPolicy === 'string') {
      webRtcPolicy = state.webRtcPolicy;
    }
    renderEngines();
    renderLayoutMode();
    renderPrivacy();
  },
  onImportSources(sources) {
    importSources = Array.isArray(sources) ? sources : [];
    renderImportSources();
    document.getElementById('importStatus').textContent = importSources.length
        ? ('Found ' + importSources.length + ' local browser profile' + (importSources.length === 1 ? '.' : 's.'))
        : 'No external browser profiles were found on this PC.';
  },
  onImportStatus(status) {
    const el = document.getElementById('importStatus');
    if (status === 'succeeded') {
      el.textContent = 'Import completed.';
    } else if (status === 'failed') {
      el.textContent = 'Import finished with no items or an error. Try full import dialog.';
    } else {
      el.textContent = 'Importing data...';
    }
  }
};

renderEngines();
renderLayoutMode();
renderPrivacy();
renderImportSources();
chrome.send('initialize');
</script>
</body>
</html>
)HTML";
}

class FlurrySetupHandler : public content::WebUIMessageHandler,
                           public importer::ImporterProgressObserver {
 public:
  FlurrySetupHandler() = default;
  FlurrySetupHandler(const FlurrySetupHandler&) = delete;
  FlurrySetupHandler& operator=(const FlurrySetupHandler&) = delete;

  ~FlurrySetupHandler() override {
    if (importer_host_) {
      importer_host_->set_observer(nullptr);
    }
  }

  void RegisterMessages() override {
    web_ui()->RegisterMessageCallback(
        "initialize", base::BindRepeating(&FlurrySetupHandler::HandleInitialize,
                                          base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "setSearchEngine",
        base::BindRepeating(&FlurrySetupHandler::HandleSetSearchEngine,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "setLayoutMode",
        base::BindRepeating(&FlurrySetupHandler::HandleSetLayoutMode,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "setAdBlockerEnabled",
        base::BindRepeating(&FlurrySetupHandler::HandleSetAdBlockerEnabled,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "setTrackingProtection",
        base::BindRepeating(&FlurrySetupHandler::HandleSetTrackingProtection,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "setWebRtcPolicy",
        base::BindRepeating(&FlurrySetupHandler::HandleSetWebRtcPolicy,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "detectImportSources",
        base::BindRepeating(&FlurrySetupHandler::HandleDetectImportSources,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "importBrowserData",
        base::BindRepeating(&FlurrySetupHandler::HandleImportBrowserData,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "completeSetup",
        base::BindRepeating(&FlurrySetupHandler::HandleCompleteSetup,
                            base::Unretained(this)));
  }

  void OnJavascriptDisallowed() override {
    importer_list_.reset();
    if (importer_host_) {
      importer_host_->set_observer(nullptr);
      importer_host_ = nullptr;
    }
    weak_factory_.InvalidateWeakPtrs();
  }

 private:
  void HandleInitialize(const base::ListValue& /*args*/) {
    AllowJavascript();
    Profile* profile = Profile::FromWebUI(web_ui());

    base::DictValue state;
    int prepopulate_id = 92;
    if (auto* turl_service =
            TemplateURLServiceFactory::GetForProfile(profile)) {
      if (const TemplateURL* dse = turl_service->GetDefaultSearchProvider()) {
        if (dse->prepopulate_id() > 0) {
          prepopulate_id = dse->prepopulate_id();
        }
      }
    }
    state.Set("searchEngineId", prepopulate_id);

    bool adblock_enabled = false;
    if (auto* registry = extensions::ExtensionRegistry::Get(profile)) {
      adblock_enabled =
          registry->enabled_extensions().GetByID(kUBlockOriginId) != nullptr;
    }
    PrefService* prefs = profile->GetPrefs();
    std::string layout_mode = prefs->GetString(prefs::kFlurryLayoutMode);
    if (prefs->GetBoolean(prefs::kVerticalTabsEnabled)) {
      layout_mode = "vertical";
    }
    state.Set("layoutMode", layout_mode);
    state.Set("adBlockerEnabled", adblock_enabled);
    state.Set("stripTrackingEnabled",
              prefs->GetBoolean(prefs::kFlurryStripTrackingEnabled));
    state.Set("stripTrackingMode",
              prefs->GetString(prefs::kFlurryStripTrackingMode));
    state.Set("webRtcPolicy",
              prefs->GetString(prefs::kWebRTCIPHandlingPolicy));
    CallJavascriptFunction("flurrySetup.onInit", state);
  }

  void HandleDetectImportSources(const base::ListValue& /*args*/) {
    AllowJavascript();
    importer_list_ = std::make_unique<ImporterList>();
    importer_list_loaded_ = false;
    importer_list_->DetectSourceProfiles(
        g_browser_process->GetApplicationLocale(),
        /*include_interactive_profiles=*/false,
        base::BindOnce(&FlurrySetupHandler::OnSourceProfilesDetected,
                       weak_factory_.GetWeakPtr()));
  }

  void OnSourceProfilesDetected() {
    importer_list_loaded_ = true;
    base::ListValue sources;
    if (importer_list_) {
      for (size_t i = 0; i < importer_list_->count(); ++i) {
        const user_data_importer::SourceProfile& src =
            importer_list_->GetSourceProfileAt(i);
        base::DictValue item;
        item.Set("index", static_cast<int>(i));
        item.Set("name", src.importer_name);
        item.Set("profileName", src.profile);
        sources.Append(std::move(item));
      }
    }
    CallJavascriptFunction("flurrySetup.onImportSources", sources);
  }

  void HandleSetSearchEngine(const base::ListValue& args) {
    if (args.empty() || !args[0].is_int()) {
      return;
    }
    int prepopulate_id = args[0].GetInt();
    if (prepopulate_id <= 0) {
      return;
    }
    Profile* profile = Profile::FromWebUI(web_ui());
    if (auto* turl_service =
            TemplateURLServiceFactory::GetForProfile(profile)) {
      if (!turl_service->loaded()) {
        turl_service->Load();
      }
      turl_service->SetUserSelectedDefaultSearchProviderByPrepopulateId(
          prepopulate_id);
    }
  }

  void HandleSetLayoutMode(const base::ListValue& args) {
    if (args.empty() || !args[0].is_string()) {
      return;
    }
    const std::string& mode = args[0].GetString();
    std::string sanitized = "classic";
    if (mode == "compact" || mode == "dynamic" || mode == "classic" ||
        mode == "vertical") {
      sanitized = mode;
    }
    PrefService* prefs = Profile::FromWebUI(web_ui())->GetPrefs();
    prefs->SetString(prefs::kFlurryLayoutMode, sanitized);
    prefs->SetBoolean(prefs::kVerticalTabsEnabled, sanitized == "vertical");
  }

  void HandleSetAdBlockerEnabled(const base::ListValue& args) {
    if (args.empty() || !args[0].is_bool()) {
      return;
    }
    bool enabled = args[0].GetBool();
    Profile* profile = Profile::FromWebUI(web_ui());
    auto* registrar = extensions::ExtensionRegistrar::Get(profile);
    if (!registrar) {
      return;
    }
    if (enabled) {
      registrar->EnableExtension(kUBlockOriginId);
    } else {
      registrar->DisableExtension(
          kUBlockOriginId, {extensions::disable_reason::DISABLE_USER_ACTION});
    }
  }

  void HandleSetTrackingProtection(const base::ListValue& args) {
    if (args.size() < 2 || !args[0].is_bool() || !args[1].is_string()) {
      return;
    }
    Profile* profile = Profile::FromWebUI(web_ui());
    PrefService* prefs = profile->GetPrefs();
    prefs->SetBoolean(prefs::kFlurryStripTrackingEnabled, args[0].GetBool());
    const std::string& mode = args[1].GetString();
    prefs->SetString(prefs::kFlurryStripTrackingMode,
                     mode == "manual" ? "manual" : "auto");
  }

  void HandleSetWebRtcPolicy(const base::ListValue& args) {
    if (args.empty() || !args[0].is_string()) {
      return;
    }
    const std::string& policy = args[0].GetString();
    const std::string sanitized =
        policy == "default" ? "default" : "disable_non_proxied_udp";
    Profile::FromWebUI(web_ui())->GetPrefs()->SetString(
        prefs::kWebRTCIPHandlingPolicy, sanitized);
  }

  void HandleImportBrowserData(const base::ListValue& args) {
    if (args.size() < 5 || !importer_list_loaded_ || !importer_list_) {
      CallJavascriptFunction("flurrySetup.onImportStatus",
                             base::Value("failed"));
      return;
    }
    int index = args[0].GetInt();
    if (index < 0 || index >= static_cast<int>(importer_list_->count())) {
      CallJavascriptFunction("flurrySetup.onImportStatus",
                             base::Value("failed"));
      return;
    }

    uint16_t items = user_data_importer::NONE;
    if (args[1].GetIfBool().value_or(false)) {
      items |= user_data_importer::FAVORITES;
    }
    if (args[2].GetIfBool().value_or(false)) {
      items |= user_data_importer::HISTORY;
    }
    if (args[3].GetIfBool().value_or(false)) {
      items |= user_data_importer::PASSWORDS;
    }
    if (args[4].GetIfBool().value_or(false)) {
      items |= user_data_importer::SEARCH_ENGINES;
    }

    const user_data_importer::SourceProfile& source =
        importer_list_->GetSourceProfileAt(index);
    items &= source.services_supported;
    if (items == user_data_importer::NONE) {
      CallJavascriptFunction("flurrySetup.onImportStatus",
                             base::Value("failed"));
      return;
    }

    if (importer_host_) {
      importer_host_->set_observer(nullptr);
    }
    import_succeeded_ = false;
    CallJavascriptFunction("flurrySetup.onImportStatus",
                           base::Value("inProgress"));

    Profile* profile = Profile::FromWebUI(web_ui());
    importer_host_ = new ExternalProcessImporterHost();
    importer_host_->set_observer(this);
    importer_host_->StartImportSettings(source, profile, items,
                                        new ProfileWriter(profile));
  }

  void HandleCompleteSetup(const base::ListValue& /*args*/) {
    Profile* profile = Profile::FromWebUI(web_ui());
    profile->GetPrefs()->SetBoolean(prefs::kFlurrySetupCompleted, true);
  }

  // importer::ImporterProgressObserver:
  void ImportStarted() override {}
  void ImportItemStarted(user_data_importer::ImportItem /*item*/) override {}
  void ImportItemEnded(user_data_importer::ImportItem /*item*/) override {
    import_succeeded_ = true;
  }
  void ImportEnded() override {
    if (importer_host_) {
      importer_host_->set_observer(nullptr);
      importer_host_ = nullptr;
    }
    CallJavascriptFunction(
        "flurrySetup.onImportStatus",
        base::Value(import_succeeded_ ? "succeeded" : "failed"));
  }

  std::unique_ptr<ImporterList> importer_list_;
  bool importer_list_loaded_{false};
  raw_ptr<ExternalProcessImporterHost> importer_host_{nullptr};
  bool import_succeeded_{false};
  base::WeakPtrFactory<FlurrySetupHandler> weak_factory_{this};
};

}  // namespace

FlurrySetupUI::FlurrySetupUI(content::WebUI* web_ui)
    : content::WebUIController(web_ui) {
  Profile* profile = Profile::FromWebUI(web_ui);
  content::URLDataSource::Add(profile, std::make_unique<ThemeSource>(profile));

  content::WebUIDataSource* source =
      content::WebUIDataSource::CreateAndAdd(profile, "flurry-setup");
  source->SetRequestFilter(
      base::BindRepeating([](const std::string& path) {
        return path.empty() || path == "index.html" || path == "logo.png" ||
               path == "logo64.png";
      }),
      base::BindRepeating([](const std::string& path,
                             content::WebUIDataSource::GotDataCallback cb) {
        if (path == "logo.png") {
          std::move(cb).Run(
              ui::ResourceBundle::GetSharedInstance().LoadDataResourceBytes(
                  IDR_PRODUCT_LOGO_256));
          return;
        }
        if (path == "logo64.png") {
          std::move(cb).Run(
              ui::ResourceBundle::GetSharedInstance().LoadDataResourceBytes(
                  IDR_PRODUCT_LOGO_64));
          return;
        }
        std::move(cb).Run(
            base::MakeRefCounted<base::RefCountedString>(GetSetupHtml()));
      }));
  source->DisableTrustedTypesCSP();
  source->OverrideContentSecurityPolicy(
      network::mojom::CSPDirectiveName::ImgSrc,
      "img-src 'self' chrome://theme data:;");
  source->OverrideContentSecurityPolicy(
      network::mojom::CSPDirectiveName::ScriptSrc,
      "script-src 'unsafe-inline';");
  source->OverrideContentSecurityPolicy(
      network::mojom::CSPDirectiveName::StyleSrc,
      "style-src 'unsafe-inline';");

  web_ui->AddMessageHandler(std::make_unique<FlurrySetupHandler>());
}

FlurrySetupUI::~FlurrySetupUI() = default;
