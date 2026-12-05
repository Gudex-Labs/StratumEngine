'use strict';
const {contextBridge,ipcRenderer}=require('electron');
contextBridge.exposeInMainWorld('mxEditor',Object.freeze({call:(action,args)=>ipcRenderer.invoke('stratum:mx-editor',action,args)}));
