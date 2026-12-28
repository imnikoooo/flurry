// Copyright 2026 The Flurry Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_DOWNLOAD_FLURRY_VIRUSTOTAL_HELPER_H_
#define CHROME_BROWSER_UI_VIEWS_DOWNLOAD_FLURRY_VIRUSTOTAL_HELPER_H_

class BrowserWindowInterface;
class Profile;

namespace download {
class DownloadItem;
}

namespace flurry {

// Returns true if |item| is a completed download whose local SHA-256 hash is
// available or can be computed from disk without uploading the file.
bool CanScanDownloadWithVirusTotal(const download::DownloadItem* item);

// Opens VirusTotal's hash-lookup page for |item|'s local SHA-256 digest in a
// new tab. On the first invocation for a profile, shows a legal disclaimer
// modal with a 7-second countdown before proceeding.
void ScanDownloadWithVirusTotal(Profile* profile,
                                BrowserWindowInterface* browser,
                                download::DownloadItem* item);

}  // namespace flurry

#endif  // CHROME_BROWSER_UI_VIEWS_DOWNLOAD_FLURRY_VIRUSTOTAL_HELPER_H_
