'use strict';
const {contextBridge,ipcRenderer}=require('electron');
contextBridge.exposeInMainWorld('mxEditor',Object.freeze({
  call:(action,args)=>ipcRenderer.invoke('stratum:mx-editor',action,args),
  onEnvironmentChanged(callback){
    const listener=()=>callback();
    ipcRenderer.on('stratum:environment-changed',listener);
    return ()=>ipcRenderer.removeListener('stratum:environment-changed',listener);
  },
}));
