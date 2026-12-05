'use strict';
const {contextBridge,ipcRenderer}=require('electron');
contextBridge.exposeInMainWorld('materialEditor',Object.freeze({call:(action,args)=>ipcRenderer.invoke('stratum:material-editor',action,args)}));
