// What the window says, as pure functions: no DOM here, so the tests can check the wording.
(function (root) {
  // plugin-20261207-0600 -> 2026-12-07 06:00
  function tagLabel(tag) {
    const match = /^plugin-(\d{4})(\d{2})(\d{2})-(\d{2})(\d{2})$/.exec(tag || '');
    if (match) return `${match[1]}-${match[2]}-${match[3]} ${match[4]}:${match[5]}`;

    return tag || 'none';
  }

  // plugins is { bundled: { tag, builtAt, upstreamRef } | null, error: { code, message } | null }, see core/flow.js.
  function pluginText(plugins) {
    if (plugins.bundled) {
      const upstream = plugins.bundled.upstreamRef ? `, from CS Demo Manager ${plugins.bundled.upstreamRef}` : '';

      return { tone: 'ok', text: `Built ${tagLabel(plugins.bundled.tag)}${upstream}.` };
    }

    return { tone: 'bad', text: plugins.error ? plugins.error.message : 'No plugin in this launcher.' };
  }

  function chipsFromState(state) {
    const bundled = state.plugins.bundled;

    return [
      { id: 'cs2', tone: state.cs2.valid ? 'ok' : 'bad', label: state.cs2.valid ? 'CS2 found' : 'CS2 not found' },
      { id: 'steam', tone: state.steamRunning ? 'ok' : 'warn', label: state.steamRunning ? 'Steam running' : 'Steam not running' },
      { id: 'game', tone: 'info', label: `CS2 version ${state.game.patchVersion || 'unknown'}` },
      { id: 'plugin', tone: bundled ? 'ok' : 'bad', label: bundled ? `Plugin: ${tagLabel(bundled.tag)}` : 'Plugin missing or damaged' },
    ];
  }

  function healthSummary(result) {
    if (!result) return { tone: 'wait', title: 'Starting CS2...', lines: [] };
    const lines = result.problems.map((problem) => problem.line);
    switch (result.status) {
      case 'ok':
        return { tone: 'ok', title: 'The overlay is running.', lines };
      case 'degraded':
        return { tone: 'warn', title: 'The overlay is running, with warnings.', lines };
      case 'failed':
        return {
          tone: 'bad',
          title: 'The overlay failed to start. This usually follows a CS2 update: a launcher built with a newer plugin is needed.',
          lines,
        };
      default:
        return result.final
          ? { tone: 'warn', title: 'No sign of the overlay in the log. Is the demo loading?', lines }
          : { tone: 'wait', title: 'Starting CS2...', lines };
    }
  }

  const api = { tagLabel, pluginText, chipsFromState, healthSummary };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.ViewModel = api;
})(typeof window !== 'undefined' ? window : globalThis);
