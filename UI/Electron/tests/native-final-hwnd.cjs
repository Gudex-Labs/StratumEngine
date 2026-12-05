'use strict';
// Long soak on the actual native production bridge. Electron hosts a real HWND.
const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path');
const {app,BrowserWindow,screen}=require('electron');const {setTimeout:delay}=require('node:timers/promises');
const {Bridge}=require('../desktop/bridge.cjs');const {descriptor}=require('../desktop/hwnd-presentation.cjs');const {summarizeSwaps}=require('./qa-metrics.cjs');
const root=path.resolve(__dirname,'../../..'),vulkan=process.argv.includes('--vulkan');
const output=process.env.STRATUM_FINAL_HWND_DIR;if(!output)throw new Error('STRATUM_FINAL_HWND_DIR required');
const exe=path.join(root,'out/windows-msvc/bin/Release',vulkan?'StratumEditorBridgeVulkan.exe':'StratumEditorBridge.exe');
const scene=JSON.parse(fs.readFileSync(path.join(root,'examples/ViewportValidation/Maps/Untitled.stratumscene')));
const project=JSON.parse(fs.readFileSync(path.join(root,'examples/ViewportValidation/ViewportValidation.stratum'))).id;
const presets=[{name:'low',scale:.75,aa:'off',shadowSize:1024},{name:'medium',scale:1,aa:'fxaa',shadowSize:2048},{name:'high',scale:1,aa:'msaa4',shadowSize:2048}];
async function run(){
 assert.equal(process.platform,'win32');fs.mkdirSync(output,{recursive:true});const summaries=[];
 const d=screen.getPrimaryDisplay(),area=d.workArea,scale=d.scaleFactor;
 const width=Math.min(Math.round(960/scale),area.width-80),height=Math.min(Math.round(540/scale),area.height-100);assert.ok(width>=320&&height>=180);
 for(const p of presets){
  const win=new BrowserWindow({x:area.x+20,y:area.y+20,width:width+40,height:height+60,frame:false,show:false,transparent:true,backgroundColor:'#00000000'});
  let b;try{
   await win.loadURL('data:text/html,<body style="background:transparent"></body>');win.show();win.focus();
   b=new Bridge(exe,[],{cwd:path.dirname(exe),env:{...process.env,STRATUM_HWND_PARENT:descriptor(win,process.pid),STRATUM_HWND_BENCH_FILE:'record',...(vulkan?{STRATUM_VULKAN_VALIDATION:'1'}:{})}});
   const ready=await b.ready;assert.equal(ready.backend,'hwnd');assert.equal(ready.version,vulkan?'0.1.0-editor.hwnd.8-vulkan.1':'0.1.0-editor.hwnd.8');assert.equal(ready.graphicsApi,vulkan?'Vulkan':'OpenGL');
   const loaded=await b.request('world',{command:'load',args:{project,scene}});assert.equal(loaded.entities.length,scene.entities.length);
   const ack=await b.request('hwndConfigure',{fps:60,vsync:false,paused:false,renderScale:p.scale,surface:{left:20,top:30,right:20+width,bottom:30+height,visible:true,occlusions:[],generation:1},
    editor:{projection:'perspective',selection:loaded.entities.map(e=>e.id),tool:'select',space:'world',snap:0,brushMode:'object',brushIndex:0,speed:1,showStats:false,gameView:true,focus:null,reset:0,focusRequest:1,modal:false,popup:false,fov:51},
    frame:{mode:'lit',aa:p.aa,exposure:0,previewLighting:true,shadowSize:p.shadowSize,sky:true,viewport:{fov:51,showGrid:false}}});assert.equal(ack.suspended,false);
   let rows,status;const deadline=Date.now()+240000;while(Date.now()<deadline){await delay(250);status=await b.request('hwndStatus');assert.equal(status.stats.errors,0);assert.equal(status.stats.framebufferReadBytes,0);if(status.benchmark){rows=status.benchmark;break;}}
   assert.ok(rows,'Native 1000-swap benchmark timed out');const stats=summarizeSwaps(rows);assert.equal(status.surface.inputOverflows,0);assert.equal(b.pending.size,0);
   const result={profile:p,gameView:true,grid:false,fpsCap:60,vsync:false,ready,requestedDIP:[width,height],dpiScale:scale,stats,actualPipeline:rows.at(-1).pipeline,lighting:rows.at(-1).lighting,camera:status.camera};
   fs.writeFileSync(path.join(output,p.name+'-samples.json'),JSON.stringify(rows));fs.writeFileSync(path.join(output,p.name+'.json'),JSON.stringify(result,null,2));summaries.push(result);
   await b.close();assert.equal(b.child.exitCode,0);console.log('PASS',p.name,stats.swapsPerSecond,'native swaps/s',stats.extent);
  }finally{if(b)await b.close();if(!win.isDestroyed())win.destroy();}
 }
 fs.writeFileSync(path.join(output,'summary.json'),JSON.stringify({result:'PASS',api:vulkan?'Vulkan':'OpenGL',summaries,note:'Three independent real bridge lifecycles; native swap cadence, not monitor scanout or input latency.'},null,2));
}
app.on('window-all-closed',()=>{});app.whenReady().then(run).then(()=>app.exit(0),e=>{console.error(e);app.exit(1);});
