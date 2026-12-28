const CURRENT_VERSION = '1.2.1';
const VERSION_URL =
    'https://raw.githubusercontent.com/imnikoooo/Flurry-upd/main/version.txt';
const RELEASE_URL = 'https://github.com/imnikoooo/Flurry-upd/releases/latest';
const DISMISSED_VERSION_KEY = 'flurryUpdaterDismissedVersion';
const SESSION_CANCELLED_KEY = 'flurryUpdaterSessionCancelledVersion';

let checkPromise = null;
let latestAvailableVersion = null;
let notificationShownForVersion = null;
let sessionCancelledVersionMemory = null;

function parseVersionParts(versionStr) {
  const cleaned = String(versionStr || '').trim().replace(/^v/i, '');
  const match = cleaned.match(/^\d+(?:\.\d+)*/);
  if (!match) {
    return null;
  }
  return match[0].split('.').map((n) => parseInt(n, 10) || 0);
}

function isNewerVersion(remoteStr, localStr) {
  const remote = parseVersionParts(remoteStr);
  const local = parseVersionParts(localStr);
  if (!remote || !local) {
    return false;
  }
  const len = Math.max(remote.length, local.length);
  for (let i = 0; i < len; i++) {
    const r = remote[i] ?? 0;
    const l = local[i] ?? 0;
    if (r > l) return true;
    if (r < l) return false;
  }
  return false;
}

async function getSessionCancelledVersion() {
  if (sessionCancelledVersionMemory) {
    return sessionCancelledVersionMemory;
  }
  try {
    const data = await chrome.storage.session.get(SESSION_CANCELLED_KEY);
    return data[SESSION_CANCELLED_KEY] || null;
  } catch {
    return null;
  }
}

async function setSessionCancelledVersion(version) {
  sessionCancelledVersionMemory = version;
  try {
    await chrome.storage.session.set({ [SESSION_CANCELLED_KEY]: version });
  } catch {
    // Fallback to in-memory variable if session storage is unavailable.
  }
}

async function shouldPromptForVersion(version) {
  if (!version || !isNewerVersion(version, CURRENT_VERSION)) {
    return false;
  }
  const sessionCancelled = await getSessionCancelledVersion();
  if (sessionCancelled === version) {
    return false;
  }
  const localData = await chrome.storage.local.get(DISMISSED_VERSION_KEY);
  if (localData[DISMISSED_VERSION_KEY] === version) {
    return false;
  }
  return true;
}

async function broadcastToTabs(message) {
  try {
    const tabs = await chrome.tabs.query({ url: ['http://*/*', 'https://*/*'] });
    for (const tab of tabs) {
      if (tab.id !== undefined) {
        chrome.tabs.sendMessage(tab.id, message).catch(() => {});
      }
    }
  } catch {
    // Ignore tab broadcast failures during startup/shutdown.
  }
}

async function performStartupUpdateCheck() {
  try {
    const response = await fetch(VERSION_URL, {
      method: 'GET',
      cache: 'no-store',
      credentials: 'omit',
    });
    if (!response.ok) {
      return null;
    }

    const rawText = (await response.text()).trim();
    const parts = parseVersionParts(rawText);
    if (!parts) {
      return null;
    }
    const normalizedVersion = parts.join('.');
    if (!isNewerVersion(normalizedVersion, CURRENT_VERSION)) {
      latestAvailableVersion = null;
      return null;
    }

    latestAvailableVersion = normalizedVersion;

    const allowed = await shouldPromptForVersion(normalizedVersion);
    if (!allowed) {
      return normalizedVersion;
    }

    if (notificationShownForVersion !== normalizedVersion) {
      notificationShownForVersion = normalizedVersion;
      chrome.notifications.create(`flurry-update-${normalizedVersion}`, {
        type: 'basic',
        iconUrl: 'icon128.png',
        title: 'Flurry got even better!',
        message: `Flurry ${normalizedVersion} is available. Click to install the update.`,
        priority: 1,
      });
    }

    await broadcastToTabs({
      type: 'SHOW_MODAL',
      version: normalizedVersion,
      currentVersion: CURRENT_VERSION,
    });

    return normalizedVersion;
  } catch {
    return null;
  }
}

function ensureStartupCheck() {
  if (!checkPromise) {
    checkPromise = performStartupUpdateCheck();
  }
  return checkPromise;
}

chrome.runtime.onStartup.addListener(() => {
  checkPromise = null;
  void ensureStartupCheck();
});

chrome.runtime.onInstalled.addListener(() => {
  void ensureStartupCheck();
});

chrome.notifications.onClicked.addListener((notificationId) => {
  if (!notificationId.startsWith('flurry-update-')) {
    return;
  }
  chrome.tabs.create({ url: RELEASE_URL });
  chrome.notifications.clear(notificationId);
});

chrome.runtime.onMessage.addListener((message, _sender, sendResponse) => {
  if (!message || typeof message.type !== 'string') {
    return false;
  }

  if (message.type === 'GET_UPDATE_STATUS') {
    (async () => {
      await ensureStartupCheck();
      const shouldShow = await shouldPromptForVersion(latestAvailableVersion);
      sendResponse({
        shouldShow,
        version: latestAvailableVersion || '',
        currentVersion: CURRENT_VERSION,
      });
    })();
    return true;
  }

  if (message.type === 'DISMISS_UPDATE') {
    (async () => {
      const version = message.version || latestAvailableVersion;
      if (version) {
        await setSessionCancelledVersion(version);
        if (message.doNotShowAgain) {
          await chrome.storage.local.set({ [DISMISSED_VERSION_KEY]: version });
        }
        chrome.notifications.clear(`flurry-update-${version}`);
      }
      await broadcastToTabs({ type: 'HIDE_MODAL' });
      sendResponse({ ok: true });
    })();
    return true;
  }

  if (message.type === 'INSTALL_UPDATE') {
    (async () => {
      const version = message.version || latestAvailableVersion;
      if (version) {
        await setSessionCancelledVersion(version);
        if (message.doNotShowAgain) {
          await chrome.storage.local.set({ [DISMISSED_VERSION_KEY]: version });
        }
        chrome.notifications.clear(`flurry-update-${version}`);
      }
      await chrome.tabs.create({ url: RELEASE_URL });
      await broadcastToTabs({ type: 'HIDE_MODAL' });
      sendResponse({ ok: true });
    })();
    return true;
  }

  return false;
});

void ensureStartupCheck();
