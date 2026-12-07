// Puts the plugin into bundled/ so the installer ships it: copies server.dll and writes its manifest.json next to it.
//   node tools/bundle-plugin.js [--dll ../static/cs2/server.dll] [--tag plugin-20261207-1800] [--upstream v3.21.1]
//   node tools/bundle-plugin.js --check    fails unless bundled/ holds a plugin that matches its manifest (run by dist)
const fs = require('node:fs');
const path = require('node:path');
const { execFileSync } = require('node:child_process');
const { buildManifest, parseArgs } = require('./make-manifest');
const { loadBundledPlugin } = require('../core/bundle');

const LAUNCHER_DIR = path.join(__dirname, '..');
const REPO_DIR = path.join(LAUNCHER_DIR, '..');
const BUNDLED_DIR = path.join(LAUNCHER_DIR, 'bundled');
const DEFAULT_DLL = path.join(REPO_DIR, 'static', 'cs2', 'server.dll');
const STATUS_FILE = path.join(REPO_DIR, 'plugin-status.json');

// plugin-YYYYMMDD-HHMM in UTC, the format the window turns into a date.
function defaultTag(date = new Date()) {
  const pad = (n) => String(n).padStart(2, '0');

  return `plugin-${date.getUTCFullYear()}${pad(date.getUTCMonth() + 1)}${pad(date.getUTCDate())}-${pad(date.getUTCHours())}${pad(date.getUTCMinutes())}`;
}

function git(args) {
  try {
    return execFileSync('git', args, { cwd: REPO_DIR, encoding: 'utf8', stdio: ['ignore', 'pipe', 'ignore'] }).trim();
  } catch (error) {
    return null;
  }
}

// The git tree of the plugin sources, only when they have no uncommitted change: otherwise it would name sources the
// DLL wasn't built from. Informational, the SHA-256 is what protects the DLL.
function sourceTree() {
  if (git(['status', '--porcelain', '--', 'cs2-server-plugin']) !== '') return null;

  return git(['rev-parse', 'HEAD^{tree}']);
}

function bundlePlugin({ dll, bundledDir, tag, upstream = null, tree = null, status = null }) {
  if (!fs.existsSync(dll)) throw new Error(`Plugin not found: ${dll}. Build it first, see cs2-server-plugin/build.ps1.`);
  fs.mkdirSync(bundledDir, { recursive: true });
  const target = path.join(bundledDir, 'server.dll');
  fs.copyFileSync(dll, target);
  const manifest = buildManifest({ dll: target, tag, upstream, tree, status });
  fs.writeFileSync(path.join(bundledDir, 'manifest.json'), JSON.stringify(manifest, null, 2));

  return manifest;
}

if (require.main === module) {
  // A bare "--" (from "pnpm run bundle -- --dll x") separates nothing here.
  const args = parseArgs(process.argv.slice(2).filter((arg) => arg !== '--'));

  if ('check' in args) {
    try {
      const plugin = loadBundledPlugin(BUNDLED_DIR);
      console.log(`Bundled plugin ${plugin.tag} matches its manifest.`);
    } catch (error) {
      console.error(error.message);
      process.exit(1);
    }
  } else {
    const status = fs.existsSync(STATUS_FILE) ? JSON.parse(fs.readFileSync(STATUS_FILE, 'utf8')) : null;
    const manifest = bundlePlugin({
      dll: path.resolve(args.dll || DEFAULT_DLL),
      bundledDir: BUNDLED_DIR,
      tag: args.tag || defaultTag(),
      upstream: args.upstream || git(['describe', '--tags', '--abbrev=0', '--match', 'v*']),
      tree: sourceTree(),
      status,
    });
    console.log(`Bundled ${manifest.tag} (sha256 ${manifest.sha256}) into ${BUNDLED_DIR}`);
  }
}

module.exports = { bundlePlugin, defaultTag };
