[![Falcyon score](https://falcyon.com/badge/imnikoooo/flurry.svg)](https://falcyon.com/repo/imnikoooo/flurry)

[![Known Vulnerabilities](https://snyk.io/test/github/imnikooo/flurry/badge.svg)](https://snyk.io/test/github/imnikoooo/flurry)

# Flurry

An independent, calm, privacy-focused desktop browser built on ungoogled-chromium by Niko, with zero Google bloat and thoughtful everyday tools.

## Features (v1.2.1)

- **ungoogled-chromium Base** — Chromium `159.0.8154.58` with Google telemetry, background reporting, sync endpoints, and built-in autofill/password manager clutter removed.
- **Built-in uBlock Origin** — Pre-bundled content & tracker blocker ready out of the box (toggleable during onboarding or in Extensions).
- **Clean Link Copying** — Strips `utm_*`, `fbclid`, `gclid`, redirect wrappers, and Amazon tracking tails automatically on copy, via right-click (**Remove tracking & Copy**), or from the omnibox clean-link button.
- **Inline Burner Email & Provider Switcher** — Minimal inline icon on signup email fields supporting a live-polling built-in disposable inbox plus DuckDuckGo Email, Addy.io, SimpleLogin, and custom domains (toggleable in `flurry://settings/privacy`).
- **Ephemeral Site Permissions** — *"Allow until tab closed"* option in site permission prompts that revokes temporary grants automatically when the tab closes.
- **Edit Page Text (`Ctrl+Shift+E` / Right-click)** — Direct text editing and image replace/remove with navigation lock, reset, and customizable shortcut.
- **Flexible Workspace Layouts** — Switch between **Classic**, **Dynamic**, **Compact**, and **Vertical** tab layouts, centered omnibox, minimal URL mode, and frameless mode in `flurry://settings/appearance`.
- **Scan with VirusTotal** — Privacy-first local SHA-256 hash lookup right from Downloads (with a one-time 7-second legal disclaimer and drag-and-drop upload fallback for unindexed files).
- **Calm Onboarding & Pages** — Redesigned `flurry://welcome` setup (with explicit consent before local profile scanning), `flurry://about`, minimal dark New Tab Page, and custom snowy dark offline dinosaur page.

## Repository Structure

- [`src/`](src/) — Flurry-authored C++, Mojo, and WebUI/extension source files (mirrored to Chromium's tree paths).
- [`patches/flurry-chromium.patch`](patches/flurry-chromium.patch) — Unified diff of Flurry modifications against the `ungoogled-chromium` `159.0.8154.58` Windows source tree.
- [`assets/`](assets/) — Flurry vector logo and product icons.
- [`flags.windows.gn`](flags.windows.gn) — GN build configuration flags used for Windows builds.
- [`SECURITY.md`](SECURITY.md) & [`SHA256SUMS.txt`](SHA256SUMS.txt) — Release SHA-256 verification hashes and private security contact.

## Building from Source (Windows x64)

1. Prepare an `ungoogled-chromium-windows` (`159.0.8154.58`) checkout via [ungoogled-chromium-windows](https://github.com/ungoogled-software/ungoogled-chromium-windows).
2. Copy the contents of [`src/`](src/) into `build/src/`.
3. Apply [`patches/flurry-chromium.patch`](patches/flurry-chromium.patch) inside `build/src/`.
4. Optionally place unpacked uBlock Origin Chromium files in `custom_assets/ublock/` for bundling.
5. Build `chrome` and `mini_installer` with Ninja using `flags.windows.gn`:
   ```bat
   ninja -C out\Default chrome mini_installer
   ```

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
