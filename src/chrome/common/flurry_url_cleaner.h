// Copyright 2026 The Flurry Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_COMMON_FLURRY_URL_CLEANER_H_
#define CHROME_COMMON_FLURRY_URL_CLEANER_H_

class GURL;

namespace flurry {

// Strips known tracking parameters, unwraps click-tracker redirect URLs, and
// normalizes Amazon product paths by removing tracking/referral parameters.
// Invalid or non-HTTP(S) URLs are returned unchanged.
GURL CleanTrackingUrl(const GURL& url);

}  // namespace flurry

#endif  // CHROME_COMMON_FLURRY_URL_CLEANER_H_
