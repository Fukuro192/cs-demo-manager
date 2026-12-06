const { contextBridge, ipcRenderer, webUtils } = require('electron');

// The only doors between the page and the system. Each one is a request answered by main.js.
contextBridge.exposeInMainWorld('launcher', {
  init: () => ipcRenderer.invoke('app:init'),
  setConfig: (patch) => ipcRenderer.invoke('config:set', patch),
  checkUpdate: () => ipcRenderer.invoke('update:check'),
  pickDemo: () => ipcRenderer.invoke('demo:pick'),
  pickCs2: () => ipcRenderer.invoke('cs2:pick'),
  launch: (options) => ipcRenderer.invoke('launch', options),
  restore: () => ipcRenderer.invoke('restore'),
  openLogFolder: () => ipcRenderer.invoke('log:open'),
  pathForFile: (file) => webUtils.getPathForFile(file),
  onHealth: (callback) => ipcRenderer.on('health', (event, result) => callback(result)),
});
