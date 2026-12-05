'use strict';
const fs=require('node:fs');
const path=require('node:path');
const {randomUUID}=require('node:crypto');
const {setTimeout:delay}=require('node:timers/promises');
const versions=Object.freeze({OpenGL:'0.1.0-editor.hwnd.8',Vulkan:'0.1.0-editor.hwnd.8-vulkan.1'});
function validApi(api){return api==='OpenGL'||api==='Vulkan';}
function requireApi(api){if(!validApi(api))throw new Error('Invalid graphics API');return api;}
function bridgePath(root,config,api){return path.join(root,'out','windows-msvc','bin',config,requireApi(api)==='Vulkan'?'StratumEditorBridgeVulkan.exe':'StratumEditorBridge.exe');}
function checkHandshake(api,r){if(r?.protocol!==1||r.version!==versions[requireApi(api)]||r.backend!=='hwnd'||r.graphicsContract!==1||r.graphicsApi!==api)throw new Error('Bridge version, graphics contract or HWND capability mismatch');return r;}
class GraphicsStore {
  constructor(directory){this.file=path.join(directory,'graphics-settings-v1.json');}
  read(){try{const s=fs.lstatSync(this.file);if(!s.isFile()||s.isSymbolicLink()||s.size>4096)throw new Error('Invalid graphics settings file');const v=JSON.parse(fs.readFileSync(this.file,'utf8'));if(v?.schemaVersion!==1||!validApi(v.api))throw new Error('Invalid graphics settings schema');return {api:v.api,warning:''};}catch(e){return {api:'OpenGL',warning:e.code==='ENOENT'?'':'Graphics settings unreadable; using OpenGL: '+e.message};}}
  write(api){requireApi(api);fs.mkdirSync(path.dirname(this.file),{recursive:true});const temp=this.file+'.'+randomUUID()+'.tmp';let fd;try{fd=fs.openSync(temp,'wx',0o600);fs.writeFileSync(fd,JSON.stringify({schemaVersion:1,api})+'\n','utf8');fs.fsyncSync(fd);fs.closeSync(fd);fd=undefined;fs.renameSync(temp,this.file);}finally{if(fd!==undefined)fs.closeSync(fd);try{fs.unlinkSync(temp);}catch(e){if(e.code!=='ENOENT')throw e;}}}
}
function initialApi(saved,override){return validApi(override)?override:requireApi(saved);}
class GraphicsStartupError extends Error {constructor(error){super(error.message??String(error),{cause:error});this.name='GraphicsStartupError';}}
// Only errors from backend initialization / first presentation qualify. Project/data
// errors are not reclassified as GPU errors; there is no fallback loop.
async function startWithFallback(api,start,onFallback){requireApi(api);try{return await start(api);}catch(e){if(api!=='Vulkan'||!(e instanceof GraphicsStartupError))throw e;await onFallback(e);return start('OpenGL');}}
async function waitForPresentation(bridge,configuration,{attempts=80,interval=100,pause=delay}={}){
  for(let i=0;i<attempts;i++){
    const s=await bridge.request('hwndStatus');
    if(s.camera?.configuration>=configuration&&s.camera.presented===s.stats?.presented&&s.stats.presented>0&&s.stats.width>0&&s.stats.height>0){
      if(s.stats.errors>0)throw new Error('Native renderer reported errors during startup');return s.stats;
    }
    await pause(interval);
  }
  throw new Error('Vulkan first-frame presentation timeout');
}
// Never overlap two native children on a parent HWND, even when a failed
// RPC already marked Bridge.closed before Windows has terminated the process.
async function stopBridge(bridge){
  if(!bridge)return;
  const child=bridge.child;
  const ended=()=>child.exitCode!==null||child.signalCode!==null||!child.pid;
  await bridge.close();
  if(ended())return;
  await new Promise((resolve,reject)=>{
    const cleanup=()=>{clearTimeout(timer);child.off('exit',finish);child.off('close',finish);};
    const finish=()=>{cleanup();resolve();};
    const timer=setTimeout(()=>{cleanup();reject(new Error('Previous native bridge has not exited; close Stratum before retrying'));},5000);
    child.once('exit',finish);child.once('close',finish);if(ended())finish();else if(!child.killed)child.kill();
  });
}
module.exports={GraphicsStore,validApi,requireApi,bridgePath,checkHandshake,initialApi,GraphicsStartupError,startWithFallback,waitForPresentation,stopBridge,versions};
