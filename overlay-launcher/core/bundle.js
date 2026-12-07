const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');
const { parseManifest } = require('./manifest');
const { LauncherError } = require('./errors');

function sha256File(file) {
  return crypto.createHash('sha256').update(fs.readFileSync(file)).digest('hex');
}

// The plugin shipped inside the installer: bundled/server.dll and the manifest.json written when it was bundled
// (tools/bundle-plugin.js). Nothing is downloaded: the launcher only ever installs this DLL, and checks it against its
// manifest before every use, so a damaged or swapped file is refused.
function loadBundledPlugin(bundledDir) {
  const dll = path.join(bundledDir, 'server.dll');
  const manifestPath = path.join(bundledDir, 'manifest.json');
  if (!fs.existsSync(dll) || !fs.existsSync(manifestPath)) {
    throw new LauncherError(
      'PLUGIN_UNAVAILABLE',
      'This launcher was built without its plugin. Build it with "pnpm run bundle" before "pnpm run dist".',
    );
  }

  const manifest = parseManifest(fs.readFileSync(manifestPath, 'utf8'));
  if (sha256File(dll).toLowerCase() !== manifest.sha256.toLowerCase()) {
    throw new LauncherError('HASH_MISMATCH', 'The plugin shipped with the launcher does not match its checksum. Reinstall the launcher.');
  }

  return { tag: manifest.tag, dll, manifest };
}

module.exports = { sha256File, loadBundledPlugin };
