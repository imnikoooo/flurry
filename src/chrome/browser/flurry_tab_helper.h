// Copyright 2026 The Flurry Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_FLURRY_TAB_HELPER_H_
#define CHROME_BROWSER_FLURRY_TAB_HELPER_H_

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/callback_list.h"
#include "base/functional/callback.h"
#include "base/memory/weak_ptr.h"
#include "base/values.h"
#include "chrome/common/flurry_page_bridge.mojom.h"
#include "content/public/browser/global_routing_id.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "mojo/public/cpp/bindings/receiver_set.h"
#include "third_party/blink/public/mojom/devtools/console_message.mojom-shared.h"

namespace content {
class NavigationThrottleRegistry;
class RenderFrameHost;
class WebContents;
}  // namespace content

namespace network {
class SimpleURLLoader;
}  // namespace network

// Per-tab coordinator for Flurry features:
// 1. Safe Edit Mode (navigation lock, shortcut lock, indicator badge state)
// 2. Inline Burner Email (multi-provider / temp-mail.io / guerrillamail / mail.tm)
class FlurryTabHelper : public content::WebContentsUserData<FlurryTabHelper>,
                        public content::WebContentsObserver,
                        public flurry::mojom::FlurryPageBridge {
 public:
  ~FlurryTabHelper() override;

  FlurryTabHelper(const FlurryTabHelper&) = delete;
  FlurryTabHelper& operator=(const FlurryTabHelper&) = delete;

  static void BindFlurryPageBridge(
      content::RenderFrameHost* render_frame_host,
      mojo::PendingReceiver<flurry::mojom::FlurryPageBridge> receiver);

  static bool IsSafeEditActive(content::WebContents* contents);
  static void ToggleSafeEdit(content::WebContents* contents,
                             std::string_view shortcut);
  static void SetSafeEditActive(content::WebContents* contents,
                                bool active,
                                std::string_view shortcut);
  static void MaybeCreateNavigationThrottle(
      content::NavigationThrottleRegistry& registry);

  bool safe_edit_active() const { return safe_edit_active_; }

  base::CallbackListSubscription RegisterStateChangedCallback(
      base::RepeatingClosure callback);

  // content::WebContentsObserver:
  void PrimaryPageChanged(content::Page& page) override;
  void DOMContentLoaded(content::RenderFrameHost* render_frame_host) override;
  void DidFinishLoad(content::RenderFrameHost* render_frame_host,
                     const GURL& validated_url) override;
  void OnDidAddMessageToConsole(
      content::RenderFrameHost* source_frame,
      blink::mojom::ConsoleMessageLevel log_level,
      const std::u16string& message,
      int32_t line_no,
      const std::u16string& source_id,
      const std::optional<std::u16string>& untrusted_stack_trace) override;

 private:
  explicit FlurryTabHelper(content::WebContents* contents);
  friend class content::WebContentsUserData<FlurryTabHelper>;

  enum class BurnerProvider {
    kNone,
    kTempMailIo,
    kGuerrillaMail,
    kMailTm,
    kForwarding
  };

  struct BurnerMessage {
    std::string id;
    std::string from;
    std::string subject;
    std::string text;
  };

  void ToggleSafeEditInternal(std::string_view shortcut);
  void SetSafeEditInternal(bool active, std::string_view shortcut);
  // flurry::mojom::FlurryPageBridge:
  void SendMessage(const std::string& json_payload,
                   SendMessageCallback callback) override;

  void AddBridgeReceiver(
      content::RenderFrameHost* render_frame_host,
      mojo::PendingReceiver<flurry::mojom::FlurryPageBridge> receiver);
  void HandleBridgeDict(content::RenderFrameHost* source_frame,
                        const base::DictValue& dict,
                        SendMessageCallback callback);

  void InjectPageScriptsForFrame(content::RenderFrameHost* render_frame_host,
                                 const GURL& frame_url);
  void NotifyStateChanged();
  void RegenerateIpcToken();

  void FinishBurnerCreate(const base::DictValue& payload);
  base::DictValue BuildBurnerMessagesDict() const;

  void StartBurnerCreate(const std::string& site_host);
  void StartExternalProviderCreate(const std::string& provider,
                                   const std::string& custom_domain,
                                   const std::string& api_token,
                                   const std::string& site_host);
  void OnExternalAliasResponse(const std::string& provider,
                               const std::string& provider_label,
                               std::optional<std::string> body);
  void OnTempMailIoResponse(std::optional<std::string> body);
  void StartGuerrillaMailCreate();
  void OnGuerrillaMailCreateResponse(std::optional<std::string> body);
  void StartMailTmDomainsFetch();
  void OnMailTmDomainsResponse(std::optional<std::string> body);
  void StartMailTmAccountCreate(const std::string& email,
                                const std::string& password);
  void OnMailTmAccountCreated(const std::string& email,
                              const std::string& password,
                              std::optional<std::string> body);
  void StartMailTmTokenFetch(const std::string& email,
                             const std::string& password);
  void OnMailTmTokenResponse(const std::string& email,
                             const std::string& password,
                             std::optional<std::string> body);

  void StartBurnerPoll();
  void OnTempMailIoPollResponse(std::optional<std::string> body);
  void OnGuerrillaMailPollResponse(std::optional<std::string> body);
  void OnMailTmPollResponse(std::optional<std::string> body);
  void FetchNextMailTmMessageDetail(std::vector<std::string> pending_ids);
  void OnMailTmMessageDetailResponse(const std::string& id,
                                     std::vector<std::string> remaining_ids,
                                     std::optional<std::string> body);

  void SendBurnerCallback(const base::DictValue& payload);
  void PublishBurnerMessages();

  bool safe_edit_active_ = false;
  std::string ipc_token_;

  BurnerProvider burner_provider_ = BurnerProvider::kNone;
  std::string burner_provider_id_ = "builtin";
  bool burner_supports_polling_ = true;
  bool burner_popup_open_ = false;
  bool burner_opened_in_top_ = true;
  std::string burner_email_;
  std::string burner_token_;
  content::GlobalRenderFrameHostId last_burner_rfh_id_;
  std::vector<std::string> ordered_msg_ids_;
  std::map<std::string, BurnerMessage> cached_messages_;
  std::unique_ptr<network::SimpleURLLoader> active_loader_;

  base::RepeatingClosureList state_changed_callbacks_;
  mojo::ReceiverSet<flurry::mojom::FlurryPageBridge,
                    content::GlobalRenderFrameHostId>
      bridge_receivers_;
  SendMessageCallback pending_create_callback_;
  SendMessageCallback pending_poll_callback_;

  WEB_CONTENTS_USER_DATA_KEY_DECL();

  base::WeakPtrFactory<FlurryTabHelper> weak_factory_{this};
};

#endif  // CHROME_BROWSER_FLURRY_TAB_HELPER_H_
