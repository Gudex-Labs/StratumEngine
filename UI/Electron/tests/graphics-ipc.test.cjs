'use strict';
// Exercise the real Electron main-process handlers with deterministic substitutes
// for the OS, native process, and project session. No GPU claim is made here.
const {test}=require('node:test');const assert=require('node:assert/strict');
const fs=require('node:fs');const os=require('node:os');const path=require('node:path');const {EventEmitter}=require('node:events');const Module=require('node:module');
const {versions,GraphicsStore}=require('../desktop/graphics-settings.cjs');
// Node reports native path separators in Module.filename on Windows.
const mainFile=require.resolve('../desktop/main.cjs');
const normalizeModulePath=filename=>typeof filename==='string'?filename.replace(/\\/g,'/'):'';
const isEditorMain=filename=>normalizeModulePath(filename)===normalizeModulePath(mainFile);
test('graphics IPC: cancel, switch, saved API, first-frame fallback and project errors',async()=>{
 // Exercise both separator styles even when this test runs on Linux.
 assert.equal(isEditorMain(mainFile),true);
 assert.equal(isEditorMain(mainFile.replace(/\\/g,'/')),true);
 assert.equal(isEditorMain(mainFile.replace(/\//g,'\\')),true);
 assert.equal(isEditorMain(path.join(__dirname,'main.cjs')),false);
 assert.equal(isEditorMain(undefined),false);
 const dir=fs.mkdtempSync(path.join(os.tmpdir(),'stratum-graphics-ipc-'));const store=new GraphicsStore(dir);
 const handlers=new Map(),app=new EventEmitter(),screen=new EventEmitter();let win,live=0,reloads=0,allowReplace=true,failFrame=false,failProject=false,missingVulkan=false;const launches=[],requests=[],packets=[],assetActions=[];let holdStatus,holdReplace,queuedDrop;const project={id:'project',name:'Gallery',root:dir,manifestPath:path.join(dir,'Gallery.stratum')};
 Object.assign(app,{setName(){},requestSingleInstanceLock:()=>true,whenReady:()=>Promise.resolve(),getPath:()=>dir,quit(){}});
 class Window extends EventEmitter{constructor(){super();win=this;this.webContents=new EventEmitter();Object.assign(this.webContents,{mainFrame:{},setWindowOpenHandler(){},getZoomFactor:()=>1,reload:()=>{reloads++;this.webContents.emit('did-start-loading');this.webContents.mainFrame={url:this.webContents.mainFrame.url};this.webContents.emit('did-stop-loading');},focus(){}});}loadURL(url){this.webContents.mainFrame.url=url;return Promise.resolve();}setTitle(){}isVisible(){return true;}isMinimized(){return false;}getNativeWindowHandle(){const b=Buffer.alloc(8);b.writeBigUInt64LE(123n);return b;}getContentSize(){return [1280,720];}}
 const electron={app,screen,BrowserWindow:Window,ipcMain:{handle:(name,fn)=>handlers.set(name,fn)},session:{defaultSession:{setPermissionRequestHandler(){},setPermissionCheckHandler(){},webRequest:{onHeadersReceived(){}}}},dialog:{showMessageBox:async()=>({response:0})},shell:{},clipboard:{}};
 class Native extends EventEmitter{constructor(exe){super();assert.equal(live,0,'two native children must never overlap');live++;this.api=exe.includes('Vulkan.exe')?'Vulkan':'OpenGL';launches.push(this.api);this.closed=false;this.child=new EventEmitter();Object.assign(this.child,{pid:1,exitCode:null,signalCode:null,killed:false});this.ready=Promise.resolve({protocol:1,version:versions[this.api],backend:'hwnd',graphicsContract:1,graphicsApi:this.api});this.configuration=0;}async request(m,p){requests.push(m);packets.push({m,p});if(m==='status'){if(holdStatus)return holdStatus;return {version:'native-status'};}if(m==='hwndConfigure')return {suspended:false,configuration:++this.configuration};if(m==='hwndStatus'){if(failFrame&&this.api==='Vulkan')throw new Error('first frame device lost');const drop=queuedDrop;queuedDrop=undefined;return {camera:{configuration:this.configuration,presented:1},stats:{presented:1,width:96,height:96,errors:0},events:[],...(drop?{drop}:{})};}return {}; }async close(){if(this.closed)return;this.closed=true;live--;this.child.exitCode=0;this.child.emit('exit',0);}}
 class Level{async initialize(){if(failProject)throw new Error('invalid level file');}run(task){return Promise.resolve().then(task);}async canReplace(){return holdReplace?holdReplace:allowReplace;}}
 class Assets{async initialize(){}async native(command,args){assert.equal(command,'resolve');if(args.id==='mat')return {kind:'material',material:{preset:'brick',tint:[.2,.3,.4]}};if(args.id==='mx')return {kind:'materialx'};if(args.id==='geo')return {kind:'primitive',primitive:'cube'};if(args.id==='project:1')return {kind:'texture',texture:{width:1024,height:512,format:3}};return {kind:'file'};}async action(command,args){assetActions.push({command,args});return {revision:1,entities:[]};}}
 const originalLoad=Module._load,originalExists=fs.existsSync,originalPlatform=Object.getOwnPropertyDescriptor(process,'platform'),oldApi=process.env.STRATUM_GRAPHICS_API;delete process.env.STRATUM_GRAPHICS_API;
 Module._load=function(name,parent,...args){if(isEditorMain(parent?.filename)){if(name==='electron')return electron;if(name==='./bridge.cjs')return {Bridge:Native};if(name==='./projects.cjs')return {ProjectStore:class{openRecent(){return project;}remember(){return '';}}};if(name==='./levels.cjs')return {LevelSession:Level};if(name==='./assets.cjs')return {Assets};if(name==='./project-window.cjs')return {ProjectWindowLayout:class{enterEditor(){}enterManager(){}}};}return originalLoad.call(this,name,parent,...args);};
 fs.existsSync=f=>String(f).endsWith('StratumEditorBridgeVulkan.exe')?!missingVulkan:String(f).endsWith('StratumEditorBridge.exe')?true:originalExists(f);Object.defineProperty(process,'platform',{value:'win32',configurable:true});
 try{
  require('../desktop/main.cjs');await new Promise(resolve=>setImmediate(resolve));
  const invoke=(name,...args)=>handlers.get('stratum:'+name)({sender:win.webContents,senderFrame:win.webContents.mainFrame},...args);
  await invoke('project','open','Gallery');assert.equal((await invoke('connect')).graphicsApi,'OpenGL');assert.deepEqual(launches,['OpenGL']);
  // A stable, foreign sender must still be rejected; a retired frame gets no data.
  const req=handlers.get('stratum:request'),event=()=>({sender:win.webContents,senderFrame:win.webContents.mainFrame});
  const foreign={sender:{},senderFrame:win.webContents.mainFrame};
  const subframe={sender:win.webContents,senderFrame:{url:win.webContents.mainFrame.url,parent:win.webContents.mainFrame}};
  const setEnvironment=handlers.get('stratum:environment');
  await assert.rejects(setEnvironment(foreign,'get'),/Untrusted IPC sender/);
  const studio={texture:'',intensity:.6,yaw:0,samples:8};
  assert.deepEqual((await invoke('environment','get')).value,studio);
  const hdri={texture:'project:1',intensity:1.4,yaw:35,samples:16};
  await assert.rejects(invoke('environment','apply',{...hdri,texture:'other:1'}),/HDRI from this project/);
  await assert.rejects(invoke('environment','apply',{...hdri,texture:'project:2'}),/latitude-longitude/);
  assert.deepEqual((await invoke('environment','apply',hdri)).value,hdri);
  assert.deepEqual(packets.at(-1),{m:'environment',p:hdri});
  assert.deepEqual(JSON.parse(fs.readFileSync(path.join(dir,'Config','Environment.json'))),{schemaVersion:1,...hdri});
  await assert.rejects(req(foreign,'hwndStatus'),/Untrusted IPC sender/);
  await assert.rejects(req(subframe,'hwndConfigure',{}),/Untrusted IPC sender/);
  await assert.rejects(req({...event(),senderFrame:null},'shader',{name:'scene.frag'}),/Untrusted IPC sender/);
  const before=requests.length;
  assert.deepEqual(await req({...event(),senderFrame:null},'hwndStatus'),{viewportUnavailable:'paused'});
  assert.equal(requests.length,before);
  assert.deepEqual(await invoke('request','status'),{version:'native-status'});
  const token='12345678-1234-1234-1234-123456789abc';
  await invoke('request','hwndArmDrag',{token,id:'mat',material:{preset:'steel',tint:[1,1,1]}});
  assert.deepEqual(packets.at(-1),{m:'hwndArmDrag',p:{token,material:{preset:'brick',tint:[.2,.3,.4]}}},'Only the resolved descriptor reaches native preview');
  queuedDrop={token,entity:42,placement:{}};
  const materialDrop=await invoke('request','hwndStatus');
  assert.deepEqual(assetActions.at(-1),{command:'assign',args:{id:'mat',entity:42}});
  assert.equal(materialDrop.events[0].kind,'level','Material drop preserves selected entities');
  assert.deepEqual(packets.at(-1),{m:'hwndFinishDrag',p:{token}},'Preview is released after assignment');
  queuedDrop={token,entity:43};await invoke('request','hwndStatus');assert.equal(assetActions.length,1,'A token cannot commit twice');
  await invoke('request','hwndArmDrag',{token,id:'mat'});queuedDrop={token,entity:0};
  const invalidDrop=await invoke('request','hwndStatus');assert.equal(invalidDrop.events[0].kind,'dropError');assert.equal(assetActions.length,1);
  await invoke('request','hwndArmDrag',{token,id:'geo'});queuedDrop={token,placement:{pixel:[12,20]}};
  const geometryDrop=await invoke('request','hwndStatus');assert.equal(geometryDrop.events[0].kind,'dropLevel');
  assert.deepEqual(assetActions.at(-1),{command:'instantiate',args:{id:'geo',drop:{pixel:[12,20]}}});
  await invoke('request','hwndArmDrag',{token,id:'mx',material:{preset:'steel',tint:[1,1,1]}});
  assert.deepEqual(packets.at(-1),{m:'hwndArmDrag',p:{token,materialx:true}});
  queuedDrop={token,entity:44};const mxDrop=await invoke('request','hwndStatus');
  assert.deepEqual(assetActions.at(-1),{command:'assign',args:{id:'mx',entity:44}});assert.equal(mxDrop.events[0].kind,'level');
  await assert.rejects(invoke('request','hwndArmDrag',{token,id:'file'}),/Unsupported viewport drop asset/);
  // Navigation invalidates in-flight native data even if the request began trusted.
  const retired=event();let resolveStatus;holdStatus=new Promise(r=>resolveStatus=r);
  const inFlight=req(retired,'status');win.webContents.emit('did-start-loading');
  assert.deepEqual(await req(retired,'hwndConfigure',{}),{viewportUnavailable:'paused'});
  win.webContents.mainFrame={url:retired.senderFrame.url};win.webContents.emit('did-stop-loading');
  resolveStatus({version:'old-document'});assert.deepEqual(await inFlight,{viewportUnavailable:'paused'});holdStatus=null;
  // The actual regression: delivery *after* did-stop-loading. No stale command
  // may configure/suspend the new HWND or read new bridge status.
  const lateCount=requests.length;
  for(const m of ['status','hwndStatus','hwndConfigure','hwndSuspend']){
   assert.deepEqual(await req(retired,m,{}),{viewportUnavailable:'paused'});
   assert.deepEqual(await req({sender:win.webContents,senderFrame:{url:retired.senderFrame.url,parent:null}},m,{}),{viewportUnavailable:'paused'});
  }
  assert.equal(requests.length,lateCount);
  await assert.rejects(req(retired,'shader',{name:'scene.frag'}),/Untrusted IPC sender/);
  await assert.rejects(req(subframe,'hwndStatus'),/Untrusted IPC sender/);
  await assert.rejects(req({sender:win.webContents,senderFrame:{url:'https://example.invalid/',parent:null}},'hwndStatus'),/Untrusted IPC sender/);
  await assert.rejects(req(foreign,'hwndStatus'),/Untrusted IPC sender/);
  const disposed={sender:win.webContents,get senderFrame(){throw new Error('Render frame disposed');}};
  assert.deepEqual(await req(disposed,'hwndStatus'),{viewportUnavailable:'paused'});
  await assert.rejects(req(disposed,'shader',{name:'scene.frag'}),/Untrusted IPC sender/);
  assert.equal(requests.length,lateCount);
  win.webContents.emit('did-start-loading');
  await assert.rejects(req(subframe,'hwndStatus'),/Untrusted IPC sender/);
  win.webContents.emit('did-stop-loading');
  assert.deepEqual(await invoke('request','status'),{version:'native-status'});
  // While a user is deciding whether to save, no background packet is sent.
  let releaseReplace;holdReplace=new Promise(r=>releaseReplace=r);
  const cancelled=invoke('graphics','apply','Vulkan');await new Promise(r=>setImmediate(r));
  const pausedCount=requests.length;
  for(const m of ['status','hwndStatus','hwndConfigure','hwndSuspend'])assert.deepEqual(await invoke('request',m,{}),{viewportUnavailable:'paused'});
  assert.equal(requests.length,pausedCount);await assert.rejects(invoke('request','shader',{name:'scene.frag'}),/restart in progress/);
  releaseReplace(false);assert.deepEqual(await cancelled,{cancelled:true});holdReplace=null;
  assert.deepEqual(await invoke('request','status'),{version:'native-status'});
  allowReplace=false;assert.deepEqual(await invoke('graphics','apply','Vulkan'),{cancelled:true});assert.equal(store.read().api,'OpenGL');assert.equal(live,1);assert.equal(reloads,0);
  allowReplace=true;missingVulkan=true;await assert.rejects(invoke('graphics','apply','Vulkan'),/not built/);assert.equal(live,1);missingVulkan=false;
  assert.deepEqual(await invoke('graphics','apply','Vulkan'),{restart:true});assert.equal(live,0);assert.equal(reloads,1);assert.deepEqual(await invoke('request','status'),{viewportUnavailable:'offline'});assert.equal(store.read().api,'Vulkan');assert.equal((await invoke('project','current')).project.id,project.id);assert.equal((await invoke('connect')).graphicsApi,'Vulkan');assert.equal((await invoke('graphics','get')).active,'Vulkan');
  assert.deepEqual((await invoke('environment','get')).value,hdri);
  assert.deepEqual(packets.filter(entry=>entry.m==='environment').at(-1).p,hdri);
  assert.deepEqual(await invoke('graphics','apply','Vulkan'),{restart:false});assert.equal(reloads,1);
  await invoke('graphics','apply','OpenGL');await invoke('connect');await invoke('graphics','apply','Vulkan');failFrame=true;const recovered=await invoke('connect');assert.equal(recovered.graphicsApi,'OpenGL');assert.match(recovered.graphicsWarning,/first frame device lost/);assert.equal(store.read().api,'OpenGL');assert.equal(live,1);assert.deepEqual(launches.slice(-2),['Vulkan','OpenGL']);
  holdStatus=Promise.reject(new Error('native status failed'));await assert.rejects(invoke('request','status'),/native status failed/);holdStatus=null;
  failFrame=false;await invoke('graphics','apply','Vulkan');failProject=true;await assert.rejects(invoke('connect'),/invalid level file/);assert.equal(store.read().api,'Vulkan');assert.equal(live,0);assert.equal(launches.at(-1),'Vulkan');assert.deepEqual(await invoke('request','hwndStatus'),{viewportUnavailable:'offline'});await assert.rejects(invoke('request','shader',{name:'scene.frag'}),/Native bridge offline/);
  await assert.rejects(invoke('graphics','apply','Direct3D'),/Invalid graphics API/);
  // BrowserWindow.closed clears main's win reference. Retain the owning WC
  // only for a no-data response to queued background invokes.
  const afterClose=event();const closedCount=requests.length;
  win.webContents.isDestroyed=()=>true;
  assert.deepEqual(await req(afterClose,'hwndStatus'),{viewportUnavailable:'paused'});
  await assert.rejects(req(afterClose,'shader',{name:'scene.frag'}),/Untrusted IPC sender/);
  win.emit('closed');
  assert.deepEqual(await req(afterClose,'hwndStatus'),{viewportUnavailable:'paused'});
  await assert.rejects(req(afterClose,'shader',{name:'scene.frag'}),/Untrusted IPC sender/);
  await assert.rejects(req(foreign,'hwndStatus'),/Untrusted IPC sender/);
  assert.equal(requests.length,closedCount);
 }finally{Module._load=originalLoad;fs.existsSync=originalExists;Object.defineProperty(process,'platform',originalPlatform);if(oldApi===undefined)delete process.env.STRATUM_GRAPHICS_API;else process.env.STRATUM_GRAPHICS_API=oldApi;fs.rmSync(dir,{recursive:true,force:true});}
});
