'use strict';
// Offscreen diagnostic OpenGL only: full readback is intentional here, never in production HWND.
const fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict');
const {createHash}=require('node:crypto');const {execFileSync}=require('node:child_process');
const {Bridge}=require('./diagnostic-bridge.cjs');const {distribution}=require('./qa-metrics.cjs');
const root=path.resolve(__dirname,'../../..');
const read=p=>JSON.parse(fs.readFileSync(p,'utf8'));
const fixture=path.join(root,'examples/ViewportValidation');
const project=read(path.join(fixture,'ViewportValidation.stratum')).id;
const scene=read(path.join(fixture,'Maps/Untitled.stratumscene'));const poses=read(path.join(fixture,'poses.json'));
const digest=f=>createHash('sha256').update(f.rgba).digest('hex');
const memory=pid=>JSON.parse(execFileSync('powershell.exe',['-NoProfile','-NonInteractive','-Command',`Get-Process -Id ${pid} | Select-Object WorkingSet64,PrivateMemorySize64 | ConvertTo-Json -Compress`],{windowsHide:true}));
function bmp(file,{width:w,height:h,rgba}){
 const row=(w*3+3)&~3,o=Buffer.alloc(54+row*h);o.write('BM');o.writeUInt32LE(o.length,2);o.writeUInt32LE(54,10);o.writeUInt32LE(40,14);o.writeUInt32LE(w,18);o.writeUInt32LE(h,22);o.writeUInt16LE(1,26);o.writeUInt16LE(24,28);
 for(let y=0;y<h;y++)for(let x=0;x<w;x++){const a=((h-1-y)*w+x)*4,b=54+y*row+3*x;o[b]=rgba[a+2];o[b+1]=rgba[a+1];o[b+2]=rgba[a];}fs.writeFileSync(file,o);
}
// A World remains bound to its first project, even after unload. Each phase
// must own a fresh native process; never bypass the C++ ownership guard.
async function withProjectBridge(BridgeType,exe,project,scene,work){
 const b=new BridgeType(exe,[],{cwd:path.dirname(exe)});
 const world=(command,args={})=>b.request('world',{command,args});
 const frame=async p=>{const f=await b.request('frame',p);assert.equal(f.rgba.length,p.width*p.height*4);assert.equal(f.stats.errors,0);assert.equal(f.stats.debugHigh,0);return f;};
 let result;
 try{
  const ready=await b.ready;assert.equal(ready.version,'0.1.0-editor.hwnd.8');
  const loaded=await world('load',{project,scene});assert.equal(loaded.entities.length,scene.entities.length);
  result=await work({b,world,frame,ready,loaded});
 }finally{await b.close();}
 assert.equal(b.child.exitCode,0,'Diagnostic bridge did not shut down cleanly');
 return result;
}
async function run(){
 const exe=path.resolve(process.argv[2]),folder=path.resolve(process.argv[3]);fs.mkdirSync(folder,{recursive:true});
 console.log('Phase A: ViewportValidation (isolated native process)');
 const images=await withProjectBridge(Bridge,exe,project,scene,async({world,frame,loaded})=>{
 const capture=async(name,p)=>{const f=await frame(p);assert.ok(f.stats.draws>0);bmp(path.join(folder,name+'.bmp'),f);return f;};
  const base={...poses.perspective,previewLighting:true,shadowSize:1024,sky:true,aa:'off'};
  const images={};for(const mode of ['lit','unlit','wireframe','normals','depth'])images[mode]=digest(await capture(mode,{...base,mode}));
  assert.equal(new Set(Object.values(images)).size,5,'Five view modes must produce different real pixels');
  for(const [name,p] of Object.entries(poses))if(name!=='perspective')await capture(name,{...p,previewLighting:true,shadowSize:1024,sky:true});
  for(const [name,eye] of [['near',[-785,-275,240]],['far',[-3000,-2800,2000]]])await capture(name,{...base,camera:{...base.camera,eye}});
  const noShadow=await capture('no-shadow',{...base,shadowSize:0});assert.notEqual(digest(noShadow),images.lit,'Shadows must affect pixels');
  const target=loaded.entities.find(e=>e.name==='QA mirrored cube');assert.ok(target);
  await world('transform',{id:target.id,position:[-650,-115,110]});const moved=digest(await frame(base));assert.notEqual(moved,images.lit);
  await world('undo');assert.equal(digest(await frame(base)),images.lit);await world('redo');assert.equal(digest(await frame(base)),moved);
  const {scene:saved}=await world('export');fs.writeFileSync(path.join(folder,'roundtrip.stratumscene'),JSON.stringify(saved,null,2));
  await world('load',{project,scene:saved});assert.equal(digest(await frame(base)),moved);
  await assert.rejects(world('destroy',{id:target.id}),/stale entity handle/);
  return images;
 });
 console.log('Phase A PASS; Phase B: BrushWorkshop baseline (fresh native process)');
 // Repeat historical scene, camera, extent, warmup and sample count. New pipeline differs; record actual geometry counts.
 const old=read(path.join(root,'examples/BrushWorkshop/Maps/Untitled.stratumscene'));
 const oldProject=read(path.join(root,'examples/BrushWorkshop/BrushWorkshop.stratum')).id;
 assert.notEqual(oldProject,project,'QA fixtures must have independent project identities');
 await withProjectBridge(Bridge,exe,oldProject,old,async({b,frame,ready})=>{
  const baseline={width:960,height:540,mode:'lit',ortho:false,auditTiming:true,previewLighting:false,aa:'off',camera:{eye:[-610,-670,435],target:[0,0,55],orthoHalfHeight:420},viewport:{up:[0,0,1],fov:51,showGrid:true}};
  for(let i=0;i<120;i++)await frame(baseline);
  const before=memory(b.child.pid),samples=[];let previous=performance.now(),start=previous,last;
  for(let i=0;i<600;i++){last=await frame(baseline);const now=performance.now();const {frames,submitMs,readbackMs,gpuMs}=last.stats;samples.push({frames,intervalMs:now-previous,submitMs,readbackMs,gpuMs,nativeRoundTripMs:last.nativeRoundTripMs});previous=now;assert.equal(b.pending.size,0);}
  const elapsedMs=performance.now()-start,after=memory(b.child.pid);for(let i=1;i<samples.length;i++)assert.equal(samples[i].frames,samples[i-1].frames+1);
  const summary={result:'PASS',ready,images,fixtureEntities:scene.entities.length,baseline,warmup:120,samples:600,draws:last.stats.draws,triangles:last.stats.triangles,storageBytes:last.stats.storageBytes,elapsedMs,sequentialFramesPerSecond:600000/elapsedMs,payloadBytesPerSecond:600*last.rgba.length*1000/elapsedMs,memoryBytes:{before,after},metrics:Object.fromEntries(['intervalMs','submitMs','readbackMs','gpuMs','nativeRoundTripMs'].map(k=>[k,distribution(samples.map(s=>s[k]))]))};
  fs.writeFileSync(path.join(folder,'baseline-samples.json'),JSON.stringify(samples));return summary;
 }).then(summary=>{fs.writeFileSync(path.join(folder,'summary.json'),JSON.stringify(summary,null,2));console.log(JSON.stringify(summary,null,2));});
}
module.exports={withProjectBridge};
if(require.main===module)run().catch(e=>{console.error(e);process.exitCode=1});
