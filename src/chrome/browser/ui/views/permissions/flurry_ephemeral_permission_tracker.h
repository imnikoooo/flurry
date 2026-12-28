// Copyright 2026 The Flurry Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_PERMISSIONS_FLURRY_EPHEMERAL_PERMISSION_TRACKER_H_
#define CHROME_BROWSER_UI_VIEWS_PERMISSIONS_FLURRY_EPHEMERAL_PERMISSION_TRACKER_H_

#include <vector>

#include "components/content_settings/core/common/content_settings_types.h"
#include "components/sessions/core/session_id.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"
#include "url/gurl.h"

namespace content {
class WebContents;
}  // namespace content

// Tracks site permissions granted with "Allow until tab closed" per
// WebContents/tab ID and revokes them in HostContentSettingsMap when the tab
// closes.
class FlurryEphemeralPermissionTracker
    : public content::WebContentsUserData<FlurryEphemeralPermissionTracker>,
      public content::WebContentsObserver {
 public:
  ~FlurryEphemeralPermissionTracker() override;

  FlurryEphemeralPermissionTracker(const FlurryEphemeralPermissionTracker&) =
      delete;
  FlurryEphemeralPermissionTracker& operator=(
      const FlurryEphemeralPermissionTracker&) = delete;

  void TrackGrant(const GURL& requesting_origin,
                  const GURL& embedding_origin,
                  ContentSettingsType type);

  SessionID tab_id() const { return tab_id_; }

  // content::WebContentsObserver:
  void WebContentsDestroyed() override;

 private:
  explicit FlurryEphemeralPermissionTracker(content::WebContents* contents);
  friend class content::WebContentsUserData<FlurryEphemeralPermissionTracker>;

  struct EphemeralGrant {
    GURL requesting_origin;
    GURL embedding_origin;
    ContentSettingsType type;
    bool operator==(const EphemeralGrant& other) const = default;
  };

  SessionID tab_id_;
  std::vector<EphemeralGrant> grants_;

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

#endif  // CHROME_BROWSER_UI_VIEWS_PERMISSIONS_FLURRY_EPHEMERAL_PERMISSION_TRACKER_H_
