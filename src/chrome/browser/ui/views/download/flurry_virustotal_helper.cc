// Copyright 2026 The Flurry Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/views/download/flurry_virustotal_helper.h"

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "base/files/file.h"
#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/location.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/supports_user_data.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "base/values.h"
#include "chrome/browser/platform_util.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/scoped_tabbed_browser_displayer.h"
#include "chrome/browser/ui/views/chrome_layout_provider.h"
#include "chrome/common/chrome_isolated_world_ids.h"
#include "chrome/common/flurry_edit_page_helper.h"
#include "components/constrained_window/constrained_window_views.h"
#include "components/download/public/common/download_item.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/page_navigator.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "crypto/secure_hash.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/base/base_window.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/mojom/dialog_button.mojom.h"
#include "ui/base/mojom/ui_base_types.mojom-shared.h"
#include "ui/base/mojom/window_open_disposition.mojom.h"
#include "ui/base/page_transition_types.h"
#include "ui/views/controls/button/md_text_button.h"
#include "ui/views/controls/label.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/layout/box_layout_view.h"
#include "ui/views/style/typography.h"
#include "ui/views/view.h"
#include "ui/views/view_class_properties.h"
#include "ui/views/widget/widget.h"
#include "ui/views/window/dialog_delegate.h"
#include "url/gurl.h"

namespace flurry {
namespace {

constexpr int kCountdownSeconds = 7;
constexpr int kMaxCheckAttempts = 20;
const void* const kVirusTotalWatcherKey = &kVirusTotalWatcherKey;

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

std::u16string BuildUploadHintScript(const std::u16string& file_name) {
  std::string utf8_name = base::UTF16ToUTF8(file_name);
  if (utf8_name.empty()) {
    utf8_name = "your file";
  }
  std::string script = R"JS((function() {
  const HOST_ID = '__flurry_vt_upload_hint';
  if (document.getElementById(HOST_ID)) return;
  const root = document.documentElement || document.body;
  if (!root) return;
  const host = document.createElement('div');
  host.id = HOST_ID;
  host.style.position = 'fixed';
  host.style.bottom = '20px';
  host.style.left = '50%';
  host.style.transform = 'translateX(-50%)';
  host.style.zIndex = '2147483647';
  host.style.pointerEvents = 'none';
  const shadow = host.attachShadow({ mode: 'closed' });
  const style = document.createElement('style');
  style.textContent = `
    .pill {
      display: inline-flex;
      align-items: center;
      gap: 10px;
      padding: 8px 10px 8px 14px;
      background: rgba(12, 15, 21, 0.90);
      backdrop-filter: blur(16px);
      -webkit-backdrop-filter: blur(16px);
      border: 1px solid rgba(197, 180, 243, 0.28);
      border-radius: 999px;
      box-shadow: 0 12px 32px rgba(0, 0, 0, 0.48);
      font-family: 'Google Sans', 'Plus Jakarta Sans', 'Segoe UI', system-ui, sans-serif;
      font-size: 12.5px;
      color: #e8e6f0;
      white-space: nowrap;
      pointer-events: auto;
    }
    .dot {
      width: 6px;
      height: 6px;
      border-radius: 50%;
      background: #c5b4f3;
      flex-shrink: 0;
    }
    .close {
      appearance: none;
      background: rgba(255, 255, 255, 0.08);
      border: 1px solid rgba(255, 255, 255, 0.12);
      border-radius: 999px;
      color: #c2bece;
      cursor: pointer;
      font-family: inherit;
      font-size: 12px;
      line-height: 1;
      padding: 4px 8px;
    }
    .close:hover {
      background: rgba(255, 255, 255, 0.15);
      color: #e8e6f0;
    }
  `;
  const pill = document.createElement('div');
  pill.className = 'pill';
  const dot = document.createElement('span');
  dot.className = 'dot';
  const text = document.createElement('span');
  text.textContent = 'Not yet scanned \u2014 drop \u201c)JS";
  script += EscapeForSingleQuotedJs(utf8_name);
  script += R"JS(\u201d from the opened folder onto VirusTotal';
  const btn = document.createElement('button');
  btn.type = 'button';
  btn.className = 'close';
  btn.textContent = '\u00d7';
  btn.addEventListener('click', () => host.remove());
  pill.appendChild(dot);
  pill.appendChild(text);
  pill.appendChild(btn);
  shadow.appendChild(style);
  shadow.appendChild(pill);
  root.appendChild(host);
  setTimeout(() => { if (host.isConnected) host.remove(); }, 14000);
})();)JS";
  return base::UTF8ToUTF16(script);
}

// Watches a freshly opened VirusTotal hash-lookup tab. If VirusTotal renders
// "Item not found", redirects to the upload page and reveals the local file in
// Explorer so the user can drag-and-drop it right away.
class FlurryVirusTotalTabWatcher : public base::SupportsUserData::Data,
                                   public content::WebContentsObserver {
 public:
  FlurryVirusTotalTabWatcher(content::WebContents* contents,
                             Profile* profile,
                             base::FilePath file_path,
                             std::u16string file_name)
      : content::WebContentsObserver(contents),
        profile_(profile ? profile->GetWeakPtr() : nullptr),
        file_path_(std::move(file_path)),
        file_name_(std::move(file_name)) {}

  ~FlurryVirusTotalTabWatcher() override = default;

  void DidStartNavigation(content::NavigationHandle* handle) override {
    if (!handle || !handle->IsInPrimaryMainFrame() || handle->IsSameDocument()) {
      return;
    }
    const GURL& url = handle->GetURL();
    if (url.host() != "www.virustotal.com") {
      StopWatching();
      return;
    }
    if (state_ == State::kCheckingNotFound &&
        !url.path().starts_with("/gui/file/")) {
      StopWatching();
    }
  }

  void DidFinishLoad(content::RenderFrameHost* render_frame_host,
                     const GURL& validated_url) override {
    if (!render_frame_host || !render_frame_host->IsInPrimaryMainFrame()) {
      return;
    }
    if (validated_url.host() != "www.virustotal.com") {
      StopWatching();
      return;
    }
    if (state_ == State::kCheckingNotFound &&
        validated_url.path().starts_with("/gui/file/")) {
      StartCheckPolling();
      return;
    }
    if (state_ == State::kNavigatedToUpload &&
        validated_url.path().starts_with("/gui/home/upload")) {
      state_ = State::kDone;
      poll_timer_.Stop();
      render_frame_host->ExecuteJavaScriptInIsolatedWorld(
          BuildUploadHintScript(file_name_), base::DoNothing(),
          ISOLATED_WORLD_ID_CHROME_INTERNAL);
    }
  }

  void WebContentsDestroyed() override { StopWatching(); }

 private:
  enum class State { kCheckingNotFound, kNavigatedToUpload, kDone };

  void StopWatching() {
    state_ = State::kDone;
    poll_timer_.Stop();
    Observe(nullptr);
  }

  void StartCheckPolling() {
    if (poll_timer_.IsRunning() || state_ != State::kCheckingNotFound) {
      return;
    }
    attempts_ = 0;
    CheckOnce();
    poll_timer_.Start(
        FROM_HERE, base::Milliseconds(600),
        base::BindRepeating(&FlurryVirusTotalTabWatcher::CheckOnce,
                            base::Unretained(this)));
  }

  void CheckOnce() {
    if (state_ != State::kCheckingNotFound || !web_contents()) {
      poll_timer_.Stop();
      return;
    }
    if (++attempts_ > kMaxCheckAttempts) {
      StopWatching();
      return;
    }
    content::RenderFrameHost* rfh = web_contents()->GetPrimaryMainFrame();
    if (!rfh || !rfh->IsRenderFrameLive()) {
      return;
    }
    static constexpr char16_t kCheckScript[] = uR"JS((function() {
      function collectText(node) {
        if (!node) return '';
        if (node.nodeType === 3) return node.textContent || '';
        let out = '';
        if (node.shadowRoot) out += ' ' + collectText(node.shadowRoot);
        const kids = node.childNodes || [];
        for (let i = 0; i < kids.length; i++) out += ' ' + collectText(kids[i]);
        return out;
      }
      const txt = collectText(document.body).toLowerCase();
      if (txt.includes('item not found') || txt.includes('no matches found')) {
        return 'not_found';
      }
      if (txt.includes('security vendor') || txt.includes('community score') ||
          txt.includes('detection')) {
        return 'found';
      }
      return 'loading';
    })();)JS";

    rfh->ExecuteJavaScriptInIsolatedWorld(
        kCheckScript,
        base::BindOnce(&FlurryVirusTotalTabWatcher::OnCheckResult,
                       weak_factory_.GetWeakPtr()),
        ISOLATED_WORLD_ID_CHROME_INTERNAL);
  }

  void OnCheckResult(base::Value result) {
    if (state_ != State::kCheckingNotFound) {
      return;
    }
    const std::string* status = result.GetIfString();
    if (!status) {
      return;
    }
    if (*status == "found") {
      StopWatching();
      return;
    }
    if (*status == "not_found") {
      state_ = State::kNavigatedToUpload;
      poll_timer_.Stop();
      if (profile_ && !file_path_.empty()) {
        platform_util::ShowItemInFolder(profile_.get(), file_path_);
      }
      if (web_contents()) {
        web_contents()->GetController().LoadURL(
            GURL("https://www.virustotal.com/gui/home/upload"),
            content::Referrer(), ui::PAGE_TRANSITION_AUTO_TOPLEVEL,
            std::string());
      }
    }
  }

  State state_ = State::kCheckingNotFound;
  int attempts_ = 0;
  base::WeakPtr<Profile> profile_;
  base::FilePath file_path_;
  std::u16string file_name_;
  base::RepeatingTimer poll_timer_;
  base::WeakPtrFactory<FlurryVirusTotalTabWatcher> weak_factory_{this};
};

std::string ComputeLocalFileSha256Hex(const base::FilePath& file_path) {
  if (file_path.empty()) {
    return std::string();
  }
  base::File file(file_path, base::File::FLAG_OPEN | base::File::FLAG_READ);
  if (!file.IsValid()) {
    return std::string();
  }
  auto hasher = crypto::SecureHash::Create(crypto::SecureHash::SHA256);
  std::vector<uint8_t> buf(64 * 1024);
  while (true) {
    std::optional<size_t> bytes_read =
        file.ReadAtCurrentPos(base::as_writable_byte_span(buf));
    if (!bytes_read.has_value() || *bytes_read == 0) {
      break;
    }
    hasher->Update(base::span(buf).first(*bytes_read));
  }
  std::array<uint8_t, 32> digest;
  hasher->Finish(digest);
  return base::HexEncodeLower(digest);
}

void OpenVirusTotalUrl(Profile* profile,
                       BrowserWindowInterface* browser,
                       const std::string& hex_hash,
                       base::FilePath file_path,
                       std::u16string file_name) {
  if (hex_hash.empty() || !profile) {
    return;
  }
  const GURL vt_url("https://www.virustotal.com/gui/file/" + hex_hash);
  BrowserWindowInterface* target_browser = browser;
  std::unique_ptr<chrome::ScopedTabbedBrowserDisplayer> displayer;
  if (!target_browser) {
    displayer = std::make_unique<chrome::ScopedTabbedBrowserDisplayer>(profile);
    target_browser = displayer->browser_window_interface();
  }
  if (!target_browser) {
    return;
  }
  content::WebContents* tab = target_browser->OpenURL(
      content::OpenURLParams(
          vt_url, content::Referrer(),
          ui::mojom::WindowOpenDisposition::kNewForegroundTab,
          ui::PAGE_TRANSITION_LINK, false),
      /*navigation_handle_callback=*/{});
  if (tab && !file_path.empty()) {
    tab->SetUserData(kVirusTotalWatcherKey,
                     std::make_unique<FlurryVirusTotalTabWatcher>(
                         tab, profile, std::move(file_path),
                         std::move(file_name)));
  }
}

void ExecuteVirusTotalLookup(Profile* profile,
                             BrowserWindowInterface* browser,
                             std::string raw_hash,
                             base::FilePath file_path,
                             std::u16string file_name) {
  if (!profile) {
    return;
  }
  if (raw_hash.size() == 32) {
    OpenVirusTotalUrl(
        profile, browser,
        base::HexEncodeLower(base::as_byte_span(raw_hash)),
        std::move(file_path), std::move(file_name));
    return;
  }

  base::WeakPtr<Profile> weak_profile = profile->GetWeakPtr();
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&ComputeLocalFileSha256Hex, file_path),
      base::BindOnce(
          [](base::WeakPtr<Profile> prof, base::FilePath path_copy,
             std::u16string name_copy, const std::string& hex_hash) {
            if (!prof || hex_hash.empty()) {
              return;
            }
            OpenVirusTotalUrl(prof.get(), nullptr, hex_hash,
                              std::move(path_copy), std::move(name_copy));
          },
          weak_profile, file_path, std::move(file_name)));
}

class FlurryVirusTotalDisclaimerContent : public views::View {
  METADATA_HEADER(FlurryVirusTotalDisclaimerContent, views::View)

 public:
  static void Show(Profile* profile,
                   BrowserWindowInterface* browser,
                   std::string raw_hash,
                   base::FilePath file_path,
                   std::u16string file_name) {
    BrowserWindowInterface* target_browser = browser;
    std::unique_ptr<chrome::ScopedTabbedBrowserDisplayer> displayer;
    if (!target_browser) {
      displayer =
          std::make_unique<chrome::ScopedTabbedBrowserDisplayer>(profile);
      target_browser = displayer->browser_window_interface();
    }
    gfx::NativeWindow parent =
        (target_browser && target_browser->GetWindow())
            ? target_browser->GetWindow()->GetNativeWindow()
            : gfx::NativeWindow();

    auto delegate = std::make_unique<views::DialogDelegate>();
    delegate->SetTitle(u"Scan with VirusTotal");
    delegate->SetShowCloseButton(true);
    delegate->SetModalType(ui::mojom::ModalType::kWindow);
    delegate->SetButtons(static_cast<int>(ui::mojom::DialogButton::kNone));
    delegate->set_fixed_width(440);
    delegate->set_margins(
        ChromeLayoutProvider::Get()->GetDialogInsetsForContentType(
            views::DialogContentType::kText,
            views::DialogContentType::kControl));
    delegate->SetContentsView(
        std::make_unique<FlurryVirusTotalDisclaimerContent>(
            profile, std::move(raw_hash), std::move(file_path),
            std::move(file_name)));

    if (parent) {
      constrained_window::CreateBrowserModalDialogViews(std::move(delegate),
                                                      parent)
          ->Show();
    } else {
      views::DialogDelegate::CreateDialogWidget(
          std::move(delegate), gfx::NativeWindow(), gfx::NativeWindow())
          ->Show();
    }
  }

  FlurryVirusTotalDisclaimerContent(Profile* profile,
                                    std::string raw_hash,
                                    base::FilePath file_path,
                                    std::u16string file_name)
      : profile_(profile->GetWeakPtr()),
        profile_path_(profile->GetPath()),
        raw_hash_(std::move(raw_hash)),
        file_path_(std::move(file_path)),
        file_name_(std::move(file_name)) {
    auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kVertical, gfx::Insets(), 12));
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kStretch);

    auto* disclaimer_label = AddChildView(std::make_unique<views::Label>(
        u"By clicking Proceed, you acknowledge and agree to VirusTotal\u2019s "
        u"Terms of Service and Privacy Policy. Flurry is an independent "
        u"project and is not affiliated with or endorsed by VirusTotal or "
        u"Google. This hash-lookup shortcut is provided 'as is' without "
        u"warranty of any kind."));
    disclaimer_label->SetMultiLine(true);
    disclaimer_label->SetHorizontalAlignment(gfx::ALIGN_LEFT);

    auto* privacy_note = AddChildView(std::make_unique<views::Label>(
        u"Only the local SHA-256 hash of \"" + file_name_ +
            u"\" will be checked \u2014 your file is never uploaded.",
        views::style::CONTEXT_DIALOG_BODY_TEXT, views::style::STYLE_SECONDARY));
    privacy_note->SetMultiLine(true);
    privacy_note->SetHorizontalAlignment(gfx::ALIGN_LEFT);

    auto* button_row = AddChildView(std::make_unique<views::BoxLayoutView>());
    button_row->SetOrientation(views::BoxLayout::Orientation::kHorizontal);
    button_row->SetMainAxisAlignment(
        views::BoxLayout::MainAxisAlignment::kEnd);
    button_row->SetBetweenChildSpacing(8);
    button_row->SetProperty(views::kMarginsKey, gfx::Insets::TLBR(8, 0, 0, 0));

    auto cancel_btn = std::make_unique<views::MdTextButton>(
        base::BindRepeating(&FlurryVirusTotalDisclaimerContent::OnCancelPressed,
                            base::Unretained(this)),
        u"Cancel");
    cancel_btn->SetStyle(ui::ButtonStyle::kTonal);
    button_row->AddChildView(std::move(cancel_btn));

    auto proceed_btn = std::make_unique<views::MdTextButton>(
        base::BindRepeating(
            &FlurryVirusTotalDisclaimerContent::OnProceedPressed,
            base::Unretained(this)),
        GetCountdownLabel());
    proceed_btn->SetEnabled(false);
    proceed_btn->SetStyle(ui::ButtonStyle::kTonal);
    proceed_btn->SetBgColorOverride(SkColorSetA(SK_ColorWHITE, 16));
    proceed_btn->SetEnabledTextColors(SkColorSetRGB(130, 126, 146));
    proceed_button_ = button_row->AddChildView(std::move(proceed_btn));

    countdown_timer_.Start(
        FROM_HERE, base::Seconds(1),
        base::BindRepeating(&FlurryVirusTotalDisclaimerContent::OnTimerTick,
                            base::Unretained(this)));
  }

  ~FlurryVirusTotalDisclaimerContent() override = default;

 private:
  std::u16string GetCountdownLabel() const {
    if (seconds_remaining_ > 0) {
      return u"Proceed (" + base::NumberToString16(seconds_remaining_) + u"s)";
    }
    return u"Proceed";
  }

  void OnTimerTick() {
    if (seconds_remaining_ > 0) {
      --seconds_remaining_;
    }
    if (!proceed_button_) {
      return;
    }
    proceed_button_->SetText(GetCountdownLabel());
    if (seconds_remaining_ <= 0) {
      countdown_timer_.Stop();
      proceed_button_->SetEnabled(true);
      proceed_button_->SetStyle(ui::ButtonStyle::kProminent);
      proceed_button_->SetBgColorOverride(SkColorSetRGB(197, 180, 243));
      proceed_button_->SetEnabledTextColors(SkColorSetRGB(12, 15, 21));
    }
  }

  void OnCancelPressed() {
    if (GetWidget()) {
      GetWidget()->CloseWithReason(
          views::Widget::ClosedReason::kCancelButtonClicked);
    }
  }

  void OnProceedPressed() {
    if (seconds_remaining_ > 0) {
      return;
    }
    SaveVirusTotalDisclaimerAccepted(profile_path_, true);
    Profile* prof = profile_.get();
    std::string hash_copy = raw_hash_;
    base::FilePath path_copy = file_path_;
    std::u16string name_copy = file_name_;
    if (GetWidget()) {
      GetWidget()->CloseWithReason(
          views::Widget::ClosedReason::kAcceptButtonClicked);
    }
    if (prof) {
      ExecuteVirusTotalLookup(prof, nullptr, std::move(hash_copy),
                              std::move(path_copy), std::move(name_copy));
    }
  }

  base::WeakPtr<Profile> profile_;
  base::FilePath profile_path_;
  std::string raw_hash_;
  base::FilePath file_path_;
  std::u16string file_name_;
  int seconds_remaining_ = kCountdownSeconds;
  raw_ptr<views::MdTextButton> proceed_button_ = nullptr;
  base::RepeatingTimer countdown_timer_;
};

BEGIN_METADATA(FlurryVirusTotalDisclaimerContent)
END_METADATA

}  // namespace

bool CanScanDownloadWithVirusTotal(const download::DownloadItem* item) {
  if (!item || item->GetState() != download::DownloadItem::COMPLETE) {
    return false;
  }
  if (!item->GetHash().empty()) {
    return true;
  }
  return !item->GetFileExternallyRemoved() && !item->GetFullPath().empty();
}

void ScanDownloadWithVirusTotal(Profile* profile,
                                BrowserWindowInterface* browser,
                                download::DownloadItem* item) {
  if (!profile || !item || !CanScanDownloadWithVirusTotal(item)) {
    return;
  }

  std::string raw_hash = item->GetHash();
  base::FilePath file_path = item->GetFullPath();
  std::u16string file_name = item->GetFileNameToReportUser().LossyDisplayName();

  if (!LoadVirusTotalDisclaimerAccepted(profile->GetPath())) {
    FlurryVirusTotalDisclaimerContent::Show(
        profile, browser, std::move(raw_hash), std::move(file_path),
        std::move(file_name));
    return;
  }

  ExecuteVirusTotalLookup(profile, browser, std::move(raw_hash),
                          std::move(file_path), std::move(file_name));
}

}  // namespace flurry
