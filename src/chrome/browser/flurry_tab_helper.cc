// Copyright 2026 The Flurry Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/flurry_tab_helper.h"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/unguessable_token.h"
#include "base/values.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/common/chrome_isolated_world_ids.h"
#include "chrome/common/flurry_edit_page_helper.h"
#include "chrome/common/flurry_page_scripts.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/navigation_throttle.h"
#include "content/public/browser/navigation_throttle_registry.h"
#include "content/public/browser/page.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/web_contents.h"
#include "net/base/load_flags.h"
#include "net/http/http_request_headers.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "services/network/public/mojom/fetch_api.mojom.h"
#include "url/gurl.h"

namespace {

constexpr size_t kMaxBurnerResponseBytes = 1024 * 1024;
constexpr char kBurnerUserAgent[] =
    "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
    "(KHTML, like Gecko) Chrome/135.0.0.0 Safari/537.36";
constexpr char kTempMailIoNewUrl[] =
    "https://api.internal.temp-mail.io/api/v3/email/new";
constexpr char kTempMailIoMsgsPrefix[] =
    "https://api.internal.temp-mail.io/api/v3/email/";
constexpr char kGuerrillaApiUrl[] =
    "https://api.guerrillamail.com/ajax.php";
constexpr char kMailTmDomainsUrl[] = "https://api.mail.tm/domains";
constexpr char kMailTmAccountsUrl[] = "https://api.mail.tm/accounts";
constexpr char kMailTmTokenUrl[] = "https://api.mail.tm/token";
constexpr char kMailTmMessagesUrl[] = "https://api.mail.tm/messages";

constexpr net::NetworkTrafficAnnotationTag kFlurryBurnerTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("flurry_burner_email", R"(
      semantics {
        sender: "Flurry Inline Burner Email"
        description:
          "Creates a disposable email address and polls for incoming verification "
          "messages when the user clicks 'Use a burner email' on a form."
        trigger: "User explicitly clicks 'Use a burner email'."
        data: "Disposable mailbox address and API bearer token only."
        destination: OTHER
      }
      policy {
        cookies_allowed: NO
        setting: "Triggered only by explicit user click on email input pill."
      })");

std::string StripBasicHtmlTags(std::string_view html) {
  std::string out;
  out.reserve(html.size());
  bool in_tag = false;
  for (char c : html) {
    if (c == '<') {
      in_tag = true;
      continue;
    }
    if (c == '>') {
      in_tag = false;
      out.push_back(' ');
      continue;
    }
    if (!in_tag) {
      out.push_back(c);
    }
  }
  return std::string(base::CollapseWhitespaceASCII(out, false));
}

std::string ExtractMailTmFrom(const base::DictValue& dict) {
  if (const base::DictValue* from_dict = dict.FindDict("from")) {
    const std::string* addr = from_dict->FindString("address");
    const std::string* name = from_dict->FindString("name");
    if (name && !name->empty() && addr && !addr->empty()) {
      return *name + " <" + *addr + ">";
    }
    if (addr) {
      return *addr;
    }
  } else if (const std::string* from_str = dict.FindString("from")) {
    return *from_str;
  }
  return std::string();
}

std::string RandomAlphaNum(size_t len) {
  static constexpr char kAlphabet[] = "abcdefghijkmnpqrstuvwxyz23456789";
  std::string raw = base::UnguessableToken::Create().ToString();
  std::string out;
  out.reserve(len);
  for (size_t i = 0; i < raw.size() && out.size() < len; ++i) {
    unsigned char c = static_cast<unsigned char>(raw[i]);
    out.push_back(kAlphabet[c % (sizeof(kAlphabet) - 1)]);
  }
  return out;
}

class FlurrySafeEditNavigationThrottle : public content::NavigationThrottle {
 public:
  explicit FlurrySafeEditNavigationThrottle(
      content::NavigationThrottleRegistry& registry)
      : content::NavigationThrottle(registry) {}
  ~FlurrySafeEditNavigationThrottle() override = default;

  ThrottleCheckResult WillStartRequest() override {
    return CheckLocked();
  }

  ThrottleCheckResult WillRedirectRequest() override {
    return CheckLocked();
  }

  const char* GetNameForLogging() override {
    return "FlurrySafeEditNavigationThrottle";
  }

 private:
  ThrottleCheckResult CheckLocked() {
    content::NavigationHandle* handle = navigation_handle();
    if (handle->IsInPrimaryMainFrame() && !handle->IsSameDocument() &&
        FlurryTabHelper::IsSafeEditActive(handle->GetWebContents())) {
      return CANCEL_AND_IGNORE;
    }
    return PROCEED;
  }
};

}  // namespace

WEB_CONTENTS_USER_DATA_KEY_IMPL(FlurryTabHelper);

// static
void FlurryTabHelper::BindFlurryPageBridge(
    content::RenderFrameHost* render_frame_host,
    mojo::PendingReceiver<flurry::mojom::FlurryPageBridge> receiver) {
  if (!render_frame_host) {
    return;
  }
  content::WebContents* contents =
      content::WebContents::FromRenderFrameHost(render_frame_host);
  if (!contents) {
    return;
  }
  FlurryTabHelper::CreateForWebContents(contents);
  FlurryTabHelper::FromWebContents(contents)->AddBridgeReceiver(
      render_frame_host, std::move(receiver));
}

// static
bool FlurryTabHelper::IsSafeEditActive(content::WebContents* contents) {
  if (!contents) {
    return false;
  }
  FlurryTabHelper* helper = FlurryTabHelper::FromWebContents(contents);
  return helper && helper->safe_edit_active();
}

// static
void FlurryTabHelper::ToggleSafeEdit(content::WebContents* contents,
                                     std::string_view shortcut) {
  if (!contents) {
    return;
  }
  FlurryTabHelper::CreateForWebContents(contents);
  FlurryTabHelper* helper = FlurryTabHelper::FromWebContents(contents);
  helper->ToggleSafeEditInternal(shortcut);
}

// static
void FlurryTabHelper::SetSafeEditActive(content::WebContents* contents,
                                        bool active,
                                        std::string_view shortcut) {
  if (!contents) {
    return;
  }
  FlurryTabHelper::CreateForWebContents(contents);
  FlurryTabHelper* helper = FlurryTabHelper::FromWebContents(contents);
  helper->SetSafeEditInternal(active, shortcut);
}

// static
void FlurryTabHelper::MaybeCreateNavigationThrottle(
    content::NavigationThrottleRegistry& registry) {
  content::NavigationHandle& handle = registry.GetNavigationHandle();
  if (handle.IsInPrimaryMainFrame() &&
      FlurryTabHelper::IsSafeEditActive(handle.GetWebContents())) {
    registry.AddThrottle(
        std::make_unique<FlurrySafeEditNavigationThrottle>(registry));
  }
}

FlurryTabHelper::FlurryTabHelper(content::WebContents* contents)
    : content::WebContentsUserData<FlurryTabHelper>(*contents),
      content::WebContentsObserver(contents) {
  RegenerateIpcToken();
}

FlurryTabHelper::~FlurryTabHelper() = default;

base::CallbackListSubscription FlurryTabHelper::RegisterStateChangedCallback(
    base::RepeatingClosure callback) {
  return state_changed_callbacks_.Add(std::move(callback));
}

void FlurryTabHelper::RegenerateIpcToken() {
  ipc_token_ =
      "__flurry_ipc__:" + base::UnguessableToken::Create().ToString() + ":";
}

void FlurryTabHelper::NotifyStateChanged() {
  state_changed_callbacks_.Notify();
}

void FlurryTabHelper::ToggleSafeEditInternal(std::string_view shortcut) {
  SetSafeEditInternal(!safe_edit_active_, shortcut);
}

void FlurryTabHelper::SetSafeEditInternal(bool active,
                                          std::string_view shortcut) {
  content::RenderFrameHost* rfh = web_contents()->GetPrimaryMainFrame();
  if (!rfh) {
    return;
  }
  if (safe_edit_active_ == active) {
    return;
  }
  safe_edit_active_ = active;
  rfh->ExecuteJavaScriptInIsolatedWorld(
      flurry::BuildEditPageTextScript(shortcut, ipc_token_), base::DoNothing(),
      ISOLATED_WORLD_ID_CHROME_INTERNAL);
  NotifyStateChanged();
}

void FlurryTabHelper::PrimaryPageChanged(content::Page& page) {
  const bool had_state = safe_edit_active_;
  safe_edit_active_ = false;
  if (pending_poll_callback_) {
    std::move(pending_poll_callback_).Run("{}");
  }
  if (burner_popup_open_) {
    burner_opened_in_top_ = true;
  }
  last_burner_rfh_id_ = content::GlobalRenderFrameHostId();
  if (had_state) {
    NotifyStateChanged();
  }
  // Ensure scripts activate if this page was prerendered or restored from BFCache
  // before becoming primary.
  page.GetMainDocument().ForEachRenderFrameHost(
      [this](content::RenderFrameHost* rfh) {
        if (rfh && rfh->IsDOMContentLoaded()) {
          InjectPageScriptsForFrame(rfh, rfh->GetLastCommittedURL());
        }
      });
}

void FlurryTabHelper::DOMContentLoaded(
    content::RenderFrameHost* render_frame_host) {
  if (!render_frame_host) {
    return;
  }
  InjectPageScriptsForFrame(render_frame_host,
                            render_frame_host->GetLastCommittedURL());
}

void FlurryTabHelper::DidFinishLoad(content::RenderFrameHost* render_frame_host,
                                    const GURL& validated_url) {
  if (!render_frame_host) {
    return;
  }
  const GURL& frame_url = validated_url.is_valid()
                              ? validated_url
                              : render_frame_host->GetLastCommittedURL();
  InjectPageScriptsForFrame(render_frame_host, frame_url);
}

void FlurryTabHelper::InjectPageScriptsForFrame(
    content::RenderFrameHost* render_frame_host,
    const GURL& frame_url) {
  if (!render_frame_host || !render_frame_host->IsRenderFrameLive() ||
      !render_frame_host->IsActive() ||
      (!frame_url.SchemeIsHTTPOrHTTPS() && !frame_url.IsAboutSrcdoc())) {
    return;
  }

  Profile* profile =
      Profile::FromBrowserContext(web_contents()->GetBrowserContext());
  const flurry::BurnerEmailConfig cfg =
      profile ? flurry::LoadBurnerEmailConfig(profile->GetPath())
              : flurry::BurnerEmailConfig{};
  if (!cfg.enabled) {
    return;
  }

  render_frame_host->ExecuteJavaScriptInIsolatedWorld(
      flurry::BuildBurnerEmailScript(ipc_token_), base::DoNothing(),
      ISOLATED_WORLD_ID_CHROME_INTERNAL);
}

void FlurryTabHelper::AddBridgeReceiver(
    content::RenderFrameHost* render_frame_host,
    mojo::PendingReceiver<flurry::mojom::FlurryPageBridge> receiver) {
  if (!render_frame_host) {
    return;
  }
  bridge_receivers_.Add(this, std::move(receiver),
                        render_frame_host->GetGlobalId());
}

void FlurryTabHelper::SendMessage(const std::string& json_payload,
                                  SendMessageCallback callback) {
  std::optional<base::DictValue> dict = base::JSONReader::ReadDict(
      json_payload, base::JSON_PARSE_CHROMIUM_EXTENSIONS);
  if (!dict) {
    std::move(callback).Run("{}");
    return;
  }
  content::RenderFrameHost* source_frame =
      content::RenderFrameHost::FromID(bridge_receivers_.current_context());
  HandleBridgeDict(source_frame, *dict, std::move(callback));
}

void FlurryTabHelper::OnDidAddMessageToConsole(
    content::RenderFrameHost* source_frame,
    blink::mojom::ConsoleMessageLevel log_level,
    const std::u16string& message,
    int32_t line_no,
    const std::u16string& source_id,
    const std::optional<std::u16string>& untrusted_stack_trace) {
  if (!source_frame || ipc_token_.empty()) {
    return;
  }

  std::string utf8 = base::UTF16ToUTF8(message);
  if (!utf8.starts_with(ipc_token_)) {
    return;
  }

  std::string_view json_str = std::string_view(utf8).substr(ipc_token_.size());
  std::optional<base::DictValue> dict = base::JSONReader::ReadDict(
      json_str, base::JSON_PARSE_CHROMIUM_EXTENSIONS);
  if (!dict) {
    return;
  }
  HandleBridgeDict(source_frame, *dict, SendMessageCallback());
}

void FlurryTabHelper::HandleBridgeDict(content::RenderFrameHost* source_frame,
                                       const base::DictValue& dict,
                                       SendMessageCallback callback) {
  const std::string* cmd = dict.FindString("cmd");
  if (!cmd) {
    if (callback) {
      std::move(callback).Run("{}");
    }
    return;
  }

  if (*cmd == "safe_edit_done") {
    if (safe_edit_active_) {
      safe_edit_active_ = false;
      NotifyStateChanged();
    }
    if (callback) {
      std::move(callback).Run("{}");
    }
  } else if (*cmd == "safe_edit_reset") {
    safe_edit_active_ = false;
    NotifyStateChanged();
    if (callback) {
      std::move(callback).Run("{}");
    }
    web_contents()->GetController().Reload(content::ReloadType::NORMAL, false);
  } else if (*cmd == "burner_create") {
    Profile* profile =
        Profile::FromBrowserContext(web_contents()->GetBrowserContext());
    flurry::BurnerEmailConfig cfg =
        profile ? flurry::LoadBurnerEmailConfig(profile->GetPath())
                : flurry::BurnerEmailConfig{};
    if (!cfg.enabled) {
      if (callback) {
        std::move(callback).Run(
            "{\"cmd\":\"burner_create\",\"ok\":false,\"enabled\":false,"
            "\"error\":\"Disabled in Settings\"}");
      }
      return;
    }
    if (const std::string* req_prov = dict.FindString("provider")) {
      std::string norm = flurry::NormalizeBurnerProvider(*req_prov);
      if (norm != cfg.provider && profile) {
        cfg.provider = norm;
        flurry::SaveBurnerEmailConfig(profile->GetPath(), cfg);
      }
    }
    if (pending_create_callback_) {
      std::move(pending_create_callback_)
          .Run("{\"cmd\":\"burner_create\",\"ok\":false,\"error\":\"Cancelled\"}");
    }
    if (callback) {
      pending_create_callback_ = std::move(callback);
    }
    burner_popup_open_ = true;
    burner_opened_in_top_ =
        source_frame ? source_frame->IsInPrimaryMainFrame() : true;
    if (source_frame) {
      last_burner_rfh_id_ = source_frame->GetGlobalId();
    }
    const std::string* hostname = dict.FindString("hostname");
    StartBurnerCreate(hostname ? *hostname : std::string());
  } else if (*cmd == "burner_set_provider") {
    Profile* profile =
        Profile::FromBrowserContext(web_contents()->GetBrowserContext());
    if (profile) {
      flurry::BurnerEmailConfig cfg =
          flurry::LoadBurnerEmailConfig(profile->GetPath());
      if (const std::string* prov = dict.FindString("provider")) {
        cfg.provider = flurry::NormalizeBurnerProvider(*prov);
        flurry::SaveBurnerEmailConfig(profile->GetPath(), cfg);
      }
    }
    if (callback) {
      std::move(callback).Run("{}");
    }
  } else if (*cmd == "burner_open_settings") {
    web_contents()->OpenURL(
        content::OpenURLParams(
            GURL("chrome://settings/privacy"), content::Referrer(),
            ui::mojom::WindowOpenDisposition::kNewForegroundTab,
            ui::PAGE_TRANSITION_LINK, false),
        /*navigation_handle_callback=*/{});
    if (callback) {
      std::move(callback).Run("{}");
    }
  } else if (*cmd == "burner_open") {
    burner_popup_open_ = true;
    burner_opened_in_top_ =
        source_frame ? source_frame->IsInPrimaryMainFrame() : true;
    if (callback) {
      std::move(callback).Run("{}");
    }
  } else if (*cmd == "burner_close") {
    burner_popup_open_ = false;
    if (callback) {
      std::move(callback).Run("{}");
    }
  } else if (*cmd == "burner_state") {
    Profile* profile =
        Profile::FromBrowserContext(web_contents()->GetBrowserContext());
    const flurry::BurnerEmailConfig cfg =
        profile ? flurry::LoadBurnerEmailConfig(profile->GetPath())
                : flurry::BurnerEmailConfig{};
    base::DictValue res = BuildBurnerMessagesDict();
    res.Set("cmd", "burner_state");
    res.Set("enabled", cfg.enabled);
    res.Set("provider", burner_email_.empty() ? cfg.provider
                                              : burner_provider_id_);
    res.Set("polling", burner_email_.empty() ? (cfg.provider == "builtin")
                                             : burner_supports_polling_);
    res.Set("open", cfg.enabled && burner_popup_open_);
    res.Set("inTop", burner_opened_in_top_);
    res.Set("email", burner_email_);
    if (callback) {
      std::optional<std::string> json = base::WriteJson(res);
      std::move(callback).Run(json.value_or("{}"));
    }
  } else if (*cmd == "burner_poll") {
    if (source_frame) {
      last_burner_rfh_id_ = source_frame->GetGlobalId();
    }
    if (active_loader_ || burner_email_.empty() || !burner_supports_polling_) {
      if (callback) {
        std::optional<std::string> json =
            base::WriteJson(BuildBurnerMessagesDict());
        std::move(callback).Run(json.value_or("{}"));
      }
      return;
    }
    if (pending_poll_callback_) {
      std::optional<std::string> json =
          base::WriteJson(BuildBurnerMessagesDict());
      std::move(pending_poll_callback_).Run(json.value_or("{}"));
    }
    if (callback) {
      pending_poll_callback_ = std::move(callback);
    }
    StartBurnerPoll();
  } else if (callback) {
    std::move(callback).Run("{}");
  }
}

void FlurryTabHelper::StartBurnerCreate(const std::string& site_host) {
  active_loader_.reset();
  burner_provider_ = BurnerProvider::kNone;
  burner_email_.clear();
  burner_token_.clear();
  ordered_msg_ids_.clear();
  cached_messages_.clear();

  Profile* profile =
      Profile::FromBrowserContext(web_contents()->GetBrowserContext());
  const flurry::BurnerEmailConfig cfg =
      profile ? flurry::LoadBurnerEmailConfig(profile->GetPath())
              : flurry::BurnerEmailConfig{};
  burner_provider_id_ = cfg.provider;
  burner_supports_polling_ = (cfg.provider == "builtin");

  if (cfg.provider != "builtin") {
    StartExternalProviderCreate(cfg.provider, cfg.custom_domain, cfg.api_token,
                                site_host);
    return;
  }

  auto* partition =
      web_contents()->GetBrowserContext()->GetDefaultStoragePartition();
  if (!partition) {
    base::DictValue res;
    res.Set("cmd", "burner_create");
    res.Set("ok", false);
    res.Set("error", "No network partition");
    FinishBurnerCreate(res);
    return;
  }

  auto request = std::make_unique<network::ResourceRequest>();
  request->url = GURL(kTempMailIoNewUrl);
  request->method = "POST";
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  request->headers.SetHeader("Accept", "application/json");
  request->headers.SetHeader(net::HttpRequestHeaders::kUserAgent,
                             kBurnerUserAgent);

  active_loader_ = network::SimpleURLLoader::Create(
      std::move(request), kFlurryBurnerTrafficAnnotation);
  active_loader_->AttachStringForUpload(
      "{\"min_name_length\":10,\"max_name_length\":10}", "application/json");
  active_loader_->SetTimeoutDuration(base::Seconds(3));
  active_loader_->DownloadToString(
      partition->GetURLLoaderFactoryForBrowserProcess().get(),
      base::BindOnce(&FlurryTabHelper::OnTempMailIoResponse,
                     weak_factory_.GetWeakPtr()),
      kMaxBurnerResponseBytes);
}

void FlurryTabHelper::OnTempMailIoResponse(std::optional<std::string> body) {
  active_loader_.reset();
  if (body) {
    if (auto dict = base::JSONReader::ReadDict(
            *body, base::JSON_PARSE_CHROMIUM_EXTENSIONS)) {
      const std::string* email = dict->FindString("email");
      const std::string* token = dict->FindString("token");
      if (email && !email->empty() && email->find('@') != std::string::npos) {
        burner_provider_ = BurnerProvider::kTempMailIo;
        burner_email_ = *email;
        burner_token_ = token ? *token : *email;

        base::DictValue res;
        res.Set("cmd", "burner_create");
        res.Set("ok", true);
        res.Set("email", burner_email_);
        res.Set("provider", "temp-mail.io");
        FinishBurnerCreate(res);
        return;
      }
    }
  }

  StartGuerrillaMailCreate();
}

void FlurryTabHelper::StartGuerrillaMailCreate() {
  auto* partition =
      web_contents()->GetBrowserContext()->GetDefaultStoragePartition();
  if (!partition) {
    StartMailTmDomainsFetch();
    return;
  }

  auto request = std::make_unique<network::ResourceRequest>();
  request->url =
      GURL(std::string(kGuerrillaApiUrl) + "?f=get_email_address");
  request->method = "GET";
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  request->headers.SetHeader("Accept", "application/json");
  request->headers.SetHeader(net::HttpRequestHeaders::kUserAgent,
                             kBurnerUserAgent);

  active_loader_ = network::SimpleURLLoader::Create(
      std::move(request), kFlurryBurnerTrafficAnnotation);
  active_loader_->SetTimeoutDuration(base::Seconds(3));
  active_loader_->DownloadToString(
      partition->GetURLLoaderFactoryForBrowserProcess().get(),
      base::BindOnce(&FlurryTabHelper::OnGuerrillaMailCreateResponse,
                     weak_factory_.GetWeakPtr()),
      kMaxBurnerResponseBytes);
}

void FlurryTabHelper::OnGuerrillaMailCreateResponse(
    std::optional<std::string> body) {
  active_loader_.reset();
  if (body) {
    if (auto dict = base::JSONReader::ReadDict(
            *body, base::JSON_PARSE_CHROMIUM_EXTENSIONS)) {
      const std::string* email = dict->FindString("email_addr");
      const std::string* sid = dict->FindString("sid_token");
      if (email && !email->empty() && email->find('@') != std::string::npos &&
          sid && !sid->empty()) {
        burner_provider_ = BurnerProvider::kGuerrillaMail;
        burner_email_ = *email;
        burner_token_ = *sid;

        base::DictValue res;
        res.Set("cmd", "burner_create");
        res.Set("ok", true);
        res.Set("email", burner_email_);
        res.Set("provider", "guerrillamail");
        FinishBurnerCreate(res);
        return;
      }
    }
  }

  StartMailTmDomainsFetch();
}

void FlurryTabHelper::StartMailTmDomainsFetch() {
  auto* partition =
      web_contents()->GetBrowserContext()->GetDefaultStoragePartition();
  if (!partition) {
    return;
  }

  auto request = std::make_unique<network::ResourceRequest>();
  request->url = GURL(kMailTmDomainsUrl);
  request->method = "GET";
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  request->headers.SetHeader("Accept", "application/json");
  request->headers.SetHeader(net::HttpRequestHeaders::kUserAgent,
                             kBurnerUserAgent);

  active_loader_ = network::SimpleURLLoader::Create(
      std::move(request), kFlurryBurnerTrafficAnnotation);
  active_loader_->SetTimeoutDuration(base::Seconds(3));
  active_loader_->DownloadToString(
      partition->GetURLLoaderFactoryForBrowserProcess().get(),
      base::BindOnce(&FlurryTabHelper::OnMailTmDomainsResponse,
                     weak_factory_.GetWeakPtr()),
      kMaxBurnerResponseBytes);
}

void FlurryTabHelper::OnMailTmDomainsResponse(std::optional<std::string> body) {
  active_loader_.reset();
  std::string chosen_domain;
  if (body) {
    if (auto dict = base::JSONReader::ReadDict(
            *body, base::JSON_PARSE_CHROMIUM_EXTENSIONS)) {
      if (const base::ListValue* members = dict->FindList("hydra:member")) {
        for (const base::Value& entry : *members) {
          const base::DictValue* item = entry.GetIfDict();
          if (!item) {
            continue;
          }
          const std::string* domain = item->FindString("domain");
          const bool is_active = item->FindBool("isActive").value_or(true);
          if (domain && !domain->empty() && is_active) {
            chosen_domain = *domain;
            break;
          }
        }
      }
    }
  }

  if (chosen_domain.empty()) {
    base::DictValue res;
    res.Set("cmd", "burner_create");
    res.Set("ok", false);
    res.Set("error", "Could not create temp mailbox");
    FinishBurnerCreate(res);
    return;
  }

  std::string email = "flurry." + RandomAlphaNum(8) + "@" + chosen_domain;
  std::string password = RandomAlphaNum(14) + "!A9";
  StartMailTmAccountCreate(email, password);
}

void FlurryTabHelper::StartMailTmAccountCreate(const std::string& email,
                                               const std::string& password) {
  auto* partition =
      web_contents()->GetBrowserContext()->GetDefaultStoragePartition();
  if (!partition) {
    return;
  }

  base::DictValue body_dict;
  body_dict.Set("address", email);
  body_dict.Set("password", password);
  std::optional<std::string> json_body = base::WriteJson(body_dict);
  if (!json_body) {
    return;
  }

  auto request = std::make_unique<network::ResourceRequest>();
  request->url = GURL(kMailTmAccountsUrl);
  request->method = "POST";
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  request->headers.SetHeader("Accept", "application/json");

  active_loader_ = network::SimpleURLLoader::Create(
      std::move(request), kFlurryBurnerTrafficAnnotation);
  active_loader_->AttachStringForUpload(*json_body, "application/json");
  active_loader_->SetTimeoutDuration(base::Seconds(10));
  active_loader_->DownloadToString(
      partition->GetURLLoaderFactoryForBrowserProcess().get(),
      base::BindOnce(&FlurryTabHelper::OnMailTmAccountCreated,
                     weak_factory_.GetWeakPtr(), email, password),
      kMaxBurnerResponseBytes);
}

void FlurryTabHelper::OnMailTmAccountCreated(const std::string& email,
                                             const std::string& password,
                                             std::optional<std::string> body) {
  active_loader_.reset();
  if (body) {
    if (auto dict = base::JSONReader::ReadDict(
            *body, base::JSON_PARSE_CHROMIUM_EXTENSIONS)) {
      if (dict->FindString("id") || dict->FindString("address")) {
        StartMailTmTokenFetch(email, password);
        return;
      }
    }
  }

  base::DictValue res;
  res.Set("cmd", "burner_create");
  res.Set("ok", false);
  res.Set("error", "Could not register temp mailbox");
  FinishBurnerCreate(res);
}

void FlurryTabHelper::StartMailTmTokenFetch(const std::string& email,
                                            const std::string& password) {
  auto* partition =
      web_contents()->GetBrowserContext()->GetDefaultStoragePartition();
  if (!partition) {
    return;
  }

  base::DictValue body_dict;
  body_dict.Set("address", email);
  body_dict.Set("password", password);
  std::optional<std::string> json_body = base::WriteJson(body_dict);
  if (!json_body) {
    return;
  }

  auto request = std::make_unique<network::ResourceRequest>();
  request->url = GURL(kMailTmTokenUrl);
  request->method = "POST";
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  request->headers.SetHeader("Accept", "application/json");

  active_loader_ = network::SimpleURLLoader::Create(
      std::move(request), kFlurryBurnerTrafficAnnotation);
  active_loader_->AttachStringForUpload(*json_body, "application/json");
  active_loader_->SetTimeoutDuration(base::Seconds(10));
  active_loader_->DownloadToString(
      partition->GetURLLoaderFactoryForBrowserProcess().get(),
      base::BindOnce(&FlurryTabHelper::OnMailTmTokenResponse,
                     weak_factory_.GetWeakPtr(), email, password),
      kMaxBurnerResponseBytes);
}

void FlurryTabHelper::OnMailTmTokenResponse(const std::string& email,
                                            const std::string& password,
                                            std::optional<std::string> body) {
  active_loader_.reset();
  if (body) {
    if (auto dict = base::JSONReader::ReadDict(
            *body, base::JSON_PARSE_CHROMIUM_EXTENSIONS)) {
      if (const std::string* token = dict->FindString("token")) {
        if (!token->empty()) {
          burner_provider_ = BurnerProvider::kMailTm;
          burner_email_ = email;
          burner_token_ = *token;

          base::DictValue res;
          res.Set("cmd", "burner_create");
          res.Set("ok", true);
          res.Set("email", burner_email_);
          res.Set("provider", "mail.tm");
          FinishBurnerCreate(res);
          return;
        }
      }
    }
  }

  base::DictValue res;
  res.Set("cmd", "burner_create");
  res.Set("ok", false);
  res.Set("error", "Could not obtain inbox token");
  FinishBurnerCreate(res);
}

void FlurryTabHelper::StartBurnerPoll() {
  if (active_loader_ || burner_email_.empty()) {
    return;
  }
  auto* partition =
      web_contents()->GetBrowserContext()->GetDefaultStoragePartition();
  if (!partition) {
    return;
  }

  auto request = std::make_unique<network::ResourceRequest>();
  request->method = "GET";
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  request->headers.SetHeader("Accept", "application/json");
  request->headers.SetHeader(net::HttpRequestHeaders::kUserAgent,
                             kBurnerUserAgent);

  if (burner_provider_ == BurnerProvider::kTempMailIo) {
    request->url =
        GURL(std::string(kTempMailIoMsgsPrefix) + burner_email_ + "/messages");
    active_loader_ = network::SimpleURLLoader::Create(
        std::move(request), kFlurryBurnerTrafficAnnotation);
    active_loader_->SetTimeoutDuration(base::Seconds(5));
    active_loader_->DownloadToString(
        partition->GetURLLoaderFactoryForBrowserProcess().get(),
        base::BindOnce(&FlurryTabHelper::OnTempMailIoPollResponse,
                       weak_factory_.GetWeakPtr()),
        kMaxBurnerResponseBytes);
  } else if (burner_provider_ == BurnerProvider::kGuerrillaMail) {
    request->url = GURL(std::string(kGuerrillaApiUrl) +
                        "?f=check_email&seq=0&sid_token=" + burner_token_);
    active_loader_ = network::SimpleURLLoader::Create(
        std::move(request), kFlurryBurnerTrafficAnnotation);
    active_loader_->SetTimeoutDuration(base::Seconds(5));
    active_loader_->DownloadToString(
        partition->GetURLLoaderFactoryForBrowserProcess().get(),
        base::BindOnce(&FlurryTabHelper::OnGuerrillaMailPollResponse,
                       weak_factory_.GetWeakPtr()),
        kMaxBurnerResponseBytes);
  } else if (burner_provider_ == BurnerProvider::kMailTm &&
             !burner_token_.empty()) {
    request->url = GURL(kMailTmMessagesUrl);
    request->headers.SetHeader("Authorization", "Bearer " + burner_token_);
    active_loader_ = network::SimpleURLLoader::Create(
        std::move(request), kFlurryBurnerTrafficAnnotation);
    active_loader_->SetTimeoutDuration(base::Seconds(5));
    active_loader_->DownloadToString(
        partition->GetURLLoaderFactoryForBrowserProcess().get(),
        base::BindOnce(&FlurryTabHelper::OnMailTmPollResponse,
                       weak_factory_.GetWeakPtr()),
        kMaxBurnerResponseBytes);
  }
}

void FlurryTabHelper::OnTempMailIoPollResponse(
    std::optional<std::string> body) {
  active_loader_.reset();
  if (!body) {
    PublishBurnerMessages();
    return;
  }

  std::optional<base::Value> parsed = base::JSONReader::Read(
      *body, base::JSON_PARSE_CHROMIUM_EXTENSIONS);
  if (!parsed || !parsed->is_list()) {
    PublishBurnerMessages();
    return;
  }

  ordered_msg_ids_.clear();
  for (const base::Value& entry : parsed->GetList()) {
    const base::DictValue* item = entry.GetIfDict();
    if (!item) {
      continue;
    }
    const std::string* id = item->FindString("id");
    std::string msg_id = id && !id->empty() ? *id : RandomAlphaNum(8);
    ordered_msg_ids_.push_back(msg_id);
    if (!cached_messages_.contains(msg_id)) {
      BurnerMessage msg;
      msg.id = msg_id;
      if (const std::string* from = item->FindString("from")) {
        msg.from = *from;
      }
      if (const std::string* subj = item->FindString("subject")) {
        msg.subject = *subj;
      }
      if (const std::string* text = item->FindString("body_text");
          text && !text->empty()) {
        msg.text = *text;
      } else if (const std::string* html = item->FindString("body_html");
                 html && !html->empty()) {
        msg.text = StripBasicHtmlTags(*html);
      }
      cached_messages_[msg_id] = std::move(msg);
    }
  }

  PublishBurnerMessages();
}

void FlurryTabHelper::OnGuerrillaMailPollResponse(
    std::optional<std::string> body) {
  active_loader_.reset();
  if (!body) {
    PublishBurnerMessages();
    return;
  }

  std::optional<base::DictValue> dict = base::JSONReader::ReadDict(
      *body, base::JSON_PARSE_CHROMIUM_EXTENSIONS);
  if (!dict) {
    PublishBurnerMessages();
    return;
  }

  const base::ListValue* list = dict->FindList("list");
  if (!list) {
    PublishBurnerMessages();
    return;
  }

  ordered_msg_ids_.clear();
  for (const base::Value& entry : *list) {
    const base::DictValue* item = entry.GetIfDict();
    if (!item) {
      continue;
    }
    std::string msg_id;
    if (const std::string* id_str = item->FindString("mail_id")) {
      msg_id = *id_str;
    } else if (std::optional<int> id_int = item->FindInt("mail_id")) {
      msg_id = base::NumberToString(*id_int);
    }
    if (msg_id.empty()) {
      msg_id = RandomAlphaNum(8);
    }
    const std::string* from = item->FindString("mail_from");
    std::optional<int> ts = item->FindInt("mail_timestamp");
    if (from && *from == "no-reply@guerrillamail.com" && ts && *ts == 0) {
      continue;
    }

    ordered_msg_ids_.push_back(msg_id);
    if (!cached_messages_.contains(msg_id)) {
      BurnerMessage msg;
      msg.id = msg_id;
      if (from) {
        msg.from = *from;
      }
      if (const std::string* subj = item->FindString("mail_subject")) {
        msg.subject = *subj;
      }
      if (const std::string* body_str = item->FindString("mail_body");
          body_str && !body_str->empty()) {
        msg.text = StripBasicHtmlTags(*body_str);
      } else if (const std::string* excerpt = item->FindString("mail_excerpt");
                 excerpt && !excerpt->empty()) {
        msg.text = *excerpt;
      }
      cached_messages_[msg_id] = std::move(msg);
    }
  }

  PublishBurnerMessages();
}

void FlurryTabHelper::OnMailTmPollResponse(std::optional<std::string> body) {
  active_loader_.reset();
  if (!body) {
    PublishBurnerMessages();
    return;
  }

  std::optional<base::DictValue> dict = base::JSONReader::ReadDict(
      *body, base::JSON_PARSE_CHROMIUM_EXTENSIONS);
  if (!dict) {
    PublishBurnerMessages();
    return;
  }

  const base::ListValue* list = dict->FindList("hydra:member");
  if (!list) {
    PublishBurnerMessages();
    return;
  }

  ordered_msg_ids_.clear();
  std::vector<std::string> pending_detail_ids;
  for (const base::Value& entry : *list) {
    const base::DictValue* item = entry.GetIfDict();
    if (!item) {
      continue;
    }
    const std::string* id = item->FindString("id");
    if (!id || id->empty()) {
      continue;
    }
    ordered_msg_ids_.push_back(*id);
    if (!cached_messages_.contains(*id)) {
      BurnerMessage msg;
      msg.id = *id;
      msg.from = ExtractMailTmFrom(*item);
      if (const std::string* subj = item->FindString("subject")) {
        msg.subject = *subj;
      }
      if (const std::string* intro = item->FindString("intro")) {
        msg.text = *intro;
      }
      cached_messages_[*id] = std::move(msg);
      pending_detail_ids.push_back(*id);
    }
  }

  if (!pending_detail_ids.empty()) {
    FetchNextMailTmMessageDetail(std::move(pending_detail_ids));
  } else {
    PublishBurnerMessages();
  }
}

void FlurryTabHelper::FetchNextMailTmMessageDetail(
    std::vector<std::string> pending_ids) {
  if (pending_ids.empty() || burner_token_.empty()) {
    PublishBurnerMessages();
    return;
  }

  auto* partition =
      web_contents()->GetBrowserContext()->GetDefaultStoragePartition();
  if (!partition) {
    PublishBurnerMessages();
    return;
  }

  std::string next_id = pending_ids.front();
  pending_ids.erase(pending_ids.begin());

  auto request = std::make_unique<network::ResourceRequest>();
  request->url = GURL(std::string(kMailTmMessagesUrl) + "/" + next_id);
  request->method = "GET";
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  request->headers.SetHeader("Accept", "application/json");
  request->headers.SetHeader("Authorization", "Bearer " + burner_token_);

  active_loader_ = network::SimpleURLLoader::Create(
      std::move(request), kFlurryBurnerTrafficAnnotation);
  active_loader_->SetTimeoutDuration(base::Seconds(10));
  active_loader_->DownloadToString(
      partition->GetURLLoaderFactoryForBrowserProcess().get(),
      base::BindOnce(&FlurryTabHelper::OnMailTmMessageDetailResponse,
                     weak_factory_.GetWeakPtr(), next_id,
                     std::move(pending_ids)),
      kMaxBurnerResponseBytes);
}

void FlurryTabHelper::OnMailTmMessageDetailResponse(
    const std::string& id,
    std::vector<std::string> remaining_ids,
    std::optional<std::string> body) {
  active_loader_.reset();
  if (body) {
    if (auto dict = base::JSONReader::ReadDict(
            *body, base::JSON_PARSE_CHROMIUM_EXTENSIONS)) {
      auto it = cached_messages_.find(id);
      if (it != cached_messages_.end()) {
        if (const std::string* text = dict->FindString("text");
            text && !text->empty()) {
          it->second.text = *text;
        } else if (const base::ListValue* html_list = dict->FindList("html")) {
          std::string combined;
          for (const base::Value& piece : *html_list) {
            if (piece.is_string()) {
              combined += piece.GetString();
            }
          }
          if (!combined.empty()) {
            it->second.text = StripBasicHtmlTags(combined);
          }
        }
      }
    }
  }

  FetchNextMailTmMessageDetail(std::move(remaining_ids));
}

void FlurryTabHelper::FinishBurnerCreate(const base::DictValue& payload) {
  base::DictValue out = payload.Clone();
  if (!out.FindString("provider")) {
    out.Set("provider", burner_provider_id_);
  }
  if (!out.FindBool("polling")) {
    out.Set("polling", burner_supports_polling_);
  }
  if (pending_create_callback_) {
    std::optional<std::string> json = base::WriteJson(out);
    std::move(pending_create_callback_).Run(json.value_or("{}"));
    return;
  }
  SendBurnerCallback(out);
}

void FlurryTabHelper::StartExternalProviderCreate(
    const std::string& provider,
    const std::string& custom_domain,
    const std::string& api_token,
    const std::string& site_host) {
  auto finish_err = [this, &provider](const std::string& msg) {
    base::DictValue res;
    res.Set("cmd", "burner_create");
    res.Set("ok", false);
    res.Set("provider", provider);
    res.Set("polling", false);
    res.Set("error", msg);
    FinishBurnerCreate(res);
  };

  if (provider == "custom") {
    std::string domain = base::ToLowerASCII(custom_domain);
    base::TrimString(domain, " \t\r\n@", &domain);
    if (domain.empty() || domain.find('.') == std::string::npos) {
      finish_err("Set your custom domain in Privacy settings.");
      return;
    }
    std::string prefix;
    for (char c : site_host) {
      if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
        prefix.push_back(c);
      } else if (c >= 'A' && c <= 'Z') {
        prefix.push_back(static_cast<char>(c - 'A' + 'a'));
      }
      if (prefix.size() >= 10) {
        break;
      }
    }
    if (prefix.empty()) {
      prefix = "flurry";
    }
    burner_provider_ = BurnerProvider::kForwarding;
    burner_provider_id_ = "custom";
    burner_supports_polling_ = false;
    burner_email_ = prefix + "." + RandomAlphaNum(5) + "@" + domain;

    base::DictValue res;
    res.Set("cmd", "burner_create");
    res.Set("ok", true);
    res.Set("email", burner_email_);
    res.Set("provider", "custom");
    res.Set("polling", false);
    FinishBurnerCreate(res);
    return;
  }

  if (provider == "ddg" && api_token.empty()) {
    std::string fallback = std::string(
        base::TrimWhitespaceASCII(custom_domain, base::TRIM_ALL));
    if (!fallback.empty() && fallback.find('@') != std::string::npos) {
      burner_provider_ = BurnerProvider::kForwarding;
      burner_provider_id_ = "ddg";
      burner_supports_polling_ = false;
      burner_email_ = fallback;
      base::DictValue res;
      res.Set("cmd", "burner_create");
      res.Set("ok", true);
      res.Set("email", burner_email_);
      res.Set("provider", "ddg");
      res.Set("polling", false);
      FinishBurnerCreate(res);
      return;
    }
    finish_err("Add a DuckDuckGo token or @duck.com address in Privacy settings.");
    return;
  }

  if (api_token.empty()) {
    finish_err(provider == "addy"
                   ? "Add your Addy.io API key in Privacy settings."
                   : "Add your SimpleLogin API key in Privacy settings.");
    return;
  }

  auto* partition =
      web_contents()->GetBrowserContext()->GetDefaultStoragePartition();
  if (!partition) {
    finish_err("No network partition");
    return;
  }

  auto request = std::make_unique<network::ResourceRequest>();
  request->method = "POST";
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  request->headers.SetHeader("Accept", "application/json");
  request->headers.SetHeader(net::HttpRequestHeaders::kUserAgent,
                             kBurnerUserAgent);

  std::string body_str;
  std::string label;
  if (provider == "ddg") {
    request->url = GURL("https://quack.duckduckgo.com/api/email/addresses");
    request->headers.SetHeader("Authorization", "Bearer " + api_token);
    body_str = "{}";
    label = "DuckDuckGo";
  } else if (provider == "addy") {
    request->url = GURL("https://app.addy.io/api/v1/aliases");
    request->headers.SetHeader("Authorization", "Bearer " + api_token);
    base::DictValue body;
    std::string domain = std::string(
        base::TrimWhitespaceASCII(custom_domain, base::TRIM_ALL));
    body.Set("domain", domain.empty() ? "anonaddy.me" : domain);
    body.Set("description",
             site_host.empty() ? "Flurry alias" : "Flurry: " + site_host);
    body_str = base::WriteJson(body).value_or("{}");
    label = "Addy.io";
  } else {
    std::string sl_url = "https://app.simplelogin.io/api/alias/random/new";
    if (!site_host.empty()) {
      sl_url += "?hostname=" + site_host;
    }
    request->url = GURL(sl_url);
    request->headers.SetHeader("Authentication", api_token);
    body_str = "{\"mode\":\"uuid\"}";
    label = "SimpleLogin";
  }

  active_loader_ = network::SimpleURLLoader::Create(
      std::move(request), kFlurryBurnerTrafficAnnotation);
  active_loader_->AttachStringForUpload(body_str, "application/json");
  active_loader_->SetTimeoutDuration(base::Seconds(8));
  active_loader_->DownloadToString(
      partition->GetURLLoaderFactoryForBrowserProcess().get(),
      base::BindOnce(&FlurryTabHelper::OnExternalAliasResponse,
                     weak_factory_.GetWeakPtr(), provider, label),
      kMaxBurnerResponseBytes);
}

void FlurryTabHelper::OnExternalAliasResponse(
    const std::string& provider,
    const std::string& provider_label,
    std::optional<std::string> body) {
  active_loader_.reset();
  std::string email;
  if (body) {
    if (auto dict = base::JSONReader::ReadDict(
            *body, base::JSON_PARSE_CHROMIUM_EXTENSIONS)) {
      if (provider == "ddg") {
        if (const std::string* addr = dict->FindString("address")) {
          email = addr->find('@') != std::string::npos ? *addr
                                                       : (*addr + "@duck.com");
        }
      } else if (provider == "addy") {
        if (const base::DictValue* data = dict->FindDict("data")) {
          if (const std::string* em = data->FindString("email")) {
            email = *em;
          }
        }
      } else if (provider == "simplelogin") {
        if (const std::string* alias = dict->FindString("alias")) {
          email = *alias;
        }
      }
    }
  }

  base::DictValue res;
  res.Set("cmd", "burner_create");
  res.Set("provider", provider);
  res.Set("polling", false);
  if (!email.empty()) {
    burner_provider_ = BurnerProvider::kForwarding;
    burner_provider_id_ = provider;
    burner_supports_polling_ = false;
    burner_email_ = email;
    res.Set("ok", true);
    res.Set("email", email);
  } else {
    res.Set("ok", false);
    res.Set("error", provider_label + " request failed — check API key in Settings.");
  }
  FinishBurnerCreate(res);
}

base::DictValue FlurryTabHelper::BuildBurnerMessagesDict() const {
  base::DictValue res;
  res.Set("cmd", "burner_poll");
  res.Set("ok", true);

  base::ListValue messages_list;
  for (const std::string& id : ordered_msg_ids_) {
    auto it = cached_messages_.find(id);
    if (it == cached_messages_.end()) {
      continue;
    }
    base::DictValue item;
    item.Set("id", it->second.id);
    item.Set("from", it->second.from);
    item.Set("subject", it->second.subject);
    item.Set("text", it->second.text);
    messages_list.Append(std::move(item));
  }
  res.Set("messages", std::move(messages_list));
  return res;
}

void FlurryTabHelper::PublishBurnerMessages() {
  base::DictValue res = BuildBurnerMessagesDict();
  if (pending_poll_callback_) {
    std::optional<std::string> json = base::WriteJson(res);
    std::move(pending_poll_callback_).Run(json.value_or("{}"));
    return;
  }
  SendBurnerCallback(res);
}

void FlurryTabHelper::SendBurnerCallback(const base::DictValue& payload) {
  content::RenderFrameHost* rfh =
      content::RenderFrameHost::FromID(last_burner_rfh_id_);
  if (!rfh || !rfh->IsRenderFrameLive()) {
    rfh = web_contents()->GetPrimaryMainFrame();
  }
  if (!rfh) {
    return;
  }
  std::optional<std::string> json = base::WriteJson(payload);
  if (!json) {
    return;
  }
  std::string js =
      "window.__flurryBurnerIpcCallback && window.__flurryBurnerIpcCallback(" +
      *json + ");";
  rfh->ExecuteJavaScriptInIsolatedWorld(base::UTF8ToUTF16(js), base::DoNothing(),
                                        ISOLATED_WORLD_ID_CHROME_INTERNAL);
}
