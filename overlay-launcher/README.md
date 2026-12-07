# Overlay Launcher: code map

The launcher is its own pnpm project (`pnpm-workspace.yaml` here), separate from the CS Demo Manager workspace in the
repository root. With pnpm enabled through Corepack (`corepack enable pnpm`), the version in `package.json` is used.

Run `pnpm install --frozen-lockfile` once, then `pnpm start` to open the app, `pnpm test` to run the tests (they need
no game and no network), and `pnpm run coverage` to run them with Node's built-in coverage report. Files the tests never
load (`main.js`, `preload.js`, `renderer/app.js`) are not part of the totals.

## Building the installer

The launcher never downloads its plugin: the installer ships the `server.dll` you built, and the launcher checks it
against its manifest before installing it into CS2.

1. Build the plugin, see `cs2-server-plugin/AGENTS.md` ("Building"). It is written to `static/cs2/server.dll`.
2. `pnpm run bundle` copies it into `bundled/` with its `manifest.json` (SHA-256, build time, CS Demo Manager version,
   source tree). Use `pnpm run bundle --dll <path>` for a DLL elsewhere.
3. `pnpm run dist` builds `dist/Overlay Launcher Setup <version>.exe`. It stops if `bundled/` has no plugin, or one that
   doesn't match its manifest.

`bundled/server.dll` and `bundled/manifest.json` are generated, never committed. Building the plugin overwrites the
committed `static/cs2/server.dll`: leave it out of commits, or put it back with `git restore static/cs2/server.dll`.

core/ holds all the logic, plain Node, no dependencies, covered by tests in test/.
- steam.js: finds Steam and the CS2 folder (registry, libraryfolders.vdf). vdf.js reads Valve's text format.
- gameversion.js: reads the game's version from steam.inf and compares versions.
- gameinfo.js and plugin.js: install or remove the plugin (copy server.dll, add or remove one line in gameinfo.gi).
- bundle.js: loads the plugin built into the launcher (bundled/) and checks its SHA-256 against its manifest.
- manifest.js: reads manifest.json and decides if the overlay should be launched or if the user needs a warning.
- launch.js: launch arguments (always -insecure), the overlaylauncher.cfg that switches your overlay on, starting CS2.
- health.js: reads csdm.log after the launch and says whether the overlay started or which hook failed.
- flow.js: ties everything together. The window only talks to this file (through main.js).
- weapons.js: accuracy limit = 34% of a weapon's top speed.
- config.js: the settings saved in the user's AppData.

main.js is the Electron main process, preload.js the bridge, renderer/ the window (index.html, styles.css, app.js,
and view-model.js for the wording). tools/bundle-plugin.js puts the plugin into bundled/, with the manifest written by
tools/make-manifest.js.

To add a setting: add it to DEFAULTS in core/config.js, put the field in renderer/index.html, read and save it in
renderer/app.js, and use it in core/launch.js (for a console command: add a line in buildCfg).
To add a new in-game panel: do it in the plugin (C++), then add its convar line in buildCfg.
