const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');
const { tempDir, makeFakeSteam } = require('./helpers');
const plugin = require('../core/plugin');
const { loadBundledPlugin } = require('../core/bundle');
const { createFlow } = require('../core/flow');
const { loadConfig, saveConfig } = require('../core/config');

const sha = (text) => crypto.createHash('sha256').update(text).digest('hex');

// What "pnpm run bundle" leaves in bundled/: the DLL and a manifest that names its SHA-256.
function bundle(bundledDir, tag, dllText, extra = {}) {
  fs.writeFileSync(path.join(bundledDir, 'server.dll'), dllText);
  fs.writeFileSync(path.join(bundledDir, 'manifest.json'), JSON.stringify({ schema: 1, tag, file: 'server.dll', sha256: sha(dllText), builtAt: '2026-12-07T06:00:00Z', ...extra }));
}

test('bundle: the plugin is used only when it matches its manifest', () => {
  const dir = tempDir();
  assert.throws(() => loadBundledPlugin(dir), { code: 'PLUGIN_UNAVAILABLE' });

  fs.writeFileSync(path.join(dir, 'server.dll'), 'dll-a');
  assert.throws(() => loadBundledPlugin(dir), { code: 'PLUGIN_UNAVAILABLE' }, 'a DLL without its manifest is not used');

  bundle(dir, 'plugin-a', 'dll-a');
  assert.equal(loadBundledPlugin(dir).tag, 'plugin-a');

  fs.writeFileSync(path.join(dir, 'server.dll'), 'swapped');
  assert.throws(() => loadBundledPlugin(dir), { code: 'HASH_MISMATCH' });
});

function setup({ deps = {}, config = {}, bundled = 'dll-a', gameRunning = false, steamRunning = true } = {}) {
  const root = tempDir();
  const cs2 = makeFakeSteam(root);
  const userDataDir = tempDir();
  const bundledDir = tempDir();
  if (bundled) bundle(bundledDir, 'plugin-a', bundled);
  saveConfig(userDataDir, { ...loadConfig(userDataDir), cs2Dir: cs2, accuracyLimit: 77, ...config });
  const demo = path.join(tempDir(), 'match.dem');
  fs.writeFileSync(demo, 'demo');

  const calls = { spawn: [], killed: [], monitors: [] };
  const state = { gameRunning, steamRunning };
  const flow = createFlow({
    userDataDir,
    bundledDir,
    deps: {
      isProcessRunning: async (name) => (name === 'steam.exe' ? state.steamRunning : state.gameRunning),
      killProcess: async (name) => { calls.killed.push(name); state.gameRunning = false; return true; },
      spawnGame: async (exe, args) => { calls.spawn.push({ exe, args }); return 1234; },
      startHealthMonitor: (options) => { calls.monitors.push(options); },
      sleep: async () => {},
      ...deps,
    },
  });

  return { flow, cs2, demo, userDataDir, bundledDir, calls, state, paths: plugin.getPaths(cs2) };
}

test('launch with overlay: installs the bundled plugin, writes the config, starts CS2 with -insecure', async () => {
  const t = setup();
  const result = await t.flow.launchDemo({ demoPath: t.demo }, { onHealth() {} });

  assert.equal(result.launched, true);
  assert.equal(result.pluginTag, 'plugin-a');
  assert.equal(fs.readFileSync(t.paths.dll, 'utf8'), 'dll-a');
  assert.match(fs.readFileSync(t.paths.gameInfo, 'utf8'), /csgo\/csdm/);
  assert.match(fs.readFileSync(path.join(t.paths.cfgDir, 'overlaylauncher.cfg'), 'utf8'), /csdm_accuracy_limit 77/);
  assert.equal(t.calls.spawn[0].exe, t.paths.exe);
  assert.equal(t.calls.spawn[0].args[0], '-insecure');
  assert.ok(t.calls.spawn[0].args.includes(t.demo));
  assert.equal(t.flow.getConfig().installedTag, 'plugin-a');
  assert.equal(t.flow.getConfig().lastDemo, t.demo);
});

test('launch records whether the overlay worked and warns before repeating a failure', async () => {
  const t = setup();
  const seen = [];
  await t.flow.launchDemo({ demoPath: t.demo }, { onHealth: (r) => seen.push(r.status) });
  t.calls.monitors[0].onUpdate({ status: 'failed', problems: [{ severity: 'critical', line: 'Overlay: hooking Present failed' }], final: false });
  assert.deepEqual(seen, ['failed']);
  assert.deepEqual(t.flow.getConfig().history['1.41.9.6'], { tag: 'plugin-a', result: 'failed' });

  const again = await t.flow.launchDemo({ demoPath: t.demo });
  assert.equal(again.needsConfirm, true);
  assert.equal(t.calls.spawn.length, 1, 'nothing was started while waiting for the user');
  assert.equal((await t.flow.launchDemo({ demoPath: t.demo, force: true })).launched, true);

  // A launcher built with a newer plugin gets a fresh chance.
  bundle(t.bundledDir, 'plugin-b', 'dll-b', { builtAt: '2026-12-09T06:00:00Z' });
  assert.equal((await t.flow.launchDemo({ demoPath: t.demo })).pluginTag, 'plugin-b');
  t.calls.monitors[2].onUpdate({ status: 'ok', problems: [], final: false });
  assert.equal(t.flow.getConfig().history['1.41.9.6'].result, 'ok');
});

test('launch opens a demo with accents in its path from a copy in the game folder', async () => {
  const t = setup();
  const demo = path.join(tempDir(), 'démos', 'match.dem');
  fs.mkdirSync(path.dirname(demo));
  fs.writeFileSync(demo, 'demo');
  await t.flow.launchDemo({ demoPath: demo });

  assert.ok(t.calls.spawn[0].args.includes('replays/_overlay_launch.dem'));
  assert.equal(fs.readFileSync(path.join(t.cs2, 'game', 'csgo', 'replays', '_overlay_launch.dem'), 'utf8'), 'demo');
  assert.equal(t.flow.getConfig().lastDemo, demo, 'the launcher remembers the demo itself, not the copy');
});

test('launch warns about a known broken game version from the manifest', async () => {
  const t = setup({ bundled: null });
  bundle(t.bundledDir, 'plugin-a', 'dll-a', { brokenFromGame: '1.41.9.0', notice: 'Fix coming' });
  const result = await t.flow.launchDemo({ demoPath: t.demo });
  assert.equal(result.needsConfirm, true);
  assert.deepEqual(result.compat.messages[0], 'Fix coming');
  assert.equal(fs.existsSync(t.paths.dll), false, 'nothing is installed before the user decides');
});

test('launch without overlay puts the game back as it was', async () => {
  const t = setup();
  await t.flow.launchDemo({ demoPath: t.demo });
  assert.equal(plugin.isPluginInstalled(t.cs2), true);
  const result = await t.flow.launchDemo({ demoPath: t.demo, withOverlay: false });
  assert.equal(result.launched, true);
  assert.equal(plugin.isPluginInstalled(t.cs2), false);
  assert.equal(fs.readFileSync(t.paths.gameInfo, 'utf8').includes('csgo/csdm'), false);
  assert.equal(t.flow.getConfig().installedTag, null);
});

test('launch: Steam, running game, missing or damaged plugin and bad demo are handled with clear errors', async () => {
  let t = setup({ steamRunning: false });
  await assert.rejects(() => t.flow.launchDemo({ demoPath: t.demo }), { code: 'STEAM_NOT_RUNNING' });

  t = setup({ gameRunning: true });
  assert.deepEqual(await t.flow.launchDemo({ demoPath: t.demo }), { needsKill: true });
  assert.equal(t.calls.spawn.length, 0);
  assert.equal((await t.flow.launchDemo({ demoPath: t.demo, killGame: true })).launched, true);
  assert.deepEqual(t.calls.killed, ['cs2.exe']);

  t = setup({ bundled: null });
  await assert.rejects(() => t.flow.launchDemo({ demoPath: t.demo }), { code: 'PLUGIN_UNAVAILABLE' });
  assert.equal(fs.existsSync(t.paths.dll), false);

  t = setup();
  fs.writeFileSync(path.join(t.bundledDir, 'server.dll'), 'swapped');
  await assert.rejects(() => t.flow.launchDemo({ demoPath: t.demo }), { code: 'HASH_MISMATCH' });
  assert.equal(fs.existsSync(t.paths.dll), false, 'a DLL that fails its check is never installed');
  assert.equal(t.calls.spawn.length, 0);

  t = setup();
  await assert.rejects(() => t.flow.launchDemo({ demoPath: path.join(tempDir(), 'x.dem') }), { code: 'DEMO_NOT_FOUND' });

  t = setup({ config: { cs2Dir: path.join(tempDir(), 'missing') } });
  await assert.rejects(() => t.flow.launchDemo({ demoPath: t.demo }), { code: 'CS2_NOT_FOUND' });
});

test('state: reports the bundled plugin, or why it cannot be used', async () => {
  let t = setup();
  let state = await t.flow.getState();
  assert.equal(state.plugins.bundled.tag, 'plugin-a');
  assert.equal(state.plugins.error, null);

  t = setup({ bundled: null });
  state = await t.flow.getState();
  assert.equal(state.plugins.bundled, null);
  assert.equal(state.plugins.error.code, 'PLUGIN_UNAVAILABLE');
});

test('restore: removes the plugin and refuses while the game runs', async () => {
  const t = setup();
  await t.flow.launchDemo({ demoPath: t.demo });
  t.state.gameRunning = true;
  await assert.rejects(() => t.flow.restoreGame(), { code: 'GAME_RUNNING' });
  t.state.gameRunning = false;
  await t.flow.restoreGame();
  assert.equal(plugin.isPluginInstalled(t.cs2), false);
  assert.equal(t.flow.getConfig().installedTag, null);
  const state = await t.flow.getState();
  assert.equal(state.cs2.valid, true);
  assert.equal(state.game.patchVersion, '1.41.9.6');
});
