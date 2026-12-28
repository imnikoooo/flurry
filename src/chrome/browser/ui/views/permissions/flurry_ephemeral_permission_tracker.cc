// Copyright 2026 The Flurry Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/views/permissions/flurry_ephemeral_permission_tracker.h"

#include <algorithm>

#include "chrome/browser/content_settings/host_content_settings_map_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "components/content_settings/core/browser/host_content_settings_map.h"
#include "components/content_settings/core/common/content_settings.h"
#include "components/sessions/content/session_tab_helper.h"
#include "content/public/browser/web_contents.h"

WEB_CONTENTS_USER_DATA_KEY_IMPL(FlurryEphemeralPermissionTracker);

FlurryEphemeralPermissionTracker::FlurryEphemeralPermissionTracker(
    content::WebContents* contents)
    : content::WebContentsUserData<FlurryEphemeralPermissionTracker>(*contents),
      content::WebContentsObserver(contents),
      tab_id_(sessions::SessionTabHelper::IdForTab(contents)) {}

FlurryEphemeralPermissionTracker::~FlurryEphemeralPermissionTracker() = default;

void FlurryEphemeralPermissionTracker::TrackGrant(
    const GURL& requesting_origin,
    const GURL& embedding_origin,
    ContentSettingsType type) {
  EphemeralGrant entry{requesting_origin, embedding_origin, type};
  if (std::ranges::contains(grants_, entry)) {
    return;
  }
  grants_.push_back(std::move(entry));
}

void FlurryEphemeralPermissionTracker::WebContentsDestroyed() {
  if (grants_.empty() || !web_contents()) {
    return;
  }

  Profile* profile =
      Profile::FromBrowserContext(web_contents()->GetBrowserContext());
  if (!profile) {
    return;
  }

  HostContentSettingsMap* settings_map =
      HostContentSettingsMapFactory::GetForProfile(profile);
  if (!settings_map) {
    return;
  }

  for (const EphemeralGrant& grant : grants_) {
    settings_map->SetContentSettingDefaultScope(
        grant.requesting_origin, grant.embedding_origin, grant.type,
        CONTENT_SETTING_DEFAULT);
  }
  grants_.clear();
}
