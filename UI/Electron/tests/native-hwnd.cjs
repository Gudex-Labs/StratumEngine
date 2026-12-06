'use strict';
// Run as an Electron main script against the real Win32/WGL bridge.
const assert=require('node:assert/strict');
const fs=require('node:fs');
const path=require('node:path');
const {setTimeout:delay}=require('node:timers/promises');
const {app,BaseWindow,BrowserWindow,WebContentsView,desktopCapturer,screen,nativeImage}=require('electron');
const {Bridge}=require('../desktop/bridge.cjs');
const {descriptor}=require('../desktop/hwnd-presentation.cjs');
const {outlineMasks,countOrange,hasBothOutlines}=require('./hwnd-outline-qa.cjs');
const {directionalHdri}=require('./hdri-fixture.cjs');

const root=path.resolve(__dirname,'../../..');
const vulkan=process.argv.includes('--vulkan');
const exe=path.join(root,'out/windows-msvc/bin/Release',vulkan?'StratumEditorBridgeVulkan.exe':'StratumEditorBridge.exe');
const output=process.env.STRATUM_HWND_TEST_LOG;
const partitioned=process.argv.includes('--partitioned');
const transparent=process.argv.includes('--transparent-root')||(!partitioned&&!process.argv.includes('--opaque-root'));
const transparentContent=process.argv.includes('--transparent-content')||(!partitioned&&!process.argv.includes('--opaque-content'));
const production=transparent&&transparentContent&&!partitioned;
const diagnostic={attempts:[],log:[]};
if(!output)throw new Error('Set STRATUM_HWND_TEST_LOG to a local result file');

async function createWindow(){
  const area=screen.getPrimaryDisplay().workArea;
  assert.ok(area.width>=960&&area.height>=600,'HWND QA requires a visible 960x600 DIP desktop work area');
  const bounds={x:area.x+Math.floor((area.width-960)/2),y:area.y+Math.floor((area.height-600)/2),
    width:960,height:600,frame:false,show:false,
    ...(transparent?{transparent:true,backgroundColor:'#00000000'}:{backgroundColor:'#282828'})};
  if(!partitioned){
    const win=new BrowserWindow(bounds);
    const background=transparentContent?'transparent':'%23282828';
    await win.loadURL(`data:text/html,<body style="background:${background};color:white">Stratum HWND integration</body>`);
    return win;
  }
  const win=new BaseWindow(bounds);
  for(const [name,rect] of [
    ['Toolbar',{x:0,y:0,width:960,height:95}],
    ['Details',{x:670,y:95,width:290,height:377}],
    ['Content',{x:0,y:472,width:960,height:128}]
  ]){
    const view=new WebContentsView({webPreferences:{sandbox:true,contextIsolation:true}});
    win.contentView.addChildView(view);
    view.setBounds(rect);
    await view.webContents.loadURL('data:text/html,<body style="background:%23282828;color:white">'+name+'</body>');
    win.once('closed',()=>view.webContents.close());
  }
  return win;
}

// Map DIPs to the actual returned thumbnail, not to an assumed pixel size.
// The desktop capture can be downscaled by the OS/Electron.
async function captureViewport(win,suffix=""){
  const b=win.getContentBounds(),d=screen.getDisplayMatching(b);
  const rect={x:b.x+24,y:b.y+100,width:632,height:360};
  assert.ok(rect.x>=d.bounds.x&&rect.y>=d.bounds.y&&
    rect.x+rect.width<=d.bounds.x+d.bounds.width&&rect.y+rect.height<=d.bounds.y+d.bounds.height,
    'Expected the entire test viewport on one display');
  const sources=await desktopCapturer.getSources({types:['screen'],thumbnailSize:{width:Math.round(d.size.width*d.scaleFactor),height:Math.round(d.size.height*d.scaleFactor)}});
  const source=sources.find(s=>s.display_id===String(d.id))??
    (sources.length===1&&screen.getAllDisplays().length===1&&!sources[0].display_id?sources[0]:undefined);
  assert.ok(source,`No desktop capture for display ${d.id}; available display IDs: ${sources.map(s=>s.display_id).join(', ')}`);
  const shot=source.thumbnail;
  assert.ok(shot&&!shot.isEmpty(),'Expected the real desktop compositor capture');
  const size=shot.getSize(1),bitmap=shot.toBitmap({scaleFactor:1});
  assert.equal(bitmap.length,size.width*size.height*4,'Unexpected desktop bitmap stride');
  const sx=size.width/d.bounds.width,sy=size.height/d.bounds.height;
  const x=Math.round((rect.x-d.bounds.x)*sx),y=Math.round((rect.y-d.bounds.y)*sy);
  const right=Math.round((rect.x+rect.width-d.bounds.x)*sx),bottom=Math.round((rect.y+rect.height-d.bounds.y)*sy);
  const width=right-x,height=bottom-y;
  assert.ok(width>0&&height>0&&x>=0&&y>=0&&right<=size.width&&bottom<=size.height,'Invalid desktop capture crop');
  const pixels=Buffer.alloc(width*height*4);
  for(let row=0;row<height;row++)bitmap.copy(pixels,row*width*4,((y+row)*size.width+x)*4,((y+row)*size.width+right)*4);
  const crop=nativeImage.createFromBitmap(pixels,{width,height,scaleFactor:1});
  const file=output.replace(/\.json$/i,'')+suffix+'.png';
  fs.writeFileSync(file,crop.toPNG());
  const colors=new Set();
  for(let i=0;i<pixels.length;i+=4)colors.add(pixels.readUInt32LE(i)&0xffffff);
  const result={partitioned,transparent,transparentContent,scale:d.scaleFactor,displayId:d.id,displayBounds:d.bounds,
    windowBounds:b,thumbnailSize:size,crop:{x,y,width,height},focused:win.isFocused(),visible:win.isVisible(),file,
    colorCount:colors.size,visibleScene:colors.size>60,digest:require('node:crypto').createHash('sha256').update(pixels).digest('hex'),gpuFeatures:app.getGPUFeatureStatus()};
  Object.defineProperty(result,'pixels',{value:pixels}); // excluded from JSON
  return result;
}

// Compare the central scene, not the changing FPS HUD or corner axis.
function sceneChange(a,b){
  const {width,height}=a.crop;
  if(width!==b.crop.width||height!==b.crop.height)return 0;
  let changed=0,total=0;
  for(let y=Math.floor(height*.2);y<Math.floor(height*.8);y++){
    for(let x=Math.floor(width*.2);x<Math.floor(width*.8);x++){
      const i=(y*width+x)*4;
      if(Math.max(Math.abs(a.pixels[i]-b.pixels[i]),Math.abs(a.pixels[i+1]-b.pixels[i+1]),Math.abs(a.pixels[i+2]-b.pixels[i+2]))>12)changed++;
      total++;
    }
  }
  return changed/Math.max(1,total);
}

// Allow DWM/Chromium to settle. Never accept a missing or flat desktop image.
async function waitForVisibleScene(win,bridge,mode="lit",previous){
  let lastError;
  for(let i=0;i<10;i++){
    await delay(i===0?300:500);
    const status=await bridge.request('hwndStatus');
    diagnostic.lastStatus=status;
    try{
      const visual=await captureViewport(win,`-${mode}-${i+1}`);
      const changedFraction=previous?sceneChange(previous,visual):null;
      diagnostic.attempts.push({mode,visual,presented:status.stats.presented,changedFraction});
      if((!(production||app.commandLine.hasSwitch('disable-direct-composition'))||visual.visibleScene)&&
         status.stats.presented>3&&(!previous||changedFraction>.005))return visual;
    }catch(error){lastError=error;diagnostic.attempts.push({mode,error:String(error),presented:status.stats.presented});}
  }
  assert.fail(`Expected a visibly composed ${mode} scene after 10 desktop captures. ${lastError?String(lastError):'See RGB color counts and cropped screenshots in the result JSON.'}`);
}

async function run(){
  assert.equal(process.platform,'win32');
  const win=await createWindow();
  // This is a disposable QA window, not the editor. Desktop screenshots
  // must not be covered by PowerShell, notifications from ordinary windows,
  // or another application while the native child presents.
  win.setAlwaysOnTop(true);
  win.show();
  win.focus();
  const open=()=>new Bridge(exe,[],{cwd:path.dirname(exe),env:{...process.env,
    STRATUM_HWND_PARENT:descriptor(win,process.pid),...(vulkan?{STRATUM_VULKAN_VALIDATION:'1'}:{})}});
  const bridge=open(),log=diagnostic.log;
  bridge.on('log',value=>log.push(value));
  bridge.on('offline',value=>{diagnostic.lastBridgeExit=value;});
  let next,previewRoot;
  try{
    const ready=await bridge.ready;assert.equal(ready.backend,'hwnd');assert.equal(ready.version,vulkan?'0.1.0-editor.hwnd.8-vulkan.1':'0.1.0-editor.hwnd.8');assert.equal(ready.graphicsApi,vulkan?'Vulkan':'OpenGL');assert.equal(ready.graphicsContract,1);assert.equal(ready.graphicsFeatures&63,vulkan?31:63);
    let generation=0;
    const configure=({occlusions=[],paused=false,renderScale=1,right=656,mode='lit',projection='perspective',selection=[],focusRequest=0,aa='off',exposure=0,previewLighting=true,shadowSize=1024,sky=true,gameView=false}={})=>bridge.request('hwndConfigure',{
      fps:60,vsync:false,paused,renderScale,surface:{left:24,top:100,right,bottom:460,visible:true,occlusions,generation:++generation},
      editor:{projection,selection,tool:'select',space:'world',snap:0,brushMode:'object',brushIndex:0,
        speed:1,showStats:true,gameView,focus:null,reset:0,focusRequest,modal:false,popup:occlusions.length>0,fov:51},
      frame:{mode,aa,exposure,previewLighting,shadowSize,sky,viewport:{fov:51,showGrid:true}}
    });
    await configure();
    const visual=await waitForVisibleScene(win,bridge);
    const first=await bridge.request('hwndStatus');
    diagnostic.first=first;
    assert.ok(first.stats.presented>3,'Expected swaps without per-frame RPC');
    assert.equal(first.stats.framebufferReadBytes,0);
    assert.equal(first.stats.errors,0);
    assert.equal(first.stats.debugHigh,0);
    assert.ok(first.stats.overlayTriangles>20);
    assert.equal(first.surface.doubleBuffered,true);
    assert.equal(first.surface.setWindowPos,1);
    assert.equal(first.surface.showWindow,1);
    assert.equal(first.dropTarget,true);
    if(production||app.commandLine.hasSwitch('disable-direct-composition'))assert.ok(visual.visibleScene,'Expected a visibly composed scene');
    assert.equal(first.stats.width,first.stats.drawableWidth);
    assert.equal(first.stats.height,first.stats.drawableHeight);
    assert.equal(first.surface.inputOverflows,0);
    if(production){
      await configure({mode:'wireframe'});
      const wire=await waitForVisibleScene(win,bridge,'wireframe',visual);
      diagnostic.wire=wire;
      assert.ok(wire.visibleScene,'Wireframe must also be visible on the desktop');
      assert.ok(sceneChange(visual,wire)>.005,'Changing native shading must visibly change the central scene, not just the HUD');
      for(const mode of ['unlit','normals','depth']){
        await configure({mode});
        let presented;
        for(let i=0;i<100;++i){await delay(30);const current=await bridge.request('hwndStatus');if(current.stats.mode===mode){presented=current.stats;break;}}
        assert.ok(presented,`Expected native ${mode} frame`);
        const image=await waitForVisibleScene(win,bridge,mode,visual);
        assert.ok(sceneChange(visual,image)>.005,`${mode} must visibly change the central scene`);
        diagnostic[mode]=image;
      }
      await configure({gameView:true});
      let game;
      for(let i=0;i<100;++i){await delay(30);const current=await bridge.request('hwndStatus');if(current.stats.mode==='lit'&&current.stats.overlayTriangles===0){game=current.stats;break;}}
      assert.ok(game&&game.draws>0,'Game View suppresses native overlays, not scene draws');
      await configure();
      let restored;
      for(let i=0;i<100;++i){await delay(30);const current=await bridge.request('hwndStatus');if(current.stats.mode==='lit'&&current.stats.overlayTriangles>0){restored=current.stats;break;}}
      assert.ok(restored,'Game View restores editor overlays');
    }
    // Real production presentation: wait for the requested pipeline revision to be rendered.
    const pipelineQA=[];
    for(const [aa,requested] of [['fxaa',1],['msaa2',2],['msaa4',4],['off',0]]){
      await configure({aa,exposure:aa==='off'?0:-.5});
      let observed;
      for(let i=0;i<100;++i){await delay(30);const next=await bridge.request('hwndStatus');const p=next.stats.pipeline;
        if(p?.requestedAA===requested&&p.exposureEV===(aa==='off'?0:-.5)){observed=next.stats;break;}}
      assert.ok(observed,'Expected a presented frame with requested AA');
      const p=observed.pipeline;
      assert.equal(p.sceneColor,'RGBA16F');assert.equal(p.displayColor,'SRGB8_ALPHA8');
      assert.ok(requested===0?p.activeAA===0:requested===1?p.activeAA===1:requested===2?[1,2].includes(p.activeAA):[1,2,4].includes(p.activeAA));
      assert.equal(p.samples,p.activeAA>1?p.activeAA:1);
      assert.equal(observed.errors,0);assert.equal(observed.framebufferReadBytes,0);
      pipelineQA.push(p);
    }
    diagnostic.pipelineQA=pipelineQA;
    diagnostic.lightingQA=[];
    for(const [enabled,shadowSize,sky] of [[true,2048,false],[true,0,true],[false,0,false],[true,1024,true]]){
      await configure({previewLighting:enabled,shadowSize,sky});
      let observed;
      for(let i=0;i<100;++i){await delay(30);const next=await bridge.request('hwndStatus');const l=next.stats.lighting;
        if(l?.enabled===enabled&&l.shadowSize===shadowSize&&l.sky===sky&&l.cascadeCount===(shadowSize&&enabled?3:0)&&l.gpuTimerIncludesShadows===true){observed=next.stats;break;}}
      assert.ok(observed,'Expected actual presented lighting settings');
      assert.equal(observed.errors,0);assert.equal(observed.framebufferReadBytes,0);
      diagnostic.lightingQA.push(observed.lighting);
    }
    await assert.rejects(bridge.request('capture'),/HWND presentation only/);
    await assert.rejects(bridge.request('hwndFrame'),/Unknown method/);
    const hit={left:35,top:110,right:155,bottom:225};
    await configure({occlusions:[hit]});
    await configure({occlusions:[hit]});
    await delay(80);
    const clipped=await bridge.request('hwndStatus');
    assert.equal(clipped.surface.clipUpdates,1);
    assert.equal(clipped.surface.setWindowPos,1);
    assert.equal(clipped.surface.showWindow,1);
    const pauseAck=await configure({paused:true,renderScale:.5,right:624});
    let scaled;
    for(let i=0;i<100;++i){
      await delay(30);
      const state=await bridge.request('hwndStatus');
      diagnostic.pauseLastStatus=state;
      if(state.camera?.configuration===pauseAck.configuration&&state.camera.presented===state.stats.presented){scaled=state;break;}
    }
    assert.ok(scaled,'Expected paused resize configuration to be presented');
    diagnostic.pauseBaseline=scaled;
    assert.equal(scaled.stats.width,Math.floor(scaled.stats.drawableWidth/2));
    assert.equal(scaled.surface.setWindowPos,2);
    assert.equal(scaled.targetExtentChanges,2);
    diagnostic.pauseSamples=[];
    for(let i=0;i<3;++i){
      await delay(100);
      const state=await bridge.request('hwndStatus');
      diagnostic.pauseSamples.push(state);
      assert.equal(state.stats.presented,scaled.stats.presented,
        'Paused viewport must not present extra idle frames after the resize frame');
    }
    await bridge.request('hwndSuspend');
    assert.equal((await bridge.request('hwndStatus')).surface.showWindow,2);
    await configure();
    await delay(80);
    assert.equal((await bridge.request('hwndStatus')).surface.showWindow,3);
    // Real production camera regression, after the unchanged visual checks.
    const world=(command,args={})=>bridge.request('world',{command,args});
    const {randomUUID}=require('node:crypto');
    let previewProject;
    previewRoot=fs.mkdtempSync(path.join(require('node:os').tmpdir(),'stratum-material-'));
    previewProject=require('../desktop/projects.cjs').createProject(previewRoot,{name:'Material QA',description:''});
    await world('new',{id:randomUUID(),project:previewProject.id,name:'Camera QA'});
    const a=(await world('create',{name:'Left cube',primitive:'cube'})).affected;
    const b=(await world('create',{name:'Right cube',primitive:'cube'})).affected;
    await world('transform',{id:a,position:[-300,0,0]});
    await world('transform',{id:b,position:[500,0,0]});
    // Require a camera snapshot from an actual swap of the requested configuration.
    // Never use a live "focusing=false" flag with a previous animation frame.
    const waitCamera=async(name,configuration,predicate)=>{
      const report={name,configuration,attempts:0};
      (diagnostic.cameraWaits??=[]).push(report);
      for(let i=0;i<100;++i){
        await delay(30);
        const state=await bridge.request('hwndStatus'),camera=state.camera;
        report.attempts=i+1;report.lastCamera=camera;report.lastPresented=state.stats.presented;
        if(camera?.frame&&camera.configuration>=configuration&&camera.presented===state.stats.presented&&
          !camera.focusing&&predicate(camera))return camera;
      }
      assert.fail(`Native camera did not present expected state: ${name}, configuration ${configuration}. Last camera: ${JSON.stringify(report.lastCamera)}`);
    };
    const requestCamera=async(name,options,predicate)=>{
      const ack=await configure(options);
      assert.ok(Number.isSafeInteger(ack.configuration)&&ack.configuration>0,'Missing native configuration acknowledgement');
      return waitCamera(name,ack.configuration,predicate);
    };
    const initial=await requestCamera('initial perspective',{},c=>c.projection==='perspective');
    diagnostic.cameraQA={initial};
    const top=await requestCamera('focus top',{projection:'top',selection:[a,b],focusRequest:1},
      c=>c.projection==='top'&&Math.abs(c.frame.target[0]-100)<.1&&c.frame.orthoHalfHeight>500);
    diagnostic.cameraQA.top=top;
    assert.ok(top.up.every((v,i)=>v===[1,0,0][i]),"Exact top camera up (including signed zero)");
    diagnostic.cameraQA.front=await requestCamera('focus front',{projection:'front',selection:[a,b],focusRequest:2},
      c=>c.projection==='front'&&Math.abs(c.frame.target[0]-100)<.1&&c.up[2]===1);
    const restored=await requestCamera('restore perspective',{projection:'perspective',selection:[a,b],focusRequest:2},
      c=>c.projection==='perspective'&&JSON.stringify(c.frame)===JSON.stringify(initial.frame));
    diagnostic.cameraQA.restored=restored;
    assert.deepEqual(restored.frame,initial.frame);
    const restoredTop=await requestCamera('restore top',{projection:'top',selection:[a,b],focusRequest:2},
      c=>c.projection==='top'&&JSON.stringify(c.frame)===JSON.stringify(top.frame));
    assert.deepEqual(restoredTop.frame,top.frame);
    diagnostic.cameraQA.restoredTop=restoredTop;
    // Both real backends must present orange contours for two separated objects.
    // Use the exact presented camera, render extent and native projected edges.
    // Retain the original orange thresholds and >12 new pixels per object.
    if(production){
      const options={projection:'top',focusRequest:2,previewLighting:false,shadowSize:0,sky:false};
      const cameraMatches=c=>c.projection==='top'&&JSON.stringify(c.frame)===JSON.stringify(top.frame);
      const baselineCamera=await requestCamera('outline baseline',{...options,selection:[]},cameraMatches);
      const baselineStatus=await bridge.request('hwndStatus');
      assert.ok(baselineStatus.camera?.configuration===baselineCamera.configuration&&cameraMatches(baselineStatus.camera),'Baseline camera changed');
      assert.ok(baselineStatus.stats.draws>=2&&baselineStatus.stats.errors===0,'Expected two rendered cubes in baseline');
      const view={width:baselineStatus.stats.width,height:baselineStatus.stats.height,ortho:true,
        camera:baselineCamera.frame,viewport:{fov:51,up:baselineCamera.up,showGrid:true}};
      const geometry=await world('selectionOutlines',{ids:[a,b],view});
      diagnostic.selectionQA={view,geometry,baselineStatus,attempts:[]};
      // Camera and geometry are known before the selected frame; no pixels
      // from the actual contour are inferred or substituted by the CPU result.
      win.moveTop();win.focus();
      await delay(300);
      const baselineShot=await captureViewport(win,'-outline-baseline');
      const masks=outlineMasks(geometry,[a,b],view,baselineShot.crop);
      const baseline=countOrange(baselineShot,masks);
      Object.assign(diagnostic.selectionQA,{baseline,baselineVisual:baselineShot,regions:masks.map(({id,count,half})=>({id,count,half}))});
      const selectedCamera=await requestCamera('outline multi-select',{...options,selection:[a,b]},cameraMatches);
      let selected,shot;
      win.moveTop();win.focus();
      for(let i=0;i<10;i++){
        await delay(i===0?300:500);
        const status=await bridge.request('hwndStatus');
        assert.ok(status.camera?.configuration===selectedCamera.configuration&&cameraMatches(status.camera),'Selected camera changed');
        assert.ok(status.stats.draws>=2&&status.stats.errors===0,'Expected two rendered cubes in selected frame');
        assert.equal(status.stats.width,view.width);assert.equal(status.stats.height,view.height);
        shot=await captureViewport(win,`-outline-selected-${i+1}`);
        assert.deepEqual(shot.crop,baselineShot.crop,'Desktop capture crop changed during outline test');
        assert.deepEqual(shot.windowBounds,baselineShot.windowBounds,'QA window moved during outline test');
        assert.equal(shot.displayId,baselineShot.displayId,'QA display changed during outline test');
        selected=countOrange(shot,masks);
        diagnostic.selectionQA.attempts.push({selected,status,visual:shot});
        if(hasBothOutlines(baseline,selected))break;
      }
      Object.assign(diagnostic.selectionQA,{selected,file:shot?.file});
      assert.ok(hasBothOutlines(baseline,selected),`Expected orange outlines on both projected objects: ${JSON.stringify({baseline,selected,file:shot?.file,regions:diagnostic.selectionQA.regions,baselineOverlayTriangles:baselineStatus.stats.overlayTriangles,selectedOverlayTriangles:diagnostic.selectionQA.attempts.at(-1)?.status.stats.overlayTriangles})}`);
      // Simulate the real parent being minimized and restored; preserve the two IDs
      // and verify a newly presented frame with both visible outlines, not only a stale image.
      const beforeRestore=await bridge.request('hwndStatus');
      win.minimize();
      let hidden;
      for(let i=0;i<50;i++){await delay(60);hidden=await bridge.request('hwndStatus');if(hidden.suspended)break;}
      assert.equal(hidden?.suspended,true,'Native surface must suspend on parent minimization');
      assert.deepEqual(hidden.selection,[a,b],'Minimization must not clear native selection');
      win.restore();
      for(let i=0;i<50&&win.isMinimized();i++)await delay(60);
      assert.equal(win.isMinimized(),false,'QA parent did not restore');
      win.moveTop();win.focus();await delay(200);
      const recovery=await configure({...options,selection:[a,b]});
      await waitCamera('restored window',recovery.configuration,cameraMatches);
      const recovered=await bridge.request('hwndStatus');
      assert.equal(recovered.suspended,false);assert.deepEqual(recovered.selection,[a,b]);
      assert.ok(recovered.stats.presented>beforeRestore.stats.presented,'Recovery must present a new frame');
      let recoveryPixels;
      for(let i=0;i<10;i++){await delay(i===0?300:500);const image=await captureViewport(win,`-restore-outline-${i+1}`);
        assert.deepEqual(image.crop,baselineShot.crop,'Restored viewport crop changed');
        recoveryPixels=countOrange(image,masks);if(hasBothOutlines(baseline,recoveryPixels))break;}
      assert.ok(hasBothOutlines(baseline,recoveryPixels),'Restored window must show both original outlines');
      diagnostic.restoreQA={hidden,recovered,selection:recovered.selection,recoveryPixels};
    }
    if(vulkan){
      const center=(await world('create',{name:'Shared world pixel probe',primitive:'cube'})).affected;
      await world('transform',{id:center,position:[100,-120,0],scale:[2,2,2]});
      const old=(await world('get')).entities.find(e=>e.id===center).transform;
      await requestCamera('shared world top',{projection:'top',selection:[],focusRequest:2,previewLighting:false,shadowSize:0,sky:false},c=>c.projection==='top');
      const before=await waitForVisibleScene(win,bridge,'shared-world-before');
      await world('transform',{id:center,position:[100,120,0]});
      const moved=await waitForVisibleScene(win,bridge,'shared-world-moved',before);
      assert.notDeepEqual((await world('get')).entities.find(e=>e.id===center).transform,old);
      await world('undo');
      const restoredImage=await waitForVisibleScene(win,bridge,'shared-world-undo',moved);
      assert.deepEqual((await world('get')).entities.find(e=>e.id===center).transform,old);
      diagnostic.sharedWorldQA={before:before.digest,moved:moved.digest,restored:restoredImage.digest};
      // Real Vulkan offscreen preview in the production bridge; no alternate GL path.
      const asset=(command,args={})=>bridge.request('assets',{command,args});
      await asset('bind',{root:previewProject.root,project:previewProject.id});
      const fixtureDir=path.join(root,'tests','fixtures','textures');
      const imported=async name=>{const file=path.join(fixtureDir,name+'.png');const list=await asset('importTexture',{source:file,folder:''});const item=list.find(x=>x.path===name+'.stratumtexture');assert.ok(item&&!item.error);return item;};
      const imageA=await imported('Stage12-Albedo'),imageB=await imported('Stage12-Cyan');
      const snapshot=await world('get'),serialized=await world('export');
      const camera={yaw:-130,pitch:32,distance:350,panX:0,panY:0,lightYaw:-140,background:.03};
      const material={preset:'none',tint:[1,1,1]};
      const validate=require('./material-preview-contract.cjs').validateMaterialPreview;
      const {measurePreviewPixels,requireVisiblePreview,requireCenteredLitCube}=require('./material-preview-qa.cjs');
      diagnostic.materialPreviewSamples=[];
      const preview=async (mat=material,primitive='cube',view=camera)=>{
        const frame=validate(await bridge.request('materialThumbnail',{primitive,material:mat,camera:view}));
        assert.equal(frame.backend,'Vulkan');assert.equal(frame.width,384);assert.equal(frame.height,384);
        const bmp=Buffer.from(frame.url.split(',')[1],'base64');
        const file=output.replace(/\.json$/i,'')+`-material-${String(diagnostic.materialPreviewSamples.length+1).padStart(2,'0')}.bmp`;
        fs.writeFileSync(file,bmp);
        const metrics=measurePreviewPixels(bmp,frame.width,view.background);
        const result={digest:require('node:crypto').createHash('sha256').update(bmp).digest('hex'),...metrics,file};
        // Preserve real pixels and metrics even if a later assertion fails.
        diagnostic.materialPreviewSamples.push({primitive,material:mat,camera:view,...result});
        console.log(`Material preview ${diagnostic.materialPreviewSamples.length}: center RGB ${metrics.center.join(',')}, clear ${metrics.expectedBackground}, foreground ${(100*metrics.foreground/metrics.total).toFixed(1)}%, ${file}`);
        requireVisiblePreview(metrics);
        return result;
      };
      const control=await preview();requireCenteredLitCube(control);
      const aMat={...material,texture:imageA.id},bMat={...material,texture:imageB.id};
      const first=await preview(aMat),second=await preview(bMat);
      const defaults=imageA.texture.settings,changedSettings={...defaults,maxSize:32,mipmaps:0,filter:0,addressU:2,addressV:0,flipGreen:1};
      const updated=(await asset('updateTextureSettings',{id:imageA.id,settings:changedSettings,format:2})).find(x=>x.id===imageA.id);
      assert.deepEqual([updated.texture.gpuWidth,updated.texture.gpuHeight,updated.texture.mipLevels],[32,32,1]);
      const changed=await preview(aMat);assert.notEqual(changed.digest,first.digest,'Vulkan must sample the updated texture settings');
      await asset('updateTextureSettings',{id:imageA.id,settings:defaults,format:1});assert.equal((await preview(aMat)).digest,first.digest,'Vulkan restored sampler and texture data must restore pixels');
      console.log('PASS native Vulkan texture settings, resized data and restored GPU pixels');
      assert.notEqual(first.digest,control.digest);assert.notEqual(second.digest,control.digest);assert.notEqual(first.digest,second.digest,'Two imported images must not both resolve to the missing texture');
      assert.ok(second.center[1]>second.center[0]+20&&second.center[2]>second.center[0]+20,'Cyan texture must reach the Vulkan framebuffer');
      await assert.rejects(bridge.request('materialThumbnail',{primitive:'cube',graph:{version:1},camera}),/Legacy graph authoring retired/);
      const red=await preview({preset:'none',tint:[1,0,0]}),blue=await preview({preset:'none',tint:[0,0,1]});
      assert.ok(red.center[0]>red.center[2]+30&&blue.center[2]>blue.center[0]+30,'RGBA channel order in rendered BMP');
      assert.notEqual((await preview(aMat,'sphere')).digest,first.digest);assert.notEqual((await preview(aMat,'plane')).digest,first.digest);
      assert.notEqual((await preview(aMat,'cube',{...camera,yaw:20})).digest,first.digest);
      assert.notEqual((await preview(aMat,'cube',{...camera,distance:650})).digest,first.digest);
      assert.notEqual((await preview(aMat,'cube',{...camera,panX:25})).digest,first.digest);
      assert.notEqual((await preview(aMat,'cube',{...camera,lightYaw:60})).digest,first.digest);
      assert.notEqual((await preview(aMat,'cube',{...camera,background:.2})).digest,first.digest);
      await assert.rejects(bridge.request('materialThumbnail',{primitive:'cube',material:aMat,camera:{...camera,pitch:90}}),/Material view/);
      assert.equal((await preview(aMat)).digest,first.digest,'Preview recovers after an invalid request');
      await asset('trash',{path:imageB.path});const missing=await preview(bMat);assert.notEqual(missing.digest,second.digest);assert.notEqual(missing.digest,first.digest);
      assert.equal(await bridge.request('materialPreviewRelease'),true);
      assert.equal(await bridge.request('materialPreviewRelease'),true,'Release is idempotent');
      assert.equal((await preview(aMat)).digest,first.digest,'Closing/reopening preview recreates identical pixels');
      assert.equal(await bridge.request('materialPreviewRelease'),true);
      assert.deepEqual(await world('get'),snapshot);assert.deepEqual(await world('export'),serialized);
      const resumed=await bridge.request('hwndStatus');assert.equal(resumed.stats.errors,0);assert.equal(resumed.stats.debugHigh,0);assert.equal(resumed.stats.framebufferReadBytes,0);
      diagnostic.materialPreviewQA={backend:'Vulkan',size:384,control,first,second,missing,red,blue,samples:diagnostic.materialPreviewSamples,mainViewportReadBytes:resumed.stats.framebufferReadBytes};
      console.log('PASS native Vulkan material preview: texture pixels, tint, camera, release/reopen, World isolation and zero main viewport readback');
      // The upstream MaterialX Vulkan path must render real independent maps.
      const solidTga=(name,rgb)=>{const bytes=Buffer.alloc(18+4*4*4);bytes[2]=2;bytes.writeUInt16LE(4,12);bytes.writeUInt16LE(4,14);bytes[16]=32;bytes[17]=0x28;for(let i=18;i<bytes.length;i+=4)bytes.set([rgb[2],rgb[1],rgb[0],255],i);const file=path.join(previewRoot,name+'.tga');fs.writeFileSync(file,bytes);return file;};
      const mapNames=['MX-VK-Color','MX-VK-Roughness','MX-VK-Normal'],mapColors=[[220,30,10],[120,120,120],[128,128,255]],mapIds=[];
      for(let i=0;i<mapNames.length;i++){const list=await asset('importTexture',{folder:'',source:solidTga(mapNames[i],mapColors[i]),linear:i!==0});const item=list.find(x=>x.path===mapNames[i]+'.stratumtexture');assert.ok(item&&!item.error);mapIds.push(item.id);}
      const mxAsset=await asset('createMaterialX',{folder:''});const mxDocument=await asset('materialxRead',{id:mxAsset.id});
      const mxXml=`<materialx version="1.39">
  <image name="base_tex" type="color3"><input name="file" type="filename" value="${mapIds[0]}"/></image>
  <image name="rough_tex" type="float"><input name="file" type="filename" value="${mapIds[1]}"/></image>
  <image name="normal_tex" type="vector3"><input name="file" type="filename" value="${mapIds[2]}"/></image>
  <normalmap name="normal_map" type="vector3"><input name="in" type="vector3" nodename="normal_tex"/><input name="scale" type="float" value="0.8"/></normalmap>
  <standard_surface name="surface" type="surfaceshader">
    <input name="base_color" type="color3" nodename="base_tex"/>
    <input name="specular_roughness" type="float" nodename="rough_tex"/>
    <input name="normal" type="vector3" nodename="normal_map"/>
    <input name="metalness" type="float" value="0.7"/>
  </standard_surface>
  <surfacematerial name="material" type="material"><input name="surfaceshader" type="surfaceshader" nodename="surface"/></surfacematerial>
</materialx>`;
      await asset('materialxSave',{id:mxAsset.id,expectedXml:mxDocument.originalXml,xml:mxXml});
      diagnostic.materialXPreviewQA={samples:[],mapChanges:[]};
      const mxPreview=async(primitive='sphere',view=camera)=>{
        const frame=validate(await bridge.request('materialThumbnail',{primitive,materialx:mxAsset.id,camera:view}));
        assert.equal(frame.backend,'Vulkan');assert.equal(frame.execution,'materialx');assert.equal(frame.width,384);
        const pixels=Buffer.from(frame.url.split(',')[1],'base64');const file=output.replace(/\.json$/i,'')+`-mx-${String(diagnostic.materialXPreviewQA.samples.length+1).padStart(2,'0')}.bmp`;
        fs.writeFileSync(file,pixels);const metrics=measurePreviewPixels(pixels,384,view.background);diagnostic.materialXPreviewQA.samples.push({primitive,camera:view,compiled:frame.compiled,file,...metrics});
        console.log('MaterialX Vulkan preview',primitive,'compiled',frame.compiled,'center',metrics.center,file);requireVisiblePreview(metrics);return {pixels,compiled:frame.compiled,center:metrics.center};
      };
      const pixelDiff=(a,b)=>{let n=0;for(let i=54;i<a.length;i+=3)if(Math.max(Math.abs(a[i]-b[i]),Math.abs(a[i+1]-b[i+1]),Math.abs(a[i+2]-b[i+2]))>=3)n++;return n;};
      const firstMX=await mxPreview();assert.equal(firstMX.compiled,1);assert.ok(firstMX.center[0]>firstMX.center[2]+15,'Red MaterialX albedo must reach Vulkan');
      const repeatMX=await mxPreview();assert.equal(repeatMX.compiled,0);assert.deepEqual(repeatMX.pixels,firstMX.pixels);
      let previousMX=firstMX.pixels;
      for(const [i,rgb,min] of [[0,[10,30,220],200],[1,[245,245,245],20],[2,[220,128,200],200]]){
        await asset('reimportTexture',{id:mapIds[i],source:solidTga(mapNames[i],rgb)});const next=await mxPreview();assert.equal(next.compiled,0,'Reimport must not recreate MaterialX pipeline');const diff=pixelDiff(previousMX,next.pixels);diagnostic.materialXPreviewQA.mapChanges.push(diff);assert.ok(diff>min,`MaterialX Vulkan map ${i} changed only ${diff} pixels`);if(i===0)assert.ok(next.center[2]>next.center[0]+15,'Blue MaterialX albedo must reach Vulkan');previousMX=next.pixels;
      }
      const mxCube=await mxPreview('cube'),mxPlane=await mxPreview('plane');assert.equal(mxCube.compiled,0);assert.equal(mxPlane.compiled,0);assert.ok(pixelDiff(mxCube.pixels,mxPlane.pixels)>200);
      const mxRotated=await mxPreview('cube',{...camera,yaw:-90,pitch:30,lightYaw:-130});assert.equal(mxRotated.compiled,0);assert.ok(pixelDiff(mxCube.pixels,mxRotated.pixels)>200);
      await assert.rejects(bridge.request('materialThumbnail',{primitive:'cube',materialx:mxAsset.id,fragment:'void main(){}'}),/MaterialX asset ID/);
      await assert.rejects(bridge.request('materialThumbnail',{primitive:'cube',materialx:'invalid'}));
      await assert.rejects(bridge.request('materialThumbnail',{primitive:'cube',materialx:mxAsset.id,camera:{...camera,pitch:90}}));
      const recoveredMX=await mxPreview('cube');assert.equal(recoveredMX.compiled,0);assert.deepEqual(recoveredMX.pixels,mxCube.pixels);
      assert.equal(await bridge.request('materialPreviewRelease'),true);assert.equal(await bridge.request('materialPreviewRelease'),true);
      const reopenedMX=await mxPreview('cube');assert.equal(reopenedMX.compiled,1);assert.deepEqual(reopenedMX.pixels,mxCube.pixels);assert.equal(await bridge.request('materialPreviewRelease'),true);
      assert.deepEqual(await world('get'),snapshot);assert.deepEqual(await world('export'),serialized);
      const mxStatus=await bridge.request('hwndStatus');assert.equal(mxStatus.stats.errors,0);assert.equal(mxStatus.stats.debugHigh,0);assert.equal(mxStatus.stats.framebufferReadBytes,0);
      console.log('PASS native MaterialX Vulkan ShaderGen, independent map pixels, pipeline reuse, release/reopen and World isolation',diagnostic.materialXPreviewQA.mapChanges);
      const iblXml=`<materialx version="1.39"><standard_surface name="surface" type="surfaceshader"><input name="base_color" type="color3" value="0.6, 0.6, 0.6"/><input name="specular" type="float" value="0"/><input name="metalness" type="float" value="0"/></standard_surface><surfacematerial name="material" type="material"><input name="surfaceshader" type="surfaceshader" nodename="surface"/></surfacematerial></materialx>`;
      const previousIBLDoc=await asset('materialxRead',{id:mxAsset.id});
      await asset('materialxSave',{id:mxAsset.id,expectedXml:previousIBLDoc.originalXml,xml:iblXml});
      // +X cube face is visible, but its direct-light cosine is negative.
      // The all-diffuse, non-emissive surface can only be lit by the environment.
      const iblFrame=validate(await bridge.request('materialThumbnail',{primitive:'cube',materialx:mxAsset.id,camera:{...camera,yaw:0,pitch:0,distance:350,panX:0,panY:0,lightYaw:180,background:0}}));
      assert.equal(iblFrame.execution,'materialx');assert.equal(iblFrame.backend,'Vulkan');
      const iblRGB=measurePreviewPixels(Buffer.from(iblFrame.url.split(',')[1],'base64'),384,0).center;
      assert.ok(Math.min(...iblRGB)>25,`MaterialX Vulkan indirect diffuse lighting missing: ${iblRGB}`);
      diagnostic.materialXPreviewQA.indirectDiffuseRGB=iblRGB;
      const metallicIBL=iblXml.replace('name="metalness" type="float" value="0"','name="metalness" type="float" value="1"').replace('name="specular" type="float" value="0"','name="specular" type="float" value="1"');
      const diffuseIBLDoc=await asset('materialxRead',{id:mxAsset.id});
      await asset('materialxSave',{id:mxAsset.id,expectedXml:diffuseIBLDoc.originalXml,xml:metallicIBL});
      const metalFrame=validate(await bridge.request('materialThumbnail',{primitive:'cube',materialx:mxAsset.id,camera:{...camera,yaw:0,pitch:0,distance:350,panX:0,panY:0,lightYaw:180,background:0}}));
      assert.equal(metalFrame.backend,'Vulkan');assert.equal(metalFrame.execution,'materialx');
      const metalPixels=Buffer.from(metalFrame.url.split(',')[1],'base64');const metalRGB=measurePreviewPixels(metalPixels,384,0).center;
      assert.ok(Math.min(...metalRGB)>25&&pixelDiff(Buffer.from(iblFrame.url.split(',')[1],'base64'),metalPixels)>100,`MaterialX Vulkan metallic environment response missing: ${metalRGB}`);
      diagnostic.materialXPreviewQA.indirectMetallicRGB=metalRGB;
      console.log('PASS MaterialX Vulkan HDR specular environment on face without direct light',metalRGB);
      const currentIBLDoc=await asset('materialxRead',{id:mxAsset.id});
      await asset('materialxSave',{id:mxAsset.id,expectedXml:currentIBLDoc.originalXml,xml:previousIBLDoc.originalXml});
      assert.equal(await bridge.request('materialPreviewRelease'),true);
      console.log('PASS MaterialX Vulkan HDR diffuse irradiance on face without direct light',iblRGB);

      const {legacyDescriptor}=require('./legacy-descriptor-fixture.cjs');
      const descriptor=tint=>({preset:'none',tint});
      const resource=await legacyDescriptor(previewProject,asset,'VulkanDescriptorQA.stratummaterial',descriptor([1,0,0]),{create:true});assert.ok(resource&&!resource.error);
      // A valid Unlit frame may contain only a handful of colors. Do not
      // use the generic >60-color heuristic for this controlled solid-color
      // test. Verify the exact projected cube and two unchanged controls.
      const {graphProbeRegions,measureGraphProbe,matchesGraphProbe}=require('./hwnd-graph-qa.cjs');
      let graphCamera=await requestCamera('native graph scene',{mode:'unlit',projection:'top',selection:[],focusRequest:2,previewLighting:false,shadowSize:0,sky:false,gameView:true},c=>c.projection==='top'&&JSON.stringify(c.frame)===JSON.stringify(top.frame));
      const graphStatus=await bridge.request('hwndStatus');
      const graphView={width:graphStatus.stats.width,height:graphStatus.stats.height,ortho:true,camera:graphCamera.frame,viewport:{fov:51,up:graphCamera.up,showGrid:false}};
      const graphGeometry=await world('selectionOutlines',{ids:[center,a,b],view:graphView});
      diagnostic.baselineMaterialQA={view:graphView,geometry:graphGeometry,attempts:[]};
      let baselineShot,baselineMetrics,regions;
      const waitGraph=async(label,color,afterPresented,mode='unlit')=>{
        win.moveTop();win.focus();
        for(let i=0;i<10;i++){
          await delay(i===0?300:500);
          const status=await bridge.request('hwndStatus');
          const shot=await captureViewport(win,`-graph-${label}-${i+1}`);
          const sampleRegions=graphProbeRegions(graphGeometry,[center,a,b],graphView,shot.crop);
          const samples=measureGraphProbe(shot,sampleRegions);
          const attempt={label,status,visual:shot,regions:sampleRegions,samples};
          diagnostic.baselineMaterialQA.attempts.push(attempt);
          console.log(`Graph scene ${label}: RGB ${samples[0].rgb.join(',')}, target ${(100*samples[0][color]).toFixed(1)}%, colors ${shot.colorCount}, present ${status.stats.presented}, ${shot.file}`);
          assert.equal(status.stats.errors,0);assert.equal(status.stats.debugHigh,0);assert.equal(status.stats.framebufferReadBytes,0);
          assert.equal(status.camera?.configuration,graphCamera.configuration,'Graph probe camera configuration changed');
          assert.deepEqual(status.camera.frame,graphCamera.frame,'Graph probe camera moved');
          assert.equal(status.stats.width,graphView.width);assert.equal(status.stats.height,graphView.height);
          if(baselineShot){assert.deepEqual(shot.crop,baselineShot.crop);assert.deepEqual(shot.windowBounds,baselineShot.windowBounds);assert.equal(shot.displayId,baselineShot.displayId);assert.deepEqual(sampleRegions,regions);}
          if(status.stats.presented>afterPresented&&status.camera.presented===status.stats.presented&&status.stats.mode===mode&&status.stats.overlayTriangles===0&&status.stats.draws>=3&&matchesGraphProbe(samples,color,baselineMetrics))return {shot,samples,regions:sampleRegions,presented:status.stats.presented};
        }
        assert.fail(`Expected ${color} in the projected graph cube for ${label}; see per-region RGB, pipeline counters and desktop PNGs in ${output}`);
      };
      const baseline=await waitGraph('baseline','neutral',graphStatus.stats.presented);
      baselineShot=baseline.shot;baselineMetrics=baseline.samples;regions=baseline.regions;
      await world('component',{id:center,key:'mesh',action:'update',values:{previewMaterial:'none',tint:[1,0,0,1],materialAsset:resource.id}});
      const redResult=await waitGraph('red','red',baseline.presented);
      const linkedScene=await world('export');assert.equal((await legacyDescriptor(previewProject,asset,resource.path,descriptor([0,0,1]))).id,resource.id);
      const blueResult=await waitGraph('blue','blue',redResult.presented);
      assert.deepEqual(await world('export'),linkedScene,'Descriptor save does not edit the level');
      assert.equal((await legacyDescriptor(previewProject,asset,resource.path,descriptor([1,0,0]))).id,resource.id);
      const restoredResult=await waitGraph('red-restored','red',blueResult.presented);
      assert.equal((await bridge.request('hwndStatus')).stats.framebufferReadBytes,0);assert.deepEqual(await world('export'),linkedScene);
      Object.assign(diagnostic.baselineMaterialQA,{baseline:baseline.samples,red:redResult.samples,blue:blueResult.samples,restored:restoredResult.samples});
      console.log('PASS Vulkan baseline descriptor: projected scene red/blue/restored, unchanged reference cubes, linked save, no viewport readback');
      // MX.03c.2: real mixed Lit HWND scene. Keep the previously accepted
      // descriptor QA above unchanged. Two MaterialX draws must have independent
      // model/texture bindings even when ShaderGen produces identical GLSL.
      for(let i=0;i<3;i++)await asset('reimportTexture',{id:mapIds[i],source:solidTga(mapNames[i],mapColors[i])});
      const controlNames=['MX-VK-Control-Color','MX-VK-Control-Roughness','MX-VK-Control-Normal'],controlIds=[];
      for(let i=0;i<3;i++){
        const imported=await asset('importTexture',{folder:'',source:solidTga(controlNames[i],i===0?[10,30,220]:mapColors[i]),linear:i!==0});
        const item=imported.find(x=>x.path===controlNames[i]+'.stratumtexture');assert.ok(item&&!item.error);controlIds.push(item.id);
      }
      const controlMX=await asset('createMaterialX',{folder:''});
      let controlXml=mxXml;for(let i=0;i<3;i++)controlXml=controlXml.replace(mapIds[i],controlIds[i]);
      await asset('materialxSave',{id:controlMX.id,expectedXml:(await asset('materialxRead',{id:controlMX.id})).originalXml,xml:controlXml});
      const sourceA=(await asset('materialxGenerate',{id:mxAsset.id})).vulkan,sourceB=(await asset('materialxGenerate',{id:controlMX.id})).vulkan;
      const sharedShader=sourceA.vertex===sourceB.vertex&&sourceA.fragment===sourceB.fragment;
      await world('component',{id:center,key:'mesh',action:'update',values:{materialAsset:mxAsset.id}});
      await world('component',{id:a,key:'mesh',action:'update',values:{materialAsset:controlMX.id}});
      const mxSceneState=await world('export');
      const mxCamera=await requestCamera('MaterialX mixed Lit scene',{mode:'lit',projection:'top',selection:[],focusRequest:2,previewLighting:false,shadowSize:0,sky:false,gameView:true},c=>c.projection==='top'&&JSON.stringify(c.frame)===JSON.stringify(graphCamera.frame));
      diagnostic.materialXSceneQA={sharedShader,attempts:[],mapChanges:[]};
      const colorDominant=(sample,channel)=>sample.rgb[channel]>35&&sample.rgb.every((value,i)=>i===channel||sample.rgb[channel]>value+12);
      const regionDiff=(before,after,region)=>{
        assert.deepEqual(before.crop,after.crop);let changed=0,total=0;
        for(let y=region.top;y<region.bottom;y++)for(let x=region.left;x<region.right;x++){
          const i=(y*after.crop.width+x)*4;total++;
          if(Math.max(...[0,1,2].map(c=>Math.abs(before.pixels[i+c]-after.pixels[i+c])))>=3)changed++;
        }
        return {changed,total,fraction:changed/total};
      };
      const mxWait=async(label,ids,geometry,view,camera,expectedDraws,after,predicate)=>{
        for(let attempt=0;attempt<10;attempt++){
          await delay(attempt===0?300:500);const status=await bridge.request('hwndStatus');
          const shot=await captureViewport(win,`-mx-scene-${label}-${attempt+1}`),regions=graphProbeRegions(geometry,ids,view,shot.crop),samples=measureGraphProbe(shot,regions);
          const info={label,scene:status.stats.materialXScene,presented:status.stats.presented,samples,file:shot.file};diagnostic.materialXSceneQA.attempts.push(info);
          assert.equal(status.stats.errors,0);assert.equal(status.stats.debugHigh,0);assert.equal(status.stats.framebufferReadBytes,0);
          if(status.stats.presented>after&&status.camera?.configuration===camera.configuration&&status.camera.presented===status.stats.presented&&status.stats.mode==='lit'&&status.stats.overlayTriangles===0&&status.stats.materialXScene?.draws===expectedDraws&&status.stats.materialXScene.failures===0&&predicate({shot,regions,samples,status}))return {shot,regions,samples,status};
        }
        assert.fail(`MaterialX scene probe failed: ${label}; see projected pixels, draw/pipeline counters and PNGs in ${output}`);
      };
      const mxIds=[center,a,b];
      const firstSceneMX=await mxWait('mixed-red',mxIds,graphGeometry,graphView,mxCamera,2,0,p=>colorDominant(p.samples[0],0)&&colorDominant(p.samples[1],2));
      assert.equal(firstSceneMX.status.stats.materialXScene.pipelines,sharedShader?1:2,'Identical shader source must share one Vulkan pipeline');
      let lastSceneMX=firstSceneMX;
      for(const [i,rgb,channel] of [[0,[10,220,30],1],[1,[245,245,245],1],[2,[220,128,200],1]]){
        await asset('reimportTexture',{id:mapIds[i],source:solidTga(mapNames[i],rgb)});
        const prior=lastSceneMX;
        const updated=await mxWait(`map-${i}`,mxIds,graphGeometry,graphView,mxCamera,2,prior.status.stats.presented,p=>{
          const change=regionDiff(prior.shot,p.shot,p.regions[0]);
          return change.changed>=Math.min(20,Math.ceil(change.total*.1))&&colorDominant(p.samples[0],channel)&&colorDominant(p.samples[1],2)&&p.regions.slice(1).every(region=>regionDiff(prior.shot,p.shot,region).fraction<.03);
        });
        assert.equal(updated.status.stats.materialXScene.compiles,firstSceneMX.status.stats.materialXScene.compiles,'Texture reimport must retain scene pipelines');
        assert.deepEqual(await world('export'),mxSceneState,'Texture reimport does not edit World');
        diagnostic.materialXSceneQA.mapChanges.push(regionDiff(prior.shot,updated.shot,updated.regions[0]));lastSceneMX=updated;
      }
      const mxSaved=await asset('materialxRead',{id:mxAsset.id});const changedMX=mxXml.replace('name="metalness" type="float" value="0.7"','name="metalness" type="float" value="0.0"');assert.notEqual(changedMX,mxXml);
      await asset('materialxSave',{id:mxAsset.id,expectedXml:mxSaved.originalXml,xml:changedMX});
      const changedScene=await mxWait('live-save',mxIds,graphGeometry,graphView,mxCamera,2,lastSceneMX.status.stats.presented,p=>regionDiff(lastSceneMX.shot,p.shot,p.regions[0]).changed>20&&p.regions.slice(1).every(region=>regionDiff(lastSceneMX.shot,p.shot,region).fraction<.03));
      assert.deepEqual(await world('export'),mxSceneState,'Material save does not edit World');
      const hdrFile=path.join(previewRoot,'Viewport.hdr');
      fs.writeFileSync(hdrFile,directionalHdri());
      const hdr=await asset('importTexture',{folder:'',source:hdrFile,hdri:true});
      const lighting={texture:hdr.id,intensity:.5,yaw:0,samples:16};
      // From the side, the cubical faces reflect the panorama's red and blue
      // lobes. Viewed from above, the rotation is almost symmetric at the pole.
      const hdrCamera=await requestCamera('HDRI side view',{mode:'lit',projection:'left',selection:[],focusRequest:2,previewLighting:false,shadowSize:0,sky:false,gameView:true},c=>c.projection==='left');
      const hdrView={...graphView,camera:hdrCamera.frame,viewport:{...graphView.viewport,up:hdrCamera.up}};
      const hdrGeometry=await world('selectionOutlines',{ids:mxIds,view:hdrView});
      const studioScene=await mxWait('Studio side',mxIds,hdrGeometry,hdrView,hdrCamera,2,changedScene.status.stats.presented,()=>true);
      await bridge.request('environment',lighting);
      const hdrScene=await mxWait('HDRI',mxIds,hdrGeometry,hdrView,hdrCamera,2,studioScene.status.stats.presented,p=>
        p.regions.slice(0,2).every(region=>regionDiff(studioScene.shot,p.shot,region).changed>20));
      await bridge.request('environment',{...lighting,yaw:180});
      const turnedScene=await mxWait('HDRI rotation',mxIds,hdrGeometry,hdrView,hdrCamera,2,hdrScene.status.stats.presented,p=>
        regionDiff(hdrScene.shot,p.shot,p.regions[1]).changed>20);
      await bridge.request('environment',{...lighting,yaw:180,intensity:0});
      const darkScene=await mxWait('HDRI intensity',mxIds,hdrGeometry,hdrView,hdrCamera,2,turnedScene.status.stats.presented,p=>
        p.regions.slice(0,2).every(region=>regionDiff(turnedScene.shot,p.shot,region).changed>20));
      assert.equal(darkScene.status.stats.materialXScene.compiles,changedScene.status.stats.materialXScene.compiles);
      assert.deepEqual(await world('export'),mxSceneState,'Environment lighting does not edit World');
      await bridge.request('environment',{texture:'',intensity:.6,yaw:0,samples:8});
      console.log('PASS Vulkan viewport HDRI import, rotation and intensity without recompilation');
      // Top face of a box Brush is source face 1; the other faces keep their material.
      await world('clear');
      const brushMX=(await world('create',{name:'Vulkan MX Brush',components:{brush:{primitive:'box',size:[180,180,180],segments:16,operation:'add'}}})).affected;
      await world('transform',{id:brushMX,position:[100,-120,0]});
      await world('brushSurface',{id:brushMX,face:1,surface:{preset:'none',tint:[.5,.5,.5],repeat:[2,3],offset:[.2,.3],rotation:20,materialAsset:mxAsset.id}});
      const brushState=await world('export');
      const brushCamera=await requestCamera('MaterialX Brush top',{mode:'lit',projection:'top',selection:[],focusRequest:2,previewLighting:false,shadowSize:0,sky:false,gameView:true},c=>c.projection==='top');
      const brushStatus=await bridge.request('hwndStatus');const brushView={width:brushStatus.stats.width,height:brushStatus.stats.height,ortho:true,camera:brushCamera.frame,viewport:{fov:51,up:brushCamera.up,showGrid:false}};
      const brushGeometry=await world('selectionOutlines',{ids:[brushMX],view:brushView});
      const greenBrush=await mxWait('brush-green',[brushMX],brushGeometry,brushView,brushCamera,1,changedScene.status.stats.presented,p=>colorDominant(p.samples[0],1));
      await asset('reimportTexture',{id:mapIds[0],source:solidTga(mapNames[0],[220,30,10])});
      const redBrush=await mxWait('brush-red',[brushMX],brushGeometry,brushView,brushCamera,1,greenBrush.status.stats.presented,p=>colorDominant(p.samples[0],0)&&regionDiff(greenBrush.shot,p.shot,p.regions[0]).changed>20);
      assert.deepEqual(await world('export'),brushState,'Brush UVs and links survive material edits');
      assert.equal(redBrush.status.stats.materialXScene.compiles,greenBrush.status.stats.materialXScene.compiles);
      diagnostic.materialXSceneQA.brushChange=regionDiff(greenBrush.shot,redBrush.shot,redBrush.regions[0]);
      console.log('PASS native MaterialX Vulkan World/Brush: mixed independent maps, projected pixels, live save, pipeline reuse, UV isolation and zero viewport readback',diagnostic.materialXSceneQA.mapChanges,diagnostic.materialXSceneQA.brushChange);

    }
    if(production){
      const asset=(command,args={})=>bridge.request('assets',{command,args});
      if(!vulkan)await asset('bind',{root:previewProject.root,project:previewProject.id});
      await world('clear');
      const material=await asset('createMaterialX',{folder:''});
      const editable=await asset('materialxRead',{id:material.id});
      const xml=`<materialx version="1.39"><standard_surface name="surface" type="surfaceshader">
        <input name="base_color" type="color3" value="0.03, 0.48, 0.85"/>
        <input name="specular" type="float" value="0"/>
      </standard_surface><surfacematerial name="material" type="material"><input name="surfaceshader" type="surfaceshader" nodename="surface"/></surfacematerial></materialx>`;
      await asset('materialxSave',{id:material.id,xml,expectedXml:editable.originalXml});
      const receiver=await world('create',{name:'MaterialX shadow receiver',transform:{position:[100,0,-15],rotation:[0,0,0,1],scale:[1,1,1]},
        components:{brush:{primitive:'box',size:[950,800,30],segments:12,operation:'add'}}});
      await world('brushSurface',{id:receiver.affected,face:1,surface:{preset:'none',tint:[1,1,1],repeat:[1,1],offset:[0,0],rotation:0,materialAsset:material.id}});
      const caster=await world('create',{name:'Shadow caster',primitive:'cube'});
      await world('transform',{id:caster.affected,position:[80,-60,180],scale:[1.75,1.75,3]});
      const options={mode:'lit',projection:'top',selection:[],focusRequest:2,previewLighting:true,sky:false,gameView:true};
      async function photograph(size,label){
        await requestCamera(label,{...options,shadowSize:size},c=>c.projection==='top'&&JSON.stringify(c.frame)===JSON.stringify(top.frame));
        await delay(250);
        const status=await bridge.request('hwndStatus');
        assert.equal(status.stats.errors,0);assert.equal(status.stats.debugHigh,0);
        assert.equal(status.stats.lighting.shadowSize,size);
        if(vulkan)assert.equal(status.stats.materialXScene.failures,0);
        return captureViewport(win,'-'+label);
      }
      const unshadowed=await photograph(0,'mx-csm-off');
      const shadowed=await photograph(1024,'mx-csm-on');
      const again=await photograph(0,'mx-csm-restored');
      let shaded=0,unaffected=0,indirect=0;
      for(let i=0;i<unshadowed.pixels.length;i+=4){
        const b=unshadowed.pixels[i],g=unshadowed.pixels[i+1],r=unshadowed.pixels[i+2];
        if(!(b>g+9&&g>r+20))continue;
        if(g-shadowed.pixels[i+1]>15&&b-shadowed.pixels[i]>15){
          shaded++;if(shadowed.pixels[i+1]>18)indirect++;
        }
        if(Math.abs(g-shadowed.pixels[i+1])<=2)unaffected++;
      }
      assert.ok(shaded>150&&unaffected>500&&indirect>.9*shaded,`Expected a local direct-light shadow and surviving ambient light. Shadow ${shaded}, ambient ${indirect}, lit ${unaffected}`);
      assert.ok(sceneChange(unshadowed,again)<.005,'Disabling shadows must restore the receiver');
      diagnostic.materialXCsmQA={shaded,unaffected,indirect};
      console.log(`PASS ${ready.graphicsApi} cascaded shadow on a MaterialX receiver with indirect light preserved`,diagnostic.materialXCsmQA);

      const createSurface=async(params)=>{
        const {id}=await asset('createMaterialX',{folder:''});
        await setSurface(id,params);
        return id;
      };
      async function setSurface(id,{mode='masked',opacity=.5,cutoff=.5,twoSided=false,emission='1, 0, 0',pattern=false}){
        const {originalXml}=await asset('materialxRead',{id});
        const graph=pattern?'<checkerboard name="mask" type="color3"><input name="uvtiling" type="vector2" value="0.4, 0.4"/></checkerboard>':'';
        const port=pattern?'nodename="mask"':`value="${opacity}, ${opacity}, ${opacity}"`;
        const xml=`<materialx version="1.39" stratumBlend="${mode}" stratumOpacityCutoff="${cutoff}" stratumTwoSided="${twoSided}">
          ${graph}<standard_surface name="surface" type="surfaceshader">
            <input name="base" type="float" value="0"/><input name="specular" type="float" value="0"/>
            <input name="emission" type="float" value="1"/><input name="emission_color" type="color3" value="${emission}"/>
            <input name="opacity" type="color3" ${port}/>
          </standard_surface><surfacematerial name="material" type="material"><input name="surfaceshader" type="surfaceshader" nodename="surface"/></surfacematerial></materialx>`;
        await asset('materialxSave',{id,xml,expectedXml:originalXml});
      }
      const assign=async(entity,id)=>world('component',{id:entity,key:'mesh',action:'update',values:{materialAsset:id}});
      const countShadow=(without,withShadow)=>{
        let n=0;
        for(let i=0;i<without.pixels.length;i+=4){
          const b=without.pixels[i],g=without.pixels[i+1],r=without.pixels[i+2];
          if(b>g+9&&g>r+20&&g-withShadow.pixels[i+1]>15&&b-withShadow.pixels[i]>15)n++;
        }
        return n;
      };
      const cutout=await createSurface({pattern:true});
      await world('component',{id:caster.affected,key:'mesh',action:'update',values:{primitive:'plane'}});
      await world('transform',{id:caster.affected,scale:[.22,.22,1]});
      await assign(caster.affected,cutout);
      await setSurface(cutout,{mode:'opaque',pattern:true});
      const solidPlane=await photograph(0,'mx-mask-solid');
      const solidPlaneShadow=await photograph(1024,'mx-mask-solid-shadow');
      const fullShadow=countShadow(solidPlane,solidPlaneShadow);
      await setSurface(cutout,{pattern:true});
      const patterned=await photograph(0,'mx-mask-color');
      const shadowPattern=await photograph(1024,'mx-mask-shadow');
      const cutShadow=countShadow(patterned,shadowPattern);
      assert.ok(cutShadow>150&&cutShadow<fullShadow*.8,`Cutout must cast a partial shadow. Masked ${cutShadow}, solid ${fullShadow}`);
      await setSurface(cutout,{opacity:.2,cutoff:.8});
      const hidden=await photograph(0,'mx-mask-hidden');
      const hiddenShadow=await photograph(1024,'mx-mask-hidden-shadow');
      assert.ok(countShadow(hidden,hiddenShadow)<50,'Discarded material must not cast a solid shadow');
      assert.ok(sceneChange(patterned,hidden)>.005,'Mask also affects camera visibility and depth');

      await world('clear');
      const red=await createSurface({mode:'translucent',opacity:.6});
      const blue=await createSurface({mode:'translucent',opacity:.6,emission:'0, 0, 1'});
      const firstPlane=await world('create',{name:'Near transparent plane',primitive:'plane'});
      const secondPlane=await world('create',{name:'Far transparent plane',primitive:'plane'});
      await assign(firstPlane.affected,red);await assign(secondPlane.affected,blue);
      const planeAt=(id,z)=>world('transform',{id,position:[100,0,z],scale:[.45,.45,1]});
      await planeAt(firstPlane.affected,100);await planeAt(secondPlane.affected,20);
      const pixel=shot=>{
        const at=(Math.floor(shot.crop.height*.5)*shot.crop.width+Math.floor(shot.crop.width*.5))*4;
        return [shot.pixels[at+2],shot.pixels[at+1],shot.pixels[at]];
      };
      const redOnTop=pixel(await photograph(0,'mx-alpha-red-near'));
      await planeAt(secondPlane.affected,150);
      const blueOnTop=pixel(await photograph(0,'mx-alpha-blue-near'));
      assert.ok(redOnTop[0]>redOnTop[2]+15&&blueOnTop[2]>blueOnTop[0]+15,`Transparent sorting must follow depth, not creation order: ${redOnTop} / ${blueOnTop}`);
      await setSurface(red,{mode:'additive',opacity:.6});
      await planeAt(firstPlane.affected,200);
      const additive=pixel(await photograph(0,'mx-additive'));
      assert.ok(additive[0]>90&&additive[2]>Math.max(redOnTop[2]+15,90),`Additive material must add without dimming the background: ${additive}`);
      await world('destroy',{id:secondPlane.affected});
      await setSurface(red,{mode:'opaque'});
      await world('transform',{id:firstPlane.affected,rotation:[1,0,0,0]});
      const single=pixel(await photograph(0,'mx-backface-culled'));
      await setSurface(red,{mode:'opaque',twoSided:true});
      const double=pixel(await photograph(0,'mx-backface-two-sided'));
      assert.ok(double[0]>single[0]+45&&double[0]>double[2]+40,`Two Sided must draw the reverse face: ${single} / ${double}`);
      console.log(`PASS ${ready.graphicsApi} cutout color and shadow, sorted translucency, additive blending and two-sided drawing`,{cutShadow,redOnTop,blueOnTop,additive});
    }
    await bridge.close();
    assert.equal(bridge.child.exitCode,0);
    next=open();assert.equal((await next.ready).backend,'hwnd');
    win.destroy();
    for(let i=0;i<40&&!next.closed;++i)await delay(25);
    assert.equal(next.child.exitCode,0,'Bridge exits when its parent is destroyed');
    return {result:'PASS',visual,first,clipped,scaled,log,cameraQA:diagnostic.cameraQA,pipelineQA:diagnostic.pipelineQA,cameraWaits:diagnostic.cameraWaits,attempts:diagnostic.attempts,pauseSamples:diagnostic.pauseSamples,sharedWorldQA:diagnostic.sharedWorldQA,materialPreviewQA:diagnostic.materialPreviewQA,materialXPreviewQA:diagnostic.materialXPreviewQA,materialXSceneQA:diagnostic.materialXSceneQA,baselineMaterialQA:diagnostic.baselineMaterialQA,selectionQA:diagnostic.selectionQA};
  } finally {
    await bridge.close();
    if(next)await next.close();
    if(previewRoot)fs.rmSync(previewRoot,{recursive:true,force:true});
    if(!win.isDestroyed())win.destroy();
  }
}

app.on('window-all-closed',()=>{});
app.whenReady().then(run).then(result=>{fs.writeFileSync(output,JSON.stringify(result,null,2));app.exit(0);},error=>{
  fs.writeFileSync(output,JSON.stringify({result:'FAIL',error:error.stack,...diagnostic},null,2));
  console.error(error.stack);app.exit(1);
});
