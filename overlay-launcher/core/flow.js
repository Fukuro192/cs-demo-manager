const fs = require('node:fs');
const { loadConfig, saveConfig } = require('./config');
const steam = require('./steam');
const gameVersion = require('./gameversion');
const pluginFiles = require('./plugin');
const bundle = require('./bundle');
const launch = require('./launch');
const health = require('./health');
const { evaluateCompat } = require('./manifest');
const { LauncherError } = require('./errors');

const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

// Everything the interface does goes through here. Dependencies can be replaced, which is how the tests run without a
// game or Windows.
function createFlow({ userDataDir, bundledDir, deps = {} }) {
  const d = {
    detectCs2: steam.detectCs2,
    readGameVersion: gameVersion.readGameVersion,
    installPlugin: pluginFiles.installPlugin,
    uninstallPlugin: pluginFiles.uninstallPlugin,
    loadBundledPlugin: bundle.loadBundledPlugin,
    isProcessRunning: launch.isProcessRunning,
    killProcess: launch.killProcess,
    spawnGame: launch.spawnGame,
    startHealthMonitor: health.startHealthMonitor,
    sleep,
    ...deps,
  };

  function getConfig() {
    return loadConfig(userDataDir);
  }

  function setConfig(patch) {
    saveConfig(userDataDir, { ...loadConfig(userDataDir), ...patch });

    return getConfig();
  }

  // The plugin built into the launcher, or why it can't be used.
  function bundledPlugin() {
    try {
      const plugin = d.loadBundledPlugin(bundledDir);

      return { bundled: { tag: plugin.tag, builtAt: plugin.manifest.builtAt, upstreamRef: plugin.manifest.upstreamRef || null }, error: null };
    } catch (error) {
      return { bundled: null, error: { code: error.code || 'UNKNOWN', message: error.message } };
    }
  }

  async function getState() {
    const config = getConfig();
    const cs2 = await d.detectCs2({ override: config.cs2Dir || undefined });
    const game = cs2.valid ? d.readGameVersion(cs2.dir) : { patchVersion: null };

    return {
      platform: process.platform,
      config,
      cs2: { dir: cs2.dir, valid: cs2.valid, source: cs2.source, missing: cs2.missing || [] },
      steamRunning: await d.isProcessRunning('steam.exe'),
      gameRunning: await d.isProcessRunning('cs2.exe'),
      game: { patchVersion: game.patchVersion },
      plugins: bundledPlugin(),
    };
  }

  function rememberResult(gameVersionText, tag, result) {
    if (!gameVersionText) return;
    const config = loadConfig(userDataDir);
    config.history = { ...config.history, [gameVersionText]: { tag, result } };
    saveConfig(userDataDir, config);
  }

  async function launchDemo({ demoPath, withOverlay = true, force = false, killGame = false }, { onHealth } = {}) {
    launch.validateDemoPath(demoPath);

    const config = getConfig();
    const cs2 = await d.detectCs2({ override: config.cs2Dir || undefined });
    if (!cs2.valid) throw new LauncherError('CS2_NOT_FOUND', 'CS2 was not found. Pick its folder in the settings.', { missing: cs2.missing });
    if (!(await d.isProcessRunning('steam.exe'))) throw new LauncherError('STEAM_NOT_RUNNING', 'Start Steam first, then try again.');

    if (await d.isProcessRunning('cs2.exe')) {
      if (!killGame) return { needsKill: true };
      await d.killProcess('cs2.exe');
      await d.sleep(2000);
    }

    // Before anything is installed, so a demo that can't be copied leaves the game as it was.
    const playablePath = await launch.stageDemoIfNeeded(demoPath, cs2.dir);
    const game = d.readGameVersion(cs2.dir);
    const paths = pluginFiles.getPaths(cs2.dir);
    let plugin = null;
    let compat = { level: 'ok', messages: [] };

    if (withOverlay) {
      // Throws PLUGIN_UNAVAILABLE or HASH_MISMATCH: nothing is installed from a launcher without a valid plugin.
      plugin = d.loadBundledPlugin(bundledDir);
      compat = evaluateCompat({ manifest: plugin.manifest, gameVersion: game, history: config.history });
      if (compat.level === 'warn' && !force) return { needsConfirm: true, compat, tag: plugin.tag };

      d.installPlugin(cs2.dir, plugin.dll);
      launch.writeCfg(paths.cfgDir, config);
      setConfig({ installedTag: plugin.tag, lastDemo: demoPath });
    } else {
      d.uninstallPlugin(cs2.dir);
      setConfig({ installedTag: null, lastDemo: demoPath });
    }

    // A fresh log, so the health check only sees this launch.
    fs.rmSync(paths.log, { force: true });

    const args = launch.buildLaunchArgs({ demoPath: playablePath, displayMode: config.displayMode, width: config.width, height: config.height });
    await d.spawnGame(paths.exe, args);

    if (withOverlay) {
      let recorded = false;
      d.startHealthMonitor({
        logPath: paths.log,
        isGameRunning: () => d.isProcessRunning('cs2.exe'),
        onUpdate: (result) => {
          if (!recorded && (result.status === 'ok' || result.status === 'failed')) {
            recorded = true;
            rememberResult(game.patchVersion, plugin.tag, result.status === 'ok' ? 'ok' : 'failed');
          }
          if (onHealth) onHealth(result);
        },
      });
    }

    return { launched: true, pluginTag: plugin ? plugin.tag : null, compat, game: game.patchVersion, logPath: paths.log };
  }

  async function restoreGame() {
    const config = getConfig();
    const cs2 = await d.detectCs2({ override: config.cs2Dir || undefined });
    if (!cs2.valid) throw new LauncherError('CS2_NOT_FOUND', 'CS2 was not found.');
    if (await d.isProcessRunning('cs2.exe')) throw new LauncherError('GAME_RUNNING', 'Close CS2 first.');
    d.uninstallPlugin(cs2.dir);
    setConfig({ installedTag: null });
  }

  return { getConfig, setConfig, getState, launchDemo, restoreGame };
}

module.exports = { createFlow };
