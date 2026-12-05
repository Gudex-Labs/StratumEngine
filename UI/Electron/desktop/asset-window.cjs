'use strict';
const path = require('node:path');

function createAssetWindow(BrowserWindow, {title, width, minWidth, preload}) {
  return new BrowserWindow({
    title, width, minWidth, height: 800, minHeight: 600,
    show: false, frame: false, thickFrame: true, skipTaskbar: false,
    autoHideMenuBar: true, backgroundColor: '#181a1d',
    webPreferences: {preload: path.join(__dirname, preload), sandbox: true, contextIsolation: true, nodeIntegration: false},
  });
}

function controlAssetWindow(window, command) {
  if (command === 'minimize') window.minimize();
  else if (command === 'maximize') {
    if (window.isMaximized()) window.unmaximize();
    else window.maximize();
  } else if (command === 'close') window.close();
  else throw Error('Invalid window command');
  return null;
}

module.exports = {createAssetWindow, controlAssetWindow};
