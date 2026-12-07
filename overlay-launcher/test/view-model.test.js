const test = require('node:test');
const assert = require('node:assert/strict');
const VM = require('../renderer/view-model');

test('tag labels are readable dates', () => {
  assert.equal(VM.tagLabel('plugin-20261207-0600'), '2026-12-07 06:00');
  assert.equal(VM.tagLabel('local-build'), 'local-build');
  assert.equal(VM.tagLabel(null), 'none');
});

test('plugin text names the bundled build, or why there is none', () => {
  const ok = VM.pluginText({ bundled: { tag: 'plugin-20261207-0600', upstreamRef: 'v3.21.1' }, error: null });
  assert.equal(ok.tone, 'ok');
  assert.match(ok.text, /2026-12-07 06:00/);
  assert.match(ok.text, /v3\.21\.1/);

  const damaged = VM.pluginText({ bundled: null, error: { code: 'HASH_MISMATCH', message: 'does not match its checksum' } });
  assert.equal(damaged.tone, 'bad');
  assert.match(damaged.text, /checksum/);
  assert.equal(VM.pluginText({ bundled: null, error: null }).tone, 'bad');
});

test('status chips and health wording', () => {
  const state = { cs2: { valid: true }, steamRunning: false, game: { patchVersion: '1.41.9.6' }, plugins: { bundled: { tag: 'plugin-20261207-0600' }, error: null } };
  const chips = VM.chipsFromState(state);
  assert.deepEqual(chips.map((c) => c.tone), ['ok', 'warn', 'info', 'ok']);
  assert.match(chips[3].label, /2026-12-07/);
  assert.equal(VM.chipsFromState({ ...state, plugins: { bundled: null, error: { code: 'PLUGIN_UNAVAILABLE', message: 'x' } } })[3].tone, 'bad');

  assert.equal(VM.healthSummary(null).tone, 'wait');
  assert.equal(VM.healthSummary({ status: 'ok', problems: [] }).tone, 'ok');
  const failed = VM.healthSummary({ status: 'failed', problems: [{ line: 'Overlay: hooking Present failed' }] });
  assert.equal(failed.tone, 'bad');
  assert.match(failed.title, /newer plugin/);
  assert.equal(failed.lines.length, 1);
  assert.equal(VM.healthSummary({ status: 'waiting', problems: [], final: true }).tone, 'warn');
});
