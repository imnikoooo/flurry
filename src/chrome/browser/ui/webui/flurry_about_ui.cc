#include "chrome/browser/ui/webui/flurry_about_ui.h"

#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/memory/ref_counted_memory.h"
#include "base/strings/string_util.h"
#include "base/system/sys_info.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/grit/chrome_unscaled_resources.h"
#include "components/version_info/version_info.h"
#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_data_source.h"
#include "services/network/public/mojom/content_security_policy.mojom.h"
#include "ui/base/resource/resource_bundle.h"

namespace {

constexpr char kFlurryVersion[] = "1.2.1";

std::string GetAboutHtml() {
  const std::string chromium_version(version_info::GetVersionNumber());
  const std::string os_type(version_info::GetOSType());
  const std::string arch = base::SysInfo::OperatingSystemArchitecture();

  std::string html = R"HTML(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>About Flurry</title>
<style>
  :root {
    color-scheme: dark;
    --bg: #0c0f15;
    --surface: #111620;
    --border: rgba(255, 255, 255, 0.08);
    --divider: rgba(255, 255, 255, 0.06);
    --text: #e8e6f0;
    --text-soft: #c7c3d6;
    --muted: #8b879c;
    --accent: #c5b4f3;
    --accent-soft: rgba(197, 180, 243, 0.10);
    --accent-border: rgba(197, 180, 243, 0.24);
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
    background: var(--bg);
    color: var(--text);
    font-family: 'Google Sans', 'Plus Jakarta Sans', 'Segoe UI', system-ui, sans-serif;
    -webkit-font-smoothing: antialiased;
  }
  body {
    display: flex;
    justify-content: center;
    padding: 64px 24px 64px;
  }
  main {
    width: 100%;
    max-width: 680px;
  }
  .header {
    display: flex;
    align-items: center;
    gap: 18px;
    margin-bottom: 24px;
  }
  .logo {
    width: 56px;
    height: 56px;
    border-radius: 14px;
    display: block;
    flex-shrink: 0;
  }
  .title-row {
    display: flex;
    align-items: baseline;
    gap: 10px;
    flex-wrap: wrap;
  }
  .title {
    margin: 0;
    font-size: 28px;
    font-weight: 600;
    letter-spacing: -0.025em;
    line-height: 1.15;
  }
  .version-pill {
    font-size: 12px;
    font-weight: 600;
    color: var(--accent);
    background: var(--accent-soft);
    border: 1px solid var(--accent-border);
    border-radius: 999px;
    padding: 3px 10px;
    letter-spacing: 0.01em;
  }
  .version-sub {
    margin-top: 6px;
    font-size: 13px;
    color: var(--muted);
  }
  .intro {
    margin: 0 0 28px;
    font-size: 14.5px;
    line-height: 1.65;
    color: var(--text-soft);
  }
  .section {
    margin-bottom: 26px;
  }
  .section-label {
    margin: 0 0 10px;
    font-size: 11.5px;
    font-weight: 600;
    letter-spacing: 0.06em;
    text-transform: uppercase;
    color: var(--muted);
  }
  .card {
    background: var(--surface);
    border: 1px solid var(--border);
    border-radius: 12px;
    padding: 4px 18px;
  }
  .meta-grid {
    display: grid;
    grid-template-columns: repeat(2, minmax(0, 1fr));
    background: var(--surface);
    border: 1px solid var(--border);
    border-radius: 12px;
    overflow: hidden;
  }
  .meta-cell {
    padding: 13px 16px;
    border-bottom: 1px solid var(--divider);
    border-right: 1px solid var(--divider);
  }
  .meta-cell:nth-child(2n) {
    border-right: none;
  }
  .meta-cell:nth-last-child(-n+2) {
    border-bottom: none;
  }
  .meta-k {
    font-size: 11.5px;
    color: var(--muted);
    margin-bottom: 4px;
  }
  .meta-v {
    font-size: 13.5px;
    font-weight: 500;
    color: var(--text);
  }
  .rows {
    margin: 0;
    list-style: none;
    padding: 0;
  }
  .rows li {
    padding: 13px 0;
    font-size: 13.5px;
    line-height: 1.55;
    color: var(--text-soft);
    border-bottom: 1px solid var(--divider);
  }
  .rows li:last-child {
    border-bottom: none;
  }
  .row-head {
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 12px;
    margin-bottom: 3px;
  }
  .row-title {
    color: var(--text);
    font-weight: 500;
  }
  .badge {
    font-size: 11px;
    font-weight: 500;
    color: var(--accent);
    border: 1px solid var(--accent-border);
    background: rgba(197, 180, 243, 0.06);
    border-radius: 999px;
    padding: 2px 8px;
    white-space: nowrap;
  }
  .badge-muted {
    color: var(--muted);
    border-color: var(--border);
    background: rgba(255, 255, 255, 0.03);
  }
  .features li {
    position: relative;
    padding-left: 16px;
  }
  .features li::before {
    content: "";
    position: absolute;
    left: 0;
    top: 20px;
    width: 5px;
    height: 5px;
    border-radius: 50%;
    background: var(--accent);
  }
  code {
    font-family: ui-monospace, SFMono-Regular, Consolas, monospace;
    font-size: 12px;
    color: var(--accent);
    background: rgba(197, 180, 243, 0.08);
    padding: 1px 5px;
    border-radius: 4px;
  }
  footer {
    border-top: 1px solid var(--divider);
    padding-top: 20px;
    margin-top: 32px;
    display: flex;
    align-items: center;
    justify-content: space-between;
    flex-wrap: wrap;
    gap: 12px;
    font-size: 13px;
    color: var(--text-soft);
  }
  .footer-links {
    display: flex;
    align-items: center;
    gap: 14px;
    font-size: 12.5px;
    color: var(--muted);
  }
  a {
    color: var(--accent);
    text-decoration: none;
  }
  a:hover {
    text-decoration: underline;
  }
  @media (max-width: 540px) {
    .meta-grid { grid-template-columns: 1fr; }
    .meta-cell { border-right: none; }
    .meta-cell:nth-last-child(-n+2) { border-bottom: 1px solid var(--divider); }
    .meta-cell:last-child { border-bottom: none; }
  }
</style>
</head>
<body>
  <main>
    <div class="header">
      <img class="logo" src="chrome://flurry-about/logo.png" alt="Flurry">
      <div>
        <div class="title-row">
          <h1 class="title">Flurry</h1>
          <span class="version-pill">v{{FLURRY_VERSION}}</span>
        </div>
        <div class="version-sub">Engine Chromium {{CHROMIUM_VERSION}} &middot; ungoogled-chromium base &middot; {{OS}} ({{ARCH}})</div>
      </div>
    </div>

    <p class="intro">
      Flurry is a quiet, privacy-focused desktop browser built on ungoogled-chromium. It keeps Chromium's speed, sandboxing, and web compatibility while stripping Google telemetry, background bloat, and autofill clutter&mdash;adding practical daily tools without turning into noise.
    </p>

    <section class="section">
      <h2 class="section-label">Build details</h2>
      <div class="meta-grid">
        <div class="meta-cell">
          <div class="meta-k">Flurry Release</div>
          <div class="meta-v">v{{FLURRY_VERSION}}</div>
        </div>
        <div class="meta-cell">
          <div class="meta-k">Chromium Base</div>
          <div class="meta-v">{{CHROMIUM_VERSION}}</div>
        </div>
        <div class="meta-cell">
          <div class="meta-k">Platform</div>
          <div class="meta-v">{{OS}} &middot; {{ARCH}}</div>
        </div>
        <div class="meta-cell">
          <div class="meta-k">Telemetry &amp; Sync</div>
          <div class="meta-v">Disabled by design</div>
        </div>
      </div>
    </section>

    <section class="section">
      <h2 class="section-label">What's inside</h2>
      <div class="card">
        <ul class="rows features">
          <li><strong>Built-in uBlock Origin</strong> &mdash; efficient content and tracker blocking configured out of the box.</li>
          <li><strong>Clean Link Copying</strong> &mdash; removes <code>utm_*</code>, <code>fbclid</code>, <code>gclid</code>, click-redirect wrappers, and Amazon query tails on copy, via right-click, or from the omnibox icon.</li>
          <li><strong>Flexible Workspace Layouts</strong> &mdash; switch between Classic, Dynamic, Compact, and Vertical tab layouts, centered omnibox, minimal URLs, and frameless mode in <code>flurry://settings/appearance</code>.</li>
          <li><strong>Inline Burner Mail &amp; Ephemeral Permissions</strong> &mdash; opt-in temporary addresses with provider switching, per-tab <em>Allow until tab closed</em> grants, and Safe Edit Mode (<code>Ctrl+Shift+E</code>).</li>
          <li><strong>Local Hash Inspection</strong> &mdash; look up downloaded files' local SHA-256 hashes on VirusTotal directly from Downloads without uploading files.</li>
        </ul>
      </div>
    </section>

    <section class="section">
      <h2 class="section-label">Open-source credits</h2>
      <div class="card">
        <ul class="rows">
          <li>
            <div class="row-head">
              <span class="row-title">ungoogled-chromium</span>
              <span class="badge">BSD-3-Clause</span>
            </div>
            <div>Core de-Googled browser patches, domain substitution, and removal of proprietary Google services and binaries.</div>
          </li>
          <li>
            <div class="row-head">
              <span class="row-title">uBlock Origin</span>
              <span class="badge">GPLv3</span>
            </div>
            <div>Wide-spectrum network request, script, and cosmetic filter engine pre-bundled for default ad and tracker protection.</div>
          </li>
          <li>
            <div class="row-head">
              <span class="row-title">The Chromium Authors</span>
              <span class="badge">BSD-3-Clause</span>
            </div>
            <div>Multi-process site isolation, Blink rendering engine, V8 JavaScript runtime, and Win32/Views UI framework.</div>
          </li>
        </ul>
      </div>
    </section>

    <section class="section">
      <h2 class="section-label">External services</h2>
      <div class="card">
        <ul class="rows">
          <li>
            <div class="row-head">
              <span class="row-title">VirusTotal</span>
              <span class="badge badge-muted">Unaffiliated &middot; Hash lookup only</span>
            </div>
            <div>When you explicitly choose <em>Scan with VirusTotal</em> on a download, Flurry computes the local SHA-256 hash and opens <code>virustotal.com/gui/file/&lt;sha256&gt;</code>. Files are never uploaded automatically, and Flurry is not affiliated with or endorsed by VirusTotal or Google.</div>
          </li>
          <li>
            <div class="row-head">
              <span class="row-title">Disposable Email Relays</span>
              <span class="badge badge-muted">Optional &middot; On click</span>
            </div>
            <div>Used only when you click the inline burner mail icon on a signup field. Configurable in <code>flurry://settings/privacy</code> (Built-in, DuckDuckGo Email, Addy.io, SimpleLogin, or custom domain).</div>
          </li>
          <li>
            <div class="row-head">
              <span class="row-title">Anonymous Version Check</span>
              <span class="badge badge-muted">Zero cookies</span>
            </div>
            <div>Checks plain-text <code>version.txt</code> on GitHub with <code>credentials: 'omit'</code> and no persistent identifiers at startup to notify you of newer Flurry builds.</div>
          </li>
        </ul>
      </div>
    </section>

    <footer>
      <div>Made by Niko &middot; <a href="https://notniko.com" target="_blank" rel="noopener">notniko.com</a></div>
      <div class="footer-links">
        <a href="flurry://welcome">Setup guide</a>
        <a href="flurry://settings">Settings</a>
        <a href="flurry://downloads">Downloads</a>
      </div>
    </footer>
  </main>
</body>
</html>
)HTML";

  base::ReplaceSubstringsAfterOffset(&html, 0, "{{FLURRY_VERSION}}",
                                     kFlurryVersion);
  base::ReplaceSubstringsAfterOffset(&html, 0, "{{CHROMIUM_VERSION}}",
                                     chromium_version);
  base::ReplaceSubstringsAfterOffset(&html, 0, "{{OS}}", os_type);
  base::ReplaceSubstringsAfterOffset(&html, 0, "{{ARCH}}", arch);
  return html;
}

}  // namespace

FlurryAboutUI::FlurryAboutUI(content::WebUI* web_ui)
    : content::WebUIController(web_ui) {
  Profile* profile = Profile::FromWebUI(web_ui);
  content::WebUIDataSource* source =
      content::WebUIDataSource::CreateAndAdd(profile, "flurry-about");
  source->SetRequestFilter(
      base::BindRepeating([](const std::string& path) {
        return path.empty() || path == "index.html" || path == "logo.png";
      }),
      base::BindRepeating([](const std::string& path,
                             content::WebUIDataSource::GotDataCallback cb) {
        if (path == "logo.png") {
          std::move(cb).Run(
              ui::ResourceBundle::GetSharedInstance().LoadDataResourceBytes(
                  IDR_PRODUCT_LOGO_256));
          return;
        }
        std::move(cb).Run(
            base::MakeRefCounted<base::RefCountedString>(GetAboutHtml()));
      }));
  source->DisableTrustedTypesCSP();
  source->OverrideContentSecurityPolicy(
      network::mojom::CSPDirectiveName::ImgSrc,
      "img-src 'self' chrome://theme data:;");
  source->OverrideContentSecurityPolicy(
      network::mojom::CSPDirectiveName::StyleSrc,
      "style-src 'unsafe-inline';");
}

FlurryAboutUI::~FlurryAboutUI() = default;
