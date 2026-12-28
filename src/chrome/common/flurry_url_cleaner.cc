// Copyright 2026 The Flurry Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/common/flurry_url_cleaner.h"

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/containers/fixed_flat_set.h"
#include "base/strings/escape.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "url/gurl.h"
#include "url/url_constants.h"

namespace flurry {
namespace {

constexpr auto kRedirectParamKeys = base::MakeFixedFlatSet<std::string_view>({
    "u",
    "url",
    "target",
    "redirect",
    "dest",
});

constexpr auto kTrackingParamKeys = base::MakeFixedFlatSet<std::string_view>({
    "fbclid",
    "gclid",
    "gbraid",
    "wbraid",
    "msclkid",
    "mc_cid",
    "mc_eid",
    "igshid",
    "si",
    "yclid",
    "ymclid",
    "_hsenc",
    "_hsmi",
    "mkt_tok",
    "ref_src",
    "ref_url",
});

constexpr auto kAmazonTrackingParamKeys =
    base::MakeFixedFlatSet<std::string_view>({
        "ref",
        "tag",
        "linkcode",
        "psc",
        "content-id",
        "crid",
        "sprefix",
        "dib",
        "dib_tag",
    });

std::string DecodeQueryComponent(std::string_view input) {
  return base::UnescapeURLComponent(
      input,
      base::UnescapeRule::SPACES |
          base::UnescapeRule::PATH_SEPARATORS |
          base::UnescapeRule::URL_SPECIAL_CHARS_EXCEPT_PATH_SEPARATORS);
}

std::string DecodeRedirectTarget(std::string_view raw_value) {
  std::string decoded = DecodeQueryComponent(raw_value);
  if (base::StartsWith(decoded, "http%3A", base::CompareCase::INSENSITIVE_ASCII) ||
      base::StartsWith(decoded, "https%3A",
                       base::CompareCase::INSENSITIVE_ASCII)) {
    decoded = DecodeQueryComponent(decoded);
  }
  return decoded;
}

bool IsAmazonHost(std::string_view host) {
  std::vector<std::string_view> labels = base::SplitStringPiece(
      host, ".", base::KEEP_WHITESPACE, base::SPLIT_WANT_NONEMPTY);
  if (labels.size() < 2) {
    return false;
  }
  for (size_t i = 0; i + 1 < labels.size(); ++i) {
    if (base::EqualsCaseInsensitiveASCII(labels[i], "amazon")) {
      return true;
    }
  }
  return false;
}

bool ExtractAmazonCleanProductPath(std::string_view path,
                                   std::string* out_clean_path) {
  for (std::string_view prefix : {"/dp/", "/gp/product/"}) {
    size_t pos = path.find(prefix);
    if (pos == std::string_view::npos) {
      continue;
    }
    size_t asin_start = pos + prefix.size();
    size_t asin_end = path.find('/', asin_start);
    std::string_view asin = (asin_end == std::string_view::npos)
                                ? path.substr(asin_start)
                                : path.substr(asin_start, asin_end - asin_start);
    if (asin.empty()) {
      continue;
    }
    *out_clean_path = std::string(prefix) + std::string(asin);
    return true;
  }
  return false;
}

bool ShouldStripQueryParam(std::string_view lower_key, bool is_amazon_product) {
  if (base::StartsWith(lower_key, "utm_")) {
    return true;
  }
  if (kTrackingParamKeys.contains(lower_key)) {
    return true;
  }
  if (is_amazon_product) {
    if (kAmazonTrackingParamKeys.contains(lower_key) ||
        base::StartsWith(lower_key, "pd_rd_") ||
        base::StartsWith(lower_key, "pf_rd_")) {
      return true;
    }
  }
  return false;
}

}  // namespace

GURL CleanTrackingUrl(const GURL& url) {
  if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS()) {
    return url;
  }

  GURL current = url;

  // Unwrap obvious click-tracker redirect wrappers (?u=, ?url=, ?target=,
  // ?redirect=, ?dest=) when they contain a valid http/https URL.
  for (int hop = 0; hop < 4 && current.has_query(); ++hop) {
    bool unwrapped = false;
    std::vector<std::string_view> parts = base::SplitStringPiece(
        current.query(), "&", base::KEEP_WHITESPACE, base::SPLIT_WANT_NONEMPTY);
    for (std::string_view part : parts) {
      size_t eq = part.find('=');
      if (eq == std::string_view::npos) {
        continue;
      }
      std::string lower_key =
          base::ToLowerASCII(DecodeQueryComponent(part.substr(0, eq)));
      if (!kRedirectParamKeys.contains(lower_key)) {
        continue;
      }
      GURL candidate(DecodeRedirectTarget(part.substr(eq + 1)));
      if (candidate.is_valid() && candidate.SchemeIsHTTPOrHTTPS() &&
          !candidate.host().empty()) {
        current = std::move(candidate);
        unwrapped = true;
        break;
      }
    }
    if (!unwrapped) {
      break;
    }
  }

  bool is_amazon_product = false;
  std::string clean_amazon_path;
  if (IsAmazonHost(current.host()) &&
      ExtractAmazonCleanProductPath(current.path(), &clean_amazon_path)) {
    is_amazon_product = true;
  }

  bool query_changed = false;
  std::string cleaned_query;
  if (current.has_query()) {
    if (is_amazon_product) {
      // On amazon.* product URLs (/dp/<ASIN> or /gp/product/<ASIN>), drop the
      // entire query string (keywords, qid, sr, th, etc.).
      query_changed = true;
    } else {
      std::vector<std::string_view> parts =
          base::SplitStringPiece(current.query(), "&", base::KEEP_WHITESPACE,
                                 base::SPLIT_WANT_NONEMPTY);
      std::vector<std::string_view> kept_parts;
      kept_parts.reserve(parts.size());
      for (std::string_view part : parts) {
        size_t eq = part.find('=');
        std::string_view raw_key =
            (eq == std::string_view::npos) ? part : part.substr(0, eq);
        std::string lower_key =
            base::ToLowerASCII(DecodeQueryComponent(raw_key));
        if (ShouldStripQueryParam(lower_key, /*is_amazon_product=*/false)) {
          query_changed = true;
        } else {
          kept_parts.push_back(part);
        }
      }
      if (query_changed) {
        cleaned_query = base::JoinString(kept_parts, "&");
      }
    }
  }

  bool path_changed =
      is_amazon_product && clean_amazon_path != current.path();

  if (!query_changed && !path_changed) {
    return current;
  }

  GURL::Replacements replacements;
  if (path_changed) {
    replacements.SetPathStr(clean_amazon_path);
  }
  if (query_changed) {
    if (cleaned_query.empty()) {
      replacements.ClearQuery();
    } else {
      replacements.SetQueryStr(cleaned_query);
    }
  }
  return current.ReplaceComponents(replacements);
}

}  // namespace flurry
