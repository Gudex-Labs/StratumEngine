'use strict';
const {app,BrowserWindow,ipcMain,session,clipboard,dialog,shell}=require('electron');
const path=require('node:path');const fs=require('node:fs');const {pathToFileURL}=require('node:url');const {Bridge}=require('./bridge.cjs');
const {ProjectStore,createProject,readProject,updateProject,projectName}=require('./projects.cjs');
let project=null,projects,projectBusy=false,projectWarning='',selectedParent=null;
const {Assets}=require('./assets.cjs');
const {LevelSession}=require('./levels.cjs');
const {ProjectWindowLayout}=require('./project-window.cjs');
let layout;
const root=path.resolve(__dirname,'../../..');const dev=process.env.STRATUM_EDITOR_DEV==='1';
const startUrl=dev?'http://127.0.0.1:5176/':pathToFileURL(path.join(__dirname,'../dist/index.html')).href;
let win,bridge,starting,level,assets,closing=false,checkingClose=false,framePending=false;let logs=[];
function log(line){logs.push(String(line).slice(0,16000));if(logs.length>300)logs.shift();}
function sender(e){if(!win||e.sender!==win.webContents||!e.senderFrame||e.senderFrame!==win.webContents.mainFrame||e.senderFrame.url!==startUrl)throw new Error('Untrusted IPC sender');}
async function connect(){
  if(!project)throw new Error('Open a project first.');
  if(starting)return starting;if(bridge&&!bridge.closed&&level)return bridge.ready;
  const config=process.env.STRATUM_NATIVE_CONFIG==='Debug'?'Debug':'Release';const exe=path.join(root,'out','windows-msvc','bin',config,'StratumEditorBridge.exe');
  if(!fs.existsSync(exe))throw new Error('Native bridge not built. Build StratumEditorBridge first.');
  const b=new Bridge(exe,[],{cwd:path.dirname(exe)});bridge=b;b.on('log',log);b.on('offline',log);starting=b.ready.then(async r=>{if(r.protocol!==1||r.version!=='0.1.0-editor.p6'){b.fail(new Error('Bridge version mismatch'));throw new Error('Bridge version mismatch; rebuild native target');}const active=project;const opened=new LevelSession(active,b,dialog,win);try{await opened.initialize();const content=new Assets(active,b,opened,dialog,win,shell);await content.initialize();if(project?.id!==active.id)throw new Error('Project changed during startup');level=opened;assets=content;return r;}catch(error){await b.close();throw error;}}).finally(()=>starting=undefined);return starting;
}
const allowed=new Set(['status','objects','shaders','shader','capture','frame']);
function validate(method,params){
  if(!allowed.has(method))throw new Error('Unknown command');
  if(method==='shader'){if(!['scene.vert','scene.frag','present.vert','present.frag'].includes(params?.name))throw new Error('Invalid shader');return {name:params.name};}
  if(method==='frame'){
    const {mode,ortho,width,height,camera}=params||{};
    const vec=v=>Array.isArray(v)&&v.length===3&&v.every(n=>typeof n==='number'&&Number.isFinite(n)&&Math.abs(n)<=100000);
    if(!['lit','unlit','wireframe'].includes(mode)||typeof ortho!=='boolean'||!Number.isInteger(width)||!Number.isInteger(height)||width<16||height<16||width>1280||height>960||width*height>518400||!vec(camera?.eye)||!vec(camera?.target)||!Number.isFinite(camera?.orthoHalfHeight)||camera.orthoHalfHeight<5||camera.orthoHalfHeight>5000)throw new Error('Invalid viewport request');
    const result={mode,ortho,width,height,camera:{eye:camera.eye,target:camera.target,orthoHalfHeight:camera.orthoHalfHeight}};
    if(params.viewport!==undefined){const v=params.viewport;
      if(!vec(v?.up)||v.up.some(n=>Math.abs(n)>1)||!Number.isFinite(v.fov)||v.fov<25||v.fov>100||typeof v.showGrid!=='boolean')throw new Error('Invalid viewport options');
      result.viewport={up:v.up,fov:v.fov,showGrid:v.showGrid};
    }return result;
  }
  if(method==='capture'){if(!['lit','unlit','wireframe'].includes(params?.mode)||typeof params?.ortho!=='boolean')throw new Error('Invalid capture request');return {mode:params.mode,ortho:params.ortho};}
  return {};
}
app.setName('Stratum Editor');if(!app.requestSingleInstanceLock()){app.quit();}else{
app.on('second-instance',()=>{if(win){if(win.isMinimized())win.restore();win.focus();}});
app.whenReady().then(()=>{
  session.defaultSession.setPermissionRequestHandler((_wc,_permission,cb)=>cb(false));session.defaultSession.setPermissionCheckHandler(()=>false);
  session.defaultSession.webRequest.onHeadersReceived((details,cb)=>{const headers=details.responseHeaders||{};if(details.resourceType==='mainFrame'){headers['Content-Security-Policy']=[`default-src 'self'; script-src 'self'${dev?" 'unsafe-inline'":''}; style-src 'self'${dev?" 'unsafe-inline'":" 'unsafe-inline'"}; img-src 'self' data:; connect-src 'self'${dev?' ws://127.0.0.1:5176':''}; object-src 'none'; frame-src 'none'; base-uri 'none'`];}cb({responseHeaders:headers});});
  win=new BrowserWindow({width:1280,height:720,minWidth:1024,minHeight:650,show:false,frame:false,backgroundColor:'#171717',webPreferences:{preload:path.join(__dirname,'preload.cjs'),contextIsolation:true,nodeIntegration:false,sandbox:true}});
  layout=new ProjectWindowLayout(win);
  win.webContents.setWindowOpenHandler(()=>({action:'deny'}));win.webContents.on('will-navigate',(e,url)=>{if(url!==startUrl)e.preventDefault();});
  ipcMain.handle('stratum:connect',async e=>{sender(e);return connect();});
  ipcMain.handle('stratum:request',async(e,m,p)=>{sender(e);const args=validate(m,p);if(!project)throw new Error('Project unavailable');if(!bridge||bridge.closed)throw new Error('Native bridge offline; use Reconnect');if(m!=='frame')return bridge.request(m,args);
    if(framePending)throw new Error('Viewport frame already pending');
    framePending=true;try{const f=await bridge.request(m,args);return {...f,rgba:new Uint8Array(f.rgba)};}finally{framePending=false;}});
  ipcMain.handle('stratum:assets',(e,command,args)=>{
    sender(e);
    if(!project||!assets||!bridge||bridge.closed)throw new Error('Asset registry unavailable');
    return assets.action(command,args);
  });
  ipcMain.handle('stratum:level',(e,command,args)=>{
    sender(e);
    if(!project||!level||!bridge||bridge.closed)throw new Error('Level unavailable');
    return level.action(command,args);
  });
  ipcMain.handle('stratum:copy',(e,text)=>{sender(e);if(typeof text!=='string'||text.length>1024*1024)throw new Error('Invalid clipboard payload');clipboard.writeText(text);});
  ipcMain.handle('stratum:logs',e=>{sender(e);return logs.slice();});
  ipcMain.handle('stratum:window',(e,action)=>{sender(e);if(action==='minimize')win.minimize();else if(action==='maximize')win.isMaximized()?win.unmaximize():win.maximize();else if(action==='close')win.close();else throw new Error('Invalid window action');});
  projects=new ProjectStore(app.getPath('userData'));
  function activate(p){const first=!project;project=p;selectedParent=null;if(first)layout.enterEditor();projectWarning=projects.remember(p);win.setTitle(`${p.name} — Stratum Editor`);return {project,warning:projectWarning};}
  async function operation(fn){if(projectBusy)throw new Error('Project operation in progress.');projectBusy=true;try{return await fn();}finally{projectBusy=false;}}
  function requireManager(){if(project)throw new Error('Close the current project first.');}
  ipcMain.handle('stratum:project',async(e,action,arg)=>{sender(e);
    if(action==='current')return {project,warning:projectWarning};
    if(action==='list')return projects.list();
    return operation(async()=>{
      if(action==='create'){requireManager();projectName(arg?.name);if(typeof arg?.description!=='string'||arg.description.length>2000)throw new Error('Invalid description');if(!selectedParent){const d=await dialog.showOpenDialog(win,{title:'Choose parent folder for new project',properties:['openDirectory','createDirectory']});if(d.canceled)return null;selectedParent=d.filePaths[0];}return activate(createProject(selectedParent,arg));}
      if(action==='chooseLocation'){requireManager();const d=await dialog.showOpenDialog(win,{title:'Choose project location',defaultPath:selectedParent||app.getPath('documents'),properties:['openDirectory','createDirectory']});if(d.canceled)return null;selectedParent=d.filePaths[0];return selectedParent;}
      if(action==='browse'){requireManager();const d=await dialog.showOpenDialog(win,{title:'Open Stratum project',properties:['openFile'],filters:[{name:'Stratum project',extensions:['stratum']}]});return d.canceled?null:activate(readProject(d.filePaths[0]));}
      if(action==='open'){requireManager();return activate(projects.openRecent(arg));}
      if(action==='remove'){requireManager();projects.remove(arg);return projects.list();}
      if(action==='settings'){if(!project)throw new Error('No open project.');return activate(updateProject(project,arg));}
      if(action==='reveal'){if(!project)throw new Error('No open project.');const current=readProject(project.manifestPath);if(current.id!==project.id)throw new Error('Project identity changed.');const err=await shell.openPath(current.root);if(err)throw new Error(err);return null;}
      if(action==='close'){if(!project)return true;if(level&&!bridge?.closed&&!await level.run(()=>level.canReplace()))return false;level=null;assets=null;project=null;selectedParent=null;projectWarning='';try{await starting;}catch{}if(bridge&&!bridge.closed)await bridge.close();bridge=undefined;logs=[];win.setTitle('Stratum — Project Manager');layout.enterManager();return true;}
      throw new Error('Unknown project command');
    });
  });
  win.setTitle('Stratum — Project Manager');
  win.once('ready-to-show',()=>win.show());win.loadURL(startUrl).catch(e=>{log(e.message);app.quit();});
  win.on('close',e=>{
    if(closing||!level||bridge?.closed)return;
    e.preventDefault();
    if(checkingClose)return;
    checkingClose=true;
    level.run(()=>level.canReplace()).then(async ok=>{
      if(!ok)return;
      await bridge.close();
      closing=true;
      win?.close();
    }).catch(error=>dialog.showErrorBox('Cannot close level',error.message)).finally(()=>checkingClose=false);
  });
  win.on('closed',()=>win=undefined);
});
app.on('window-all-closed',()=>app.quit());
app.on('before-quit',e=>{if(closing||!win||!level||bridge?.closed)return;e.preventDefault();win.close();});
}
