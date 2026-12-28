(() => {
  const MODAL_ID = 'flurry-upd-overlay';

  function removeModal() {
    const existing = document.getElementById(MODAL_ID);
    if (existing) {
      existing.remove();
    }
  }

  function showModal(version, currentVersion) {
    if (!version || document.getElementById(MODAL_ID)) {
      return;
    }

    const root = document.body || document.documentElement;
    if (!root) {
      return;
    }

    const overlay = document.createElement('div');
    overlay.id = MODAL_ID;
    overlay.setAttribute('role', 'dialog');
    overlay.setAttribute('aria-modal', 'true');
    overlay.setAttribute('aria-labelledby', 'flurry-upd-title');

    const card = document.createElement('div');
    card.className = 'flurry-upd-card';

    const header = document.createElement('div');
    header.className = 'flurry-upd-header';

    const dot = document.createElement('span');
    dot.className = 'flurry-upd-dot';
    dot.setAttribute('aria-hidden', 'true');

    const badge = document.createElement('span');
    badge.className = 'flurry-upd-badge';
    badge.textContent = `Flurry ${version}`;

    header.appendChild(dot);
    header.appendChild(badge);

    const title = document.createElement('h2');
    title.id = 'flurry-upd-title';
    title.className = 'flurry-upd-title';
    title.textContent = 'Flurry got even better!';

    const desc = document.createElement('p');
    desc.className = 'flurry-upd-desc';
    desc.textContent =
        `A newer release (${version}) is available. You are currently on ${currentVersion || '1.0.0'}.`;

    const checkLabel = document.createElement('label');
    checkLabel.className = 'flurry-upd-check';

    const checkbox = document.createElement('input');
    checkbox.type = 'checkbox';
    checkbox.className = 'flurry-upd-checkbox';

    const checkBoxVisual = document.createElement('span');
    checkBoxVisual.className = 'flurry-upd-checkbox-box';
    checkBoxVisual.setAttribute('aria-hidden', 'true');

    const checkText = document.createElement('span');
    checkText.className = 'flurry-upd-check-text';
    checkText.textContent = 'Do Not Show Again';

    checkLabel.appendChild(checkbox);
    checkLabel.appendChild(checkBoxVisual);
    checkLabel.appendChild(checkText);

    const actions = document.createElement('div');
    actions.className = 'flurry-upd-actions';

    const cancelBtn = document.createElement('button');
    cancelBtn.type = 'button';
    cancelBtn.className = 'flurry-upd-btn flurry-upd-btn-cancel';
    cancelBtn.textContent = 'Cancel';

    const installBtn = document.createElement('button');
    installBtn.type = 'button';
    installBtn.className = 'flurry-upd-btn flurry-upd-btn-install';
    installBtn.textContent = 'Install Update';

    actions.appendChild(cancelBtn);
    actions.appendChild(installBtn);

    card.appendChild(header);
    card.appendChild(title);
    card.appendChild(desc);
    card.appendChild(checkLabel);
    card.appendChild(actions);
    overlay.appendChild(card);

    cancelBtn.addEventListener('click', () => {
      const doNotShowAgain = checkbox.checked;
      removeModal();
      chrome.runtime.sendMessage({
        type: 'DISMISS_UPDATE',
        version,
        doNotShowAgain,
      }).catch(() => {});
    });

    installBtn.addEventListener('click', () => {
      const doNotShowAgain = checkbox.checked;
      removeModal();
      chrome.runtime.sendMessage({
        type: 'INSTALL_UPDATE',
        version,
        doNotShowAgain,
      }).catch(() => {});
    });

    root.appendChild(overlay);
  }

  function queryAndMaybeShow() {
    chrome.runtime.sendMessage({ type: 'GET_UPDATE_STATUS' })
        .then((res) => {
          if (res && res.shouldShow && res.version) {
            showModal(res.version, res.currentVersion);
          }
        })
        .catch(() => {});
  }

  chrome.runtime.onMessage.addListener((message) => {
    if (!message || typeof message.type !== 'string') {
      return;
    }
    if (message.type === 'SHOW_MODAL' && message.version) {
      showModal(message.version, message.currentVersion);
    } else if (message.type === 'HIDE_MODAL') {
      removeModal();
    }
  });

  document.addEventListener('visibilitychange', () => {
    if (!document.hidden && !document.getElementById(MODAL_ID)) {
      queryAndMaybeShow();
    }
  });

  queryAndMaybeShow();
})();
