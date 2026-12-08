(function () {
  const $ = (id) => document.getElementById(id);
  const api = window.launcher;
  const VM = window.ViewModel;

  let state = null;
  let weapons = [];
  let screenSize = { width: 1920, height: 1080 };
  let demoPath = '';

  // Every call returns { ok, value } or { ok: false, error }, turned back into an exception here.
  async function call(promise) {
    const result = await promise;
    if (!result.ok) throw Object.assign(new Error(result.error.message), { code: result.error.code });

    return result.value;
  }

  function el(tag, className, text) {
    const node = document.createElement(tag);
    if (className) node.className = className;
    if (text !== undefined) node.textContent = text;

    return node;
  }

  function showBanner(tone, message, actions = []) {
    const banner = $('banner');
    banner.className = `banner ${tone}`;
    banner.replaceChildren(el('div', '', message));
    if (actions.length > 0) {
      const row = el('div', 'actions');
      for (const action of actions) {
        const button = el('button', action.primary ? 'primary small' : 'small', action.label);
        button.addEventListener('click', () => {
          hideBanner();
          if (action.run) action.run();
        });
        row.append(button);
      }
      banner.append(row);
    }
  }

  function hideBanner() {
    $('banner').className = 'banner hidden';
  }

  function renderChips() {
    $('chips').replaceChildren(...VM.chipsFromState(state).map((chip) => el('span', `chip ${chip.tone}`, chip.label)));
  }

  function renderPlugin() {
    $('pluginText').textContent = VM.pluginText(state.plugins).text;
  }

  function renderWeaponSelect() {
    const select = $('weapon');
    select.replaceChildren(new Option('Custom', ''));
    for (const weapon of weapons) select.append(new Option(`${weapon.name} (${weapon.limit})`, String(weapon.limit)));
    syncWeaponToLimit();
  }

  function syncWeaponToLimit() {
    const match = weapons.find((weapon) => weapon.limit === Number($('limit').value));
    $('weapon').value = match ? String(match.limit) : '';
  }

  function verticalRangeText(degrees) {
    return `${degrees} degrees from the centre to the top or bottom`;
  }

  function horizontalRangeText(degrees) {
    return `${degrees} degrees from the centre to a side, ${Number(degrees) * 2} from left to right`;
  }

  function renderSettings() {
    const c = state.config;
    $('graphOn').checked = c.accuracyGraph;
    $('limit').value = c.accuracyLimit;
    $('smoothing').value = c.accuracySmoothing;
    $('smoothingValue').textContent = `${c.accuracySmoothing} ticks`;
    $('mouseOn').checked = c.mouseGraph;
    $('mouseRange').value = c.mouseGraphRange;
    $('mouseRangeValue').textContent = verticalRangeText(c.mouseGraphRange);
    $('mouseRangeX').value = c.mouseGraphRangeX;
    $('mouseRangeXValue').textContent = horizontalRangeText(c.mouseGraphRangeX);
    $('voicePickerOn').checked = c.voicePicker;
    $('displayMode').value = c.displayMode;
    $('width').value = c.width;
    $('height').value = c.height;
    $('cs2Dir').value = c.cs2Dir;
    $('cs2Dir').placeholder = state.cs2.dir || 'Detected automatically';
    $('extra').value = c.extraCommands;
    renderWeaponSelect();
  }

  function renderDemo() {
    if (!demoPath) {
      $('demoName').textContent = 'Drop a .dem file here';
      $('demoPath').textContent = 'or click to browse';
      return;
    }
    $('demoName').textContent = demoPath.split(/[\\/]/).pop();
    $('demoPath').textContent = demoPath;
  }

  function renderHealth(result) {
    const summary = VM.healthSummary(result);
    $('health').className = `health ${summary.tone}`;
    $('healthTitle').textContent = summary.title;
    $('healthLines').replaceChildren(...summary.lines.slice(0, 6).map((line) => el('li', '', line)));
  }

  function setBusy(busy) {
    for (const id of ['launch', 'launchPlain']) $(id).disabled = busy;
  }

  async function save(patch) {
    try {
      state.config = await call(api.setConfig(patch));
    } catch (error) {
      showBanner('bad', error.message);
    }
  }

  async function refreshState() {
    state = (await call(api.init())).state;
    renderChips();
    renderPlugin();
  }

  // options accumulates the user's answers across the "close CS2" and "try anyway" questions.
  async function launch(withOverlay, options = {}) {
    if (!demoPath) {
      showBanner('warn', 'Choose a demo first.');
      return;
    }
    hideBanner();
    setBusy(true);
    try {
      const result = await call(api.launch({ demoPath, withOverlay, ...options }));
      if (result.needsKill) {
        showBanner('warn', 'CS2 is already running. It has to be closed to load the overlay.', [
          { label: 'Close CS2 and launch', primary: true, run: () => launch(withOverlay, { ...options, killGame: true }) },
          { label: 'Cancel' },
        ]);
      } else if (result.needsConfirm) {
        showBanner('warn', result.compat.messages.join(' ') || 'The overlay may not work with this CS2 version.', [
          { label: 'Launch without overlay', primary: true, run: () => launch(false, options) },
          { label: 'Try the overlay anyway', run: () => launch(true, { ...options, force: true }) },
        ]);
      } else if (withOverlay) {
        renderHealth(null);
        showBanner('ok', `CS2 is starting with the overlay (plugin ${VM.tagLabel(result.pluginTag)}).`);
      } else {
        showBanner('ok', 'CS2 is starting without the overlay.');
      }
      await refreshState();
    } catch (error) {
      showBanner('bad', error.message);
    } finally {
      setBusy(false);
    }
  }

  async function chooseDemo() {
    const picked = await call(api.pickDemo());
    if (picked) {
      demoPath = picked;
      await save({ lastDemo: picked });
      renderDemo();
    }
  }

  function debounce(fn, delay = 350) {
    let timer = null;

    return (...args) => {
      clearTimeout(timer);
      timer = setTimeout(() => fn(...args), delay);
    };
  }

  function bind() {
    const drop = $('drop');
    drop.addEventListener('click', () => chooseDemo().catch((e) => showBanner('bad', e.message)));
    drop.addEventListener('keydown', (event) => {
      if (event.key === 'Enter' || event.key === ' ') {
        event.preventDefault();
        chooseDemo().catch((e) => showBanner('bad', e.message));
      }
    });
    drop.addEventListener('dragover', (event) => {
      event.preventDefault();
      drop.classList.add('over');
    });
    drop.addEventListener('dragleave', () => drop.classList.remove('over'));
    drop.addEventListener('drop', async (event) => {
      event.preventDefault();
      drop.classList.remove('over');
      const file = event.dataTransfer.files[0];
      if (!file) return;
      const filePath = api.pathForFile(file);
      if (!filePath.toLowerCase().endsWith('.dem')) {
        showBanner('warn', 'That file is not a .dem demo.');
        return;
      }
      demoPath = filePath;
      await save({ lastDemo: filePath });
      renderDemo();
    });

    $('launch').addEventListener('click', () => launch(true));
    $('launchPlain').addEventListener('click', () => launch(false));
    $('openLog').addEventListener('click', () => call(api.openLogFolder()).catch((e) => showBanner('bad', e.message)));

    $('graphOn').addEventListener('change', (e) => save({ accuracyGraph: e.target.checked }));
    $('weapon').addEventListener('change', (e) => {
      if (!e.target.value) return;
      $('limit').value = e.target.value;
      save({ accuracyLimit: Number(e.target.value) });
    });
    $('limit').addEventListener('input', debounce((e) => {
      syncWeaponToLimit();
      save({ accuracyLimit: Number(e.target.value) });
    }));
    $('smoothing').addEventListener('input', (e) => {
      $('smoothingValue').textContent = `${e.target.value} ticks`;
      save({ accuracySmoothing: Number(e.target.value) });
    });
    $('mouseOn').addEventListener('change', (e) => save({ mouseGraph: e.target.checked }));
    $('mouseRange').addEventListener('input', (e) => {
      $('mouseRangeValue').textContent = verticalRangeText(e.target.value);
      save({ mouseGraphRange: Number(e.target.value) });
    });
    $('mouseRangeX').addEventListener('input', (e) => {
      $('mouseRangeXValue').textContent = horizontalRangeText(e.target.value);
      save({ mouseGraphRangeX: Number(e.target.value) });
    });
    $('voicePickerOn').addEventListener('change', (e) => save({ voicePicker: e.target.checked }));

    $('displayMode').addEventListener('change', (e) => save({ displayMode: e.target.value }));
    $('width').addEventListener('input', debounce((e) => save({ width: Number(e.target.value) })));
    $('height').addEventListener('input', debounce((e) => save({ height: Number(e.target.value) })));
    $('matchScreen').addEventListener('click', () => {
      $('width').value = screenSize.width;
      $('height').value = screenSize.height;
      save({ width: screenSize.width, height: screenSize.height });
    });

    $('cs2Dir').addEventListener('input', debounce(async (e) => {
      await save({ cs2Dir: e.target.value.trim() });
      await refreshState();
    }));
    $('pickCs2').addEventListener('click', async () => {
      const picked = await call(api.pickCs2()).catch((e) => showBanner('bad', e.message));
      if (!picked) return;
      $('cs2Dir').value = picked;
      await save({ cs2Dir: picked });
      await refreshState();
    });
    $('extra').addEventListener('input', debounce((e) => save({ extraCommands: e.target.value })));
    $('restore').addEventListener('click', async () => {
      try {
        await call(api.restore());
        await refreshState();
        showBanner('ok', 'The plugin was removed. CS2 is back as it was.');
      } catch (error) {
        showBanner('bad', error.message);
      }
    });

    api.onHealth(renderHealth);
  }

  async function start() {
    bind();
    const init = await call(api.init());
    state = init.state;
    weapons = init.weapons;
    screenSize = init.screen;
    $('version').textContent = `v${init.version}`;
    demoPath = state.config.lastDemo || '';
    renderChips();
    renderSettings();
    renderDemo();
    renderPlugin();
    if (state.platform !== 'win32') showBanner('warn', 'CS2 plugins work on Windows only in this version.');
  }

  start().catch((error) => showBanner('bad', error.message));
})();
