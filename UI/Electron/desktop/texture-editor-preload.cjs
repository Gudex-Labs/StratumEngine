'use strict';
const {contextBridge,ipcRenderer}=require('electron');
contextBridge.exposeInMainWorld('textureEditor',Object.freeze({call:(action,args)=>ipcRenderer.invoke('stratum:texture-editor',action,args)}));
