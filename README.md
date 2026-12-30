<div align="center">

<img src="assets/flurry_256.png" alt="Flurry" width="84">

# Flurry

An independent, privacy-focused desktop browser built on **ungoogled-chromium** (`159.0.8154.58`).

[![Release](https://img.shields.io/github/v/release/imnikoooo/flurry?style=flat&color=c5b4f3&labelColor=18181b)](https://github.com/imnikoooo/flurry/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/imnikoooo/flurry/total?style=flat&color=8b7ec8&labelColor=18181b)](https://github.com/imnikoooo/flurry/releases)
[![Windows x64](https://img.shields.io/badge/platform-Windows%20x64-6e6a86?style=flat&labelColor=18181b)](https://github.com/imnikoooo/flurry/releases/latest)
[![License](https://img.shields.io/github/license/imnikoooo/flurry?style=flat&color=6e6a86&labelColor=18181b)](LICENSE)
[![Falcyon score](https://falcyon.com/badge/imnikoooo/flurry.svg)](https://falcyon.com/repo/imnikoooo/flurry)
[![Falcyon safety](https://falcyon.com/badge/imnikoooo/flurry.svg?style=verdict&label=safety)](https://falcyon.com/repo/imnikoooo/flurry)
[![VirusTotal](https://img.shields.io/badge/VirusTotal-Report-394EFF?style=flat&labelColor=18181b&logo=virustotal&logoColor=white)](https://www.virustotal.com/gui/file/F91BB6F79B0C82F59590F89700934B4025CC295B4E4A5F8C22F70748F7ACDC18)

[Download latest](https://github.com/imnikoooo/flurry/releases/latest) · [Verify SHA-256](SECURITY.md#verifying-downloads-sha-256-checksums) · [VirusTotal](https://www.virustotal.com/gui/file/F91BB6F79B0C82F59590F89700934B4025CC295B4E4A5F8C22F70748F7ACDC18) · [Falcyon Report](https://falcyon.com/repo/imnikoooo/flurry) · [Security Policy](SECURITY.md)

</div>

---

## Features (v1.2.1)

- **ungoogled-chromium Base** — Chromium `159.0.8154.58` with Google telemetry, background reporting, sync endpoints, and built-in autofill/password manager clutter removed.
- **Built-in uBlock Origin** — Pre-bundled content & tracker blocker ready out of the box (toggleable during onboarding or in Extensions).
- **Clean Link Copying** — Strips `utm_*`, `fbclid`, `gclid`, redirect wrappers, and Amazon tracking tails automatically on copy, via right-click (**Remove tracking & Copy**), or from the omnibox clean-link button.
- **Inline Burner Email & Provider Switcher** — Minimal inline icon on signup email fields supporting a live-polling built-in disposable inbox plus DuckDuckGo Email, Addy.io, SimpleLogin, and custom domains (toggleable in `flurry://settings/privacy`).
- **Ephemeral Site Permissions** — *"Allow until tab closed"* option in site permission prompts that revokes temporary grants automatically when the tab closes.
- **Edit Page Text (`Ctrl+Shift+E` / Right-click)** — Direct text editing and image replace/remove with navigation lock, reset, and customizable shortcut.
- **Workspace Layouts** — Switch between **Classic**, **Dynamic**, **Compact**, and **Vertical** tab layouts, centered omnibox, minimal URL mode, and frameless mode in `flurry://settings/appearance`.
- **Scan with VirusTotal** — Privacy-first local SHA-256 hash lookup right from Downloads (with a one-time 7-second legal disclaimer; never uploads files automatically).
- **Minimal Custom Pages** — `flurry://welcome` setup (with explicit consent before local profile scanning), `flurry://about`, clean dark New Tab Page, and custom offline dinosaur page.

---

## Features (v1.2.2)

- **Redesigned setup** with subtle animations, reduced-motion support, and a choice of Light, Dark, or Follow system. Use **Scan this PC** when you want to look for profiles to import.
- **Manual New Tab shortcuts** you add yourself. New Tab follows the browser’s color mode, and optional background frames no longer hold up the loading indicator.
- **Site Sound Controls** to jump to a playing tab, mute or unmute it, and adjust its volume from **0% to 100%**.
- **Fix this site** in the address bar, with quick access to a reload without cache, cookies and site data, site permissions, and uBlock Origin.
- **uBlock Origin enabled and pinned by default** for new profiles, with a **Bundled with Flurry** badge on the Extensions page.
- **One-click clean-link copying** from the address bar. The network error page also keeps Reload and Details clear of the game-speed switch.

[Release notes and downloads](https://github.com/imnikoooo/flurry/releases/tag/v1.2.2) · [v1.2.2 installer checksum](https://github.com/imnikoooo/flurry/releases/download/v1.2.2/SHA256SUMS.txt)

---

## Verification & Safety

Windows SmartScreen can warn on unsigned indie executables simply because there is no paid code-signing certificate. You can inspect everything in this repository and verify the downloaded binaries before running them:

- **Source & Repo Audit:** Checked by [Falcyon (`98/100 · clear`)](https://falcyon.com/repo/imnikoooo/flurry) and [ScanRepo](https://www.scanrepo.dev).
- **VirusTotal Scan (`mini_installer.exe`):** [View report](https://www.virustotal.com/gui/file/F91BB6F79B0C82F59590F89700934B4025CC295B4E4A5F8C22F70748F7ACDC18) (`1/66` — Trapmine ML heuristic on unsigned `.exe`; 65 vendors clean).
- **Open Diffs:** Every modification over upstream `ungoogled-chromium` is public in [`src/`](src/) and [`patches/flurry-chromium.patch`](patches/flurry-chromium.patch).
- **SHA-256 Checksums:** Published in [`SHA256SUMS.txt`](SHA256SUMS.txt) and [`SECURITY.md`](SECURITY.md).

<details>
<summary>Verify <code>mini_installer.exe</code> SHA-256 locally (PowerShell / cmd)</summary>

**PowerShell:**
```powershell
Get-FileHash .\mini_installer.exe -Algorithm SHA256
```

**Command Prompt (`cmd`):**
```bat
certutil -hashfile mini_installer.exe SHA256
```

Expected `v1.2.1` SHA-256 (`mini_installer.exe`):
```text
F91BB6F79B0C82F59590F89700934B4025CC295B4E4A5F8C22F70748F7ACDC18
```

</details>

---

## Repository Structure

- [`src/`](src/) — Flurry-authored C++, Mojo, and WebUI/extension source files (mirrored to Chromium's tree paths).
- [`patches/flurry-chromium.patch`](patches/flurry-chromium.patch) — Unified diff of Flurry modifications against the `ungoogled-chromium` `159.0.8154.58` Windows source tree.
- [`assets/`](assets/) — Flurry vector logo and product icons.
- [`flags.windows.gn`](flags.windows.gn) — GN build configuration flags used for Windows builds.
- [`SECURITY.md`](SECURITY.md) & [`SHA256SUMS.txt`](SHA256SUMS.txt) — Release SHA-256 verification hashes and private security contact.

<details>
<summary>Building from Source (Windows x64)</summary>

1. Prepare an `ungoogled-chromium-windows` (`159.0.8154.58`) checkout via [ungoogled-chromium-windows](https://github.com/ungoogled-software/ungoogled-chromium-windows).
2. Copy the contents of [`src/`](src/) into `build/src/`.
3. Apply [`patches/flurry-chromium.patch`](patches/flurry-chromium.patch) inside `build/src/`.
4. Optionally place unpacked uBlock Origin Chromium files in `custom_assets/ublock/` for bundling.
5. Build `chrome` and `mini_installer` with Ninja using `flags.windows.gn`:
   ```bat
   ninja -C out\Default chrome mini_installer
   ```

</details>

---

## A Few Notes Before You Use Flurry

I want to be completely upfront about what Flurry is, and what it isn't:

1. **Solo Indie Passion Project:** Flurry is maintained by one developer (me) in my spare time, not a company or security team.
2. **Update Schedule:** Security patches rely on upstream ungoogled-chromium releases and may lag behind official Chrome releases. Please do not rely on Flurry for high-risk security or sensitive threat models.
3. **Built with Modern Tools:** Like many solo indie projects, Flurry was built using a mix of upstream patches and AI-assisted development tools, then tested by hand. If you spot a rough edge or a bug, polite bug reports and pull requests are always welcome!

## Disclaimer & License

Flurry is free, open-source software provided "as is", without warranty of any kind, express or implied. By downloading or using Flurry, you understand that you are using it at your own discretion and risk, and the author is not liable for any damages, data loss, or security issues that may arise.

- Flurry's custom patches and UI changes are licensed under the **BSD-3-Clause License** (matching upstream ungoogled-chromium). See [`LICENSE`](LICENSE).
- Bundled **uBlock Origin** is licensed under **GPLv3**.
- Third-party integrations (such as the optional VirusTotal hash lookup shortcut) are subject to their own respective terms and privacy policies. Flurry is not affiliated with VirusTotal or Google in any way.
