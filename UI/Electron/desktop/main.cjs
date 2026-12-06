'use strict';
const {app,BrowserWindow,ipcMain,session,clipboard,dialog,shell,screen}=require('electron');
const path=require('node:path');const fs=require('node:fs');const {pathToFileURL}=require('node:url');const {Bridge}=require('./bridge.cjs');
const graphics=require('./graphics-settings.cjs');
const environment=require('./environment-settings.cjs');
const {ProjectStore,createProject,readProject,updateProject,projectName}=require('./projects.cjs');
let project=null,projects,projectBusy=false,projectWarning='',selectedParent=null;
const {Assets}=require('./assets.cjs');
const {LevelSession}=require('./levels.cjs');
const hwndPresentation=require('./hwnd-presentation.cjs');
const {ProjectWindowLayout}=require('./project-window.cjs');
let layout,textureEditor,mxEditor;
const assetEditorOpen=()=>textureEditor?.active||textureEditor?.opening||mxEditor?.active||mxEditor?.opening;
let generation=0,pendingDrag,lastHwndConfig,hwndDiagnosticKey;
const parentEvents={move:0,resize:0,focus:0,blur:0,minimize:0,restore:0,show:0,hide:0,displayMetrics:0};
function suspendSurface(){
  if(!switching&&!closing&&bridge&&!bridge.closed)
    void bridge.request('hwndSuspend').catch(error=>log(error.message));
}
function configureSurface(packet){
  const surface=hwndPresentation.surface(packet.rect,win.webContents.getZoomFactor(),
    win.getContentSize(),win.isVisible()&&!win.isMinimized(),++generation);
  const {rect,...rest}=packet;
  return bridge.request('hwndConfigure',{...rest,surface});
}
function restoreSurface(){
  if(!viewportTransition()&&bridge&&!bridge.closed&&lastHwndConfig?.rect.visible&&win?.isVisible()&&!win.isMinimized())
    void configureSurface(lastHwndConfig).catch(error=>log(error.message));
}
const root=path.resolve(__dirname,'../../..');const dev=process.env.STRATUM_EDITOR_DEV==='1';
const startUrl=dev?'http://127.0.0.1:5176/':pathToFileURL(path.join(__dirname,'../dist/index.html')).href;
let win,editorContents,bridge,starting,level,assets,closing=false,checkingClose=false,pageLoading=false,pageEpoch=0;let logs=[];
let graphicsStore,desiredApi='OpenGL',activeApi=null,graphicsWarning='',switching=false;
let environmentState=null,environmentBusy=false;
const nativeConfig=process.env.STRATUM_NATIVE_CONFIG==='Debug'?'Debug':'Release';
function graphicsState(){return {preferred:graphicsStore.read().api,requested:desiredApi,active:bridge&&!bridge.closed?activeApi:null,warning:graphicsWarning,available:{OpenGL:fs.existsSync(graphics.bridgePath(root,nativeConfig,'OpenGL')),Vulkan:fs.existsSync(graphics.bridgePath(root,nativeConfig,'Vulkan'))}};}
function requireStable(){if(switching)throw new Error('Graphics API restart in progress');}

function log(line){logs.push(String(line).slice(0,16000));if(logs.length>300)logs.shift();}
// Keep the identity of our WebContents even after BrowserWindow.closed. Electron
// may deliver an already queued invoke after the main frame has been replaced.
const authenticatedFrames=new WeakSet();
function ownedContents(e){return !!editorContents&&e.sender===editorContents;}
function sameWindow(e){return !!(ownedContents(e)&&win&&!win.isDestroyed?.()&&!editorContents.isDestroyed?.());}
function trustedSender(e){
  if(!sameWindow(e))return false;
  try{
    const frame=e.senderFrame;
    if(!frame||frame!==editorContents.mainFrame||frame.url!==startUrl||frame.detached===true)return false;
    authenticatedFrames.add(frame);return true;
  }catch{return false;} // A WebFrameMain can disappear during navigation.
}
function sender(e){if(!trustedSender(e))throw new Error('Untrusted IPC sender');}
// Only these background methods may get a no-data response for a retired frame.
// This is not authorization: stale documents never reach validate/bridge/HWND.
const backgroundMethods=new Set(['status','hwndStatus','hwndConfigure','hwndSuspend']);
const unavailable=reason=>({viewportUnavailable:reason});
function viewportTransition(){return switching||!!starting||closing||checkingClose||pageLoading||projectBusy;}
function retiredBackground(e){
  if(!ownedContents(e))return false;
  // Read Electron frame properties defensively: a disposed frame may throw.
  let frame;
  try{frame=e.senderFrame;}catch{return true;}
  if(!frame||authenticatedFrames.has(frame))return true;
  try{
    if(frame.detached===true)return true;
    // Late IPC from the original trusted top-level URL can arrive after
    // did-stop-loading, including when Chromium replaced its frame object.
    return frame.parent===null&&frame.url===startUrl;
  }catch{return true;}
}
function backgroundState(e){
  if(!trustedSender(e)){
    if(retiredBackground(e))return unavailable('paused');
    sender(e);
  }
  if(viewportTransition()||!project)return unavailable('paused');
  if(!bridge||bridge.closed)return unavailable('offline');
  return null;
}
function backgroundCompletion(e,owner,epoch){
  if(owner!==bridge||epoch!==pageEpoch||!trustedSender(e))return unavailable('paused');
  return backgroundState(e);
}
async function connect(){
  requireStable();
  if(process.platform!=='win32'||process.arch!=='x64')throw new Error('Stratum Editor requires Windows x64 HWND presentation');
  if(!project)throw new Error('Open a project first.');
  if(starting)return starting;if(bridge&&!bridge.closed&&level)return {...await bridge.ready,graphicsWarning};
  const start=async(api)=>{
    const exe=graphics.bridgePath(root,nativeConfig,api);
    if(!fs.existsSync(exe))throw new graphics.GraphicsStartupError(new Error(`Native ${api} bridge not built. Run Build-And-Run${api==='Vulkan'?' -VulkanPreview':''} first.`));
    const env={...process.env,STRATUM_HWND_PARENT:hwndPresentation.descriptor(win,process.pid)};
    const b=new Bridge(exe,[],{cwd:path.dirname(exe),env});bridge=b;
    b.on('log',log);b.on('offline',log);
    let r;
    try {r=graphics.checkHandshake(api,await b.ready);}
    catch(error){await graphics.stopBridge(b);throw new graphics.GraphicsStartupError(error);}
    generation=0;pendingDrag=undefined;lastHwndConfig=undefined;
    const active=project,opened=new LevelSession(active,b,dialog,win);
    try{
      await opened.initialize();
      const content=new Assets(active,b,opened,dialog,win,shell);
      await content.initialize();
      const lighting=environment.read(active);
      await b.request('environment',lighting.value);
      if(project?.id!==active.id)throw new Error('Project changed during startup');
      // Before exposing an editable session, verify real Vulkan WSI and a frame.
      // The editor has not opened its transparent viewport aperture yet.
      if(api==='Vulkan'&&win.isVisible()&&!win.isMinimized()){
        try{
          const ack=await configureSurface({rect:{left:16,top:64,right:112,bottom:160,visible:true},
            frame:{mode:'lit',aa:'off',exposure:0,previewLighting:true,shadowSize:1024,sky:true,viewport:{fov:60,showGrid:false}},
            editor:{projection:'perspective',selection:[],tool:'select',space:'world',snap:0,brushMode:'object',brushIndex:0,showStats:false,speed:1,focus:null,reset:0,focusRequest:0,modal:true,popup:false,fov:60},fps:30,paused:true,vsync:true,renderScale:1});
          if(!ack.suspended)await graphics.waitForPresentation(b,ack.configuration);
          await b.request('hwndSuspend');
        }catch(error){throw new graphics.GraphicsStartupError(error);}
      }
      level=opened;assets=content;environmentState=lighting;activeApi=api;return {...r,graphicsWarning};
    }catch(error){await graphics.stopBridge(b);throw error;}
  };
  starting=(async()=>{
    if(bridge?.closed&&level){
      const {response}=await dialog.showMessageBox(win,{type:'warning',title:'Native bridge offline',message:'Unsaved changes may have been lost. Reconnect using the last saved level?',buttons:['Cancel','Reconnect from disk'],defaultId:0,cancelId:0});
      if(response!==1)throw new Error('Reconnect cancelled');
    }
    if(bridge){await graphics.stopBridge(bridge);bridge=undefined;}
    level=null;assets=null;activeApi=null;
    return graphics.startWithFallback(desiredApi,start,async(error)=>{
      desiredApi='OpenGL';graphicsWarning='Vulkan startup failed; falling back to OpenGL: '+error.message;
      try{graphicsStore.write('OpenGL');}catch(e){graphicsWarning+=' (Could not save fallback: '+e.message+')';}
      log(graphicsWarning);
    });
  })().finally(()=>starting=undefined);
  return starting;
}
const allowed=new Set(['status','objects','shaders','shader']);
function validate(method,params){
  if(!allowed.has(method))throw new Error('Unknown command');
  if(method==='shader'){if(!['scene.vert','scene.frag','present.vert','present.frag','grid.vert','grid.frag','resolve.frag','shadow.vert','shadow.frag','sky.frag'].includes(params?.name))throw new Error('Invalid shader');return {name:params.name};}
  return {};
}
const qa=require('./qa-launch.cjs').qaLaunch(root);
app.setName('Stratum Editor');if(qa)app.setPath('userData',qa.profile);if(!app.requestSingleInstanceLock()){app.quit();}else{
app.on('second-instance',()=>{if(win){if(win.isMinimized())win.restore();win.focus();}});
app.whenReady().then(()=>{
  session.defaultSession.setPermissionRequestHandler((_wc,_permission,cb)=>cb(false));session.defaultSession.setPermissionCheckHandler(()=>false);
  session.defaultSession.webRequest.onHeadersReceived((details,cb)=>{const headers=details.responseHeaders||{};if(details.resourceType==='mainFrame'){headers['Content-Security-Policy']=[`default-src 'self'; script-src 'self'${dev?" 'unsafe-inline'":''}; style-src 'self'${dev?" 'unsafe-inline'":" 'unsafe-inline'"}; img-src 'self' data:; connect-src 'self'${dev?' ws://127.0.0.1:5176':''}; object-src 'none'; frame-src 'none'; base-uri 'none'`];}cb({responseHeaders:headers});});
  win=new BrowserWindow({width:1280,height:720,minWidth:1024,minHeight:650,show:false,frame:false,
    transparent:true,backgroundColor:'#00000000',
    webPreferences:{preload:path.join(__dirname,'preload.cjs'),contextIsolation:true,nodeIntegration:false,sandbox:true}});
  editorContents=win.webContents;
  layout=new ProjectWindowLayout(win);
  win.webContents.on('did-start-loading',()=>{pageLoading=true;++pageEpoch;});
  win.webContents.on('did-stop-loading',()=>{pageLoading=false;});
  win.webContents.setWindowOpenHandler(()=>({action:'deny'}));win.webContents.on('will-navigate',(e,url)=>{if(url!==startUrl)e.preventDefault();});
  ipcMain.handle('stratum:connect',async e=>{sender(e);return connect();});
  ipcMain.handle('stratum:request',async(e,m,p)=>{
    const background=backgroundMethods.has(m);
    if(background){const blocked=backgroundState(e);if(blocked)return blocked;}else{sender(e);requireStable();}
    if(!project)throw new Error('Project unavailable');
    if(!bridge||bridge.closed)throw new Error('Native bridge offline; use Reconnect');
    const owner=bridge,epoch=pageEpoch;
    try{
    if(m==='hwndSuspend'){await owner.request('hwndSuspend');return backgroundCompletion(e,owner,epoch);}
    if(m==='hwndArmDrag'){
      if(typeof p?.token!=='string'||!/^[0-9a-f]{8}(-[0-9a-f]{4}){3}-[0-9a-f]{12}$/.test(p.token)||
         typeof p.id!=='string'||p.id.length>256||!assets)throw new Error('Invalid viewport drag session');
      const session={token:p.token,id:p.id,level,created:performance.now()};
      pendingDrag=session;
      try{
        const asset=await assets.native('resolve',{id:session.id});
        if(pendingDrag!==session||level!==session.level||owner!==bridge||epoch!==pageEpoch||viewportTransition())return false;
        if(!['primitive','brush','material','materialx'].includes(asset.kind))throw new Error('Unsupported viewport drop asset');
        session.kind=asset.kind;
        // Only the native registry's validated material is forwarded to the child.
        return await owner.request('hwndArmDrag',{token:session.token,...(asset.kind==='material'?{material:asset.material}:asset.kind==='materialx'?{materialx:true}:{})});
      }catch(error){if(pendingDrag===session)pendingDrag=undefined;if(owner!==bridge||epoch!==pageEpoch||viewportTransition())return false;throw error;}
    }
    if(m==='hwndConfigure'){
      const editor=hwndPresentation.editorSettings(p?.editor);
      if(!['lit','unlit','wireframe','normals','depth'].includes(p.mode)||typeof p.showGrid!=='boolean')throw new Error('Invalid viewport render options');
      const aa=p.aa??'off',exposure=p.exposure??0;
      if(!['off','fxaa','msaa2','msaa4'].includes(aa)||typeof exposure!=='number'||!Number.isFinite(exposure)||exposure < -4||exposure > 4)throw new Error('Invalid render pipeline options');
      const previewLighting=p.previewLighting??true,shadowSize=p.shadowSize??1024,sky=p.sky??true;
      if(typeof previewLighting!=='boolean'||typeof sky!=='boolean'||![0,1024,2048].includes(shadowSize))throw new Error('Invalid preview lighting options');
      const frame={mode:p.mode,aa,exposure,previewLighting,shadowSize,sky,viewport:{fov:editor.fov,showGrid:p.showGrid}};
      if(![0,15,24,30,60].includes(p.fps)||![.5,.75,1].includes(p.renderScale)||typeof p.paused!=='boolean'||typeof p.vsync!=='boolean')
        throw new Error('Invalid native viewport timing');
      lastHwndConfig={frame,rect:p.surface,editor,fps:p.fps,paused:p.paused,vsync:p.vsync,renderScale:p.renderScale};
      const ack=await configureSurface(lastHwndConfig);
      return backgroundCompletion(e,owner,epoch)??ack;
    }
    if(m==='hwndStatus'){
      const begin=performance.now();
      const {benchmark:rows,drop,...result}=await owner.request(m);
      const blocked=backgroundCompletion(e,owner,epoch);if(blocked)return blocked;
      const roundTripMs=performance.now()-begin;
      if(drop){
        try{
          if(!switching&&pendingDrag?.token===drop.token){
            const session=pendingDrag;pendingDrag=undefined;
            if(session.level===level&&performance.now()-session.created<30000&&assets){
              const material=['material','materialx'].includes(session.kind);
              if(material&&(!Number.isSafeInteger(drop.entity)||drop.entity<=0))throw new Error('Drop a material onto a mesh surface');
              const state=await assets.action(material?'assign':'instantiate',material?{id:session.id,entity:drop.entity}:{id:session.id,drop:drop.placement});
              const blocked=backgroundCompletion(e,owner,epoch);if(blocked)return blocked;
              if(state)result.events.push({kind:material?'level':'dropLevel',value:state});
            }
          }
        }catch(error){result.events.push({kind:'dropError',value:String(error?.message??error)});}
        finally{
          // Release a pending hover only after the existing LevelSession transaction.
          if(drop.entity&&owner===bridge&&!owner.closed)await owner.request('hwndFinishDrag',{token:drop.token}).catch(error=>log(error.message));
        }
      }
      if(rows&&process.env.STRATUM_HWND_BENCH_FILE){
        try{fs.writeFileSync(process.env.STRATUM_HWND_BENCH_FILE,JSON.stringify({rows,...result,roundTripMs,parentEvents,
          gpuFeatures:app.getGPUFeatureStatus(),rendererObserver:p?.observations},null,2));}
        catch(error){log('HWND benchmark: '+error.message);}
      }
      if(process.env.STRATUM_HWND_DIAGNOSTICS_FILE){
        const diagnostic={surface:result.surface,drag:result.drag,targetExtentChanges:result.targetExtentChanges,parentEvents};
        const key=JSON.stringify(diagnostic);
        if(key!==hwndDiagnosticKey){
          hwndDiagnosticKey=key;
          try{fs.writeFileSync(process.env.STRATUM_HWND_DIAGNOSTICS_FILE,JSON.stringify(diagnostic,null,2));}
          catch(error){log('HWND diagnostics: '+error.message);}
        }
      }
      return {...result,roundTripMs};
    }
    const result=await owner.request(m,validate(m,p));
    return background?(backgroundCompletion(e,owner,epoch)??result):result;
    }catch(error){
      if(background){const blocked=backgroundCompletion(e,owner,epoch);if(blocked)return blocked;}
      throw error;
    }
  });
  for(const event of ['move','resize','focus','blur','minimize','restore','show','hide'])win.on(event,()=>++parentEvents[event]);
  win.on('minimize',suspendSurface);win.on('hide',suspendSurface);
  win.on('restore',restoreSurface);win.on('show',restoreSurface);
  // Chromium can reclaim the child order when another panel receives focus.
  win.on('focus',restoreSurface); 
  const displayChanged=()=>{++parentEvents.displayMetrics;restoreSurface();};
  screen.on('display-metrics-changed',displayChanged);
  win.once('closed',()=>screen.off('display-metrics-changed',displayChanged));
  textureEditor=new (require('./texture-editor.cjs').TextureEditorWindow)({BrowserWindow,dialog,url:new URL("texture-editor.html",startUrl).href,owner:()=>project&&!switching&&!closing&&bridge&&!bridge.closed?assets:null});
  mxEditor=new (require('./mx-editor.cjs').MxEditorWindow)({BrowserWindow,dialog,url:new URL('mx-editor.html',startUrl).href,owner:()=>project&&!switching&&!closing&&bridge&&!bridge.closed?assets:null});
  ipcMain.handle('stratum:mx-editor',(e,action,args)=>mxEditor.action(e,action,args));
  ipcMain.handle('stratum:texture-editor',(e,action,args)=>textureEditor.action(e,action,args));
  ipcMain.handle('stratum:environment',async(e,action,value)=>{
    sender(e);requireStable();
    if(!project||!environmentState||viewportTransition()||!bridge||bridge.closed)throw Error('Connect the editor to edit environment lighting.');
    if(action==='get')return environmentState;
    if(action!=='apply'||environmentBusy||assets.operationBusy)throw Error('Wait for the current editor operation to finish.');
    const owner=bridge,active=project,previous=environmentState.value;
    const next=environment.settings(value,active.id);
    environmentBusy=true;
    try{
      if(next.texture){
        const asset=await assets.native('resolve',{id:next.texture});
        if(!environment.isHdri(asset))throw Error('Choose a 2:1 latitude-longitude HDR texture.');
      }
      await owner.request('environment',next);
      try{environment.write(active,next);}
      catch(error){await owner.request('environment',previous).catch(e=>log(e.message));throw error;}
      environmentState={value:next,warning:''};
      mxEditor.environmentChanged();
      return environmentState;
    }finally{environmentBusy=false;}
  });
  ipcMain.handle('stratum:assets',(e,command,args)=>{
    sender(e);requireStable();
    if(!project||!assets||!bridge||bridge.closed)throw new Error('Asset registry unavailable');
    // Legacy material authoring is retired until the MaterialX replacement is installed.
    if(['openMaterialEditor','material','updateMaterial','importMaterialX','exportMaterialX'].includes(command))throw Error('Legacy Material Editor retired; MaterialX migration pending');
    if(command==='openTextureEditor'||command==='openMaterialXEditor'){
      return (command==='openTextureEditor'?textureEditor:mxEditor).open(args);
    }
    if(assetEditorOpen()&&!['list','preview','assign','instantiate','openLevel','importTexture','createMaterialX'].includes(command))
      throw Error('Close the asset editor before changing existing project assets');
    return assets.action(command,args);
  });
  ipcMain.handle('stratum:level',(e,command,args)=>{
    sender(e);requireStable();
    if(!project||!level||!bridge||bridge.closed)throw new Error('Level unavailable');
    if(command==='new'||command==='open')pendingDrag=undefined;
    return level.action(command,args);
  });
  ipcMain.handle('stratum:copy',(e,text)=>{sender(e);if(typeof text!=='string'||text.length>1024*1024)throw new Error('Invalid clipboard payload');clipboard.writeText(text);});
  ipcMain.handle('stratum:logs',e=>{sender(e);return logs.slice();});
  ipcMain.handle('stratum:window',(e,action)=>{sender(e);if(action==='minimize')win.minimize();else if(action==='maximize')win.isMaximized()?win.unmaximize():win.maximize();else if(action==='close')win.close();else if(action==='focusEditor'){win.webContents.focus();if(!switching&&bridge&&!bridge.closed)return bridge.request('hwndYieldInput');}else throw new Error('Invalid window action');});
  graphicsStore=new graphics.GraphicsStore(app.getPath('userData'));
  const saved=graphicsStore.read();desiredApi=graphics.initialApi(saved.api,process.env.STRATUM_GRAPHICS_API);graphicsWarning=saved.warning;
  ipcMain.handle('stratum:graphics',async(e,action,api)=>{
    sender(e);
    if(action==='get')return graphicsState();
    if(action!=='apply')throw new Error('Unknown graphics settings command');
    graphics.requireApi(api);requireStable();
    if(assetEditorOpen())throw Error('Close the asset editor before switching graphics API');
    if(starting||projectBusy||checkingClose||closing||assets?.operationBusy||environmentBusy)throw new Error('Wait for the current editor operation to finish');
    if(!fs.existsSync(graphics.bridgePath(root,nativeConfig,api)))throw new Error('Selected native bridge is not built. Build with -VulkanPreview first.');
    if(api===desiredApi&&bridge&&!bridge.closed&&activeApi===api){graphicsStore.write(api);graphicsWarning='';return {restart:false};}
    switching=true;
    try{
      if(project&&level){
        if(bridge&&!bridge.closed){
          await bridge.request('hwndSuspend');
          if(!await level.run(()=>level.canReplace()))return {cancelled:true};
        }else{
          const {response}=await dialog.showMessageBox(win,{type:'warning',title:'Native bridge offline',message:'The previous engine stopped. Unsaved changes cannot be recovered. Restart using the last saved level?',buttons:['Cancel','Restart from disk'],defaultId:0,cancelId:0});
          if(response!==1)return {cancelled:true};
        }
      }
      const previous=graphicsStore.read().api;graphicsStore.write(api);
      try{await graphics.stopBridge(bridge);}catch(error){try{graphicsStore.write(previous);}catch(e){log('Could not roll back graphics preference: '+e.message);}throw error;}
      desiredApi=api;graphicsWarning='';bridge=undefined;level=null;assets=null;activeApi=null;lastHwndConfig=undefined;pendingDrag=undefined;
      // Reload the editor UI only, retaining the selected project and window.
      // The native process has fully exited before the new one is started.
      pageLoading=true;++pageEpoch;switching=false;
      try{win.webContents.reload();}catch(error){pageLoading=false;throw error;}return {restart:true};
    }finally{switching=false;restoreSurface();}
  });
  projects=new ProjectStore(app.getPath('userData'));
  function activate(p){const first=!project;project=p;selectedParent=null;if(first)layout.enterEditor();projectWarning=projects.remember(p);win.setTitle(`${p.name} — Stratum Editor`);return {project,warning:projectWarning};}
  async function operation(fn){if(projectBusy)throw new Error('Project operation in progress.');projectBusy=true;try{return await fn();}finally{projectBusy=false;}}
  function requireManager(){if(project)throw new Error('Close the current project first.');}
  ipcMain.handle('stratum:project',async(e,action,arg)=>{sender(e);requireStable();
    if(action==='current')return {project,warning:projectWarning};
    if(action==='list')return projects.list();
    return operation(async()=>{
      if(environmentBusy)throw Error('Wait for environment settings to finish saving.');
      if(starting)throw new Error('Wait for engine startup to finish');
      if(action==='create'){requireManager();projectName(arg?.name);if(typeof arg?.description!=='string'||arg.description.length>2000)throw new Error('Invalid description');if(!selectedParent){const d=await dialog.showOpenDialog(win,{title:'Choose parent folder for new project',properties:['openDirectory','createDirectory']});if(d.canceled)return null;selectedParent=d.filePaths[0];}return activate(createProject(selectedParent,arg));}
      if(action==='chooseLocation'){requireManager();const d=await dialog.showOpenDialog(win,{title:'Choose project location',defaultPath:selectedParent||app.getPath('documents'),properties:['openDirectory','createDirectory']});if(d.canceled)return null;selectedParent=d.filePaths[0];return selectedParent;}
      if(action==='browse'){requireManager();const d=await dialog.showOpenDialog(win,{title:'Open Stratum project',properties:['openFile'],filters:[{name:'Stratum project',extensions:['stratum']}]});return d.canceled?null:activate(readProject(d.filePaths[0]));}
      if(action==='open'){requireManager();return activate(projects.openRecent(arg));}
      if(action==='remove'){requireManager();projects.remove(arg);return projects.list();}
      if(action==='settings'){if(!project)throw new Error('No open project.');return activate(updateProject(project,arg));}
      if(action==='reveal'){if(!project)throw new Error('No open project.');const current=readProject(project.manifestPath);if(current.id!==project.id)throw new Error('Project identity changed.');const err=await shell.openPath(current.root);if(err)throw new Error(err);return null;}
      if(action==='close'){if(assetEditorOpen())throw Error('Close the asset editor first');if(starting)throw new Error('Wait for engine startup to finish');if(!project)return true;if(level&&!bridge?.closed&&!await level.run(()=>level.canReplace()))return false;level=null;assets=null;project=null;selectedParent=null;projectWarning='';try{await starting;}catch{}if(bridge)await graphics.stopBridge(bridge);bridge=undefined;activeApi=null;logs=[];win.setTitle('Stratum — Project Manager');layout.enterManager();return true;}
      throw new Error('Unknown project command');
    });
  });
  win.setTitle('Stratum — Project Manager');
  if(qa){activate(qa.project);if(qa.result)win.webContents.once('did-finish-load',()=>{
    require('./qa-production.cjs').productionQA(win,()=>bridge,qa.result,desiredApi).then(async()=>{closing=true;await graphics.stopBridge(bridge);app.exit(0);}).catch(async error=>{closing=true;log(error.message);try{await graphics.stopBridge(bridge);}finally{app.exit(1);}});
  });}
  win.once('ready-to-show',()=>win.show());win.loadURL(startUrl).catch(e=>{log(e.message);app.quit();});
  win.on('close',e=>{
    if(textureEditor.active||mxEditor.active){e.preventDefault();(textureEditor.active?textureEditor:mxEditor).window.focus();return;}
    if(assetEditorOpen()){e.preventDefault();return;}
    if(switching||starting||environmentBusy){e.preventDefault();return;}
    if(closing||!level||bridge?.closed){closing=true;return;}
    e.preventDefault();
    if(checkingClose)return;
    checkingClose=true;
    level.run(()=>level.canReplace()).then(async ok=>{
      if(!ok)return;
      closing=true;
      try{await graphics.stopBridge(bridge);}catch(error){closing=false;throw error;}
      win?.close();
    }).catch(error=>dialog.showErrorBox('Cannot close level',error.message)).finally(()=>{checkingClose=false;restoreSurface();});
  });
  win.on('closed',()=>win=undefined);
});
app.on('window-all-closed',()=>app.quit());
app.on('before-quit',e=>{if(switching||starting){e.preventDefault();return;}if(closing||!win||!level||bridge?.closed)return;e.preventDefault();win.close();});
}
