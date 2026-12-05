'use strict';
const fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict');
const {Bridge}=require('./diagnostic-bridge.cjs');
const {performance}=require('node:perf_hooks');
const {execFileSync}=require('node:child_process');
const project='4a76270d-816d-42c9-a8ac-260411e4a238';
const memory=pid=>JSON.parse(execFileSync('powershell.exe',['-NoProfile','-Command','Get-Process -Id '+pid+' | Select-Object WorkingSet64,PrivateMemorySize64 | ConvertTo-Json -Compress'],{windowsHide:true}));
function bmp(file,{width:w,height:h,rgba}){
 const row=(w*3+3)&~3,o=Buffer.alloc(54+row*h);o.write('BM');o.writeUInt32LE(o.length,2);o.writeUInt32LE(54,10);o.writeUInt32LE(40,14);o.writeUInt32LE(w,18);o.writeUInt32LE(h,22);o.writeUInt16LE(1,26);o.writeUInt16LE(24,28);
 for(let y=0;y<h;y++)for(let x=0;x<w;x++){const a=((h-1-y)*w+x)*4,b=54+y*row+3*x;o[b]=rgba[a+2];o[b+1]=rgba[a+1];o[b+2]=rgba[a];}
 fs.writeFileSync(file,o);
}
async function main(){
 const [exeArg,folder]=process.argv.slice(2),exe=path.resolve(exeArg);
 fs.mkdirSync(folder,{recursive:true});
 const scene=JSON.parse(fs.readFileSync(path.join(__dirname,'../../../examples/BrushWorkshop/Maps/Untitled.stratumscene')));
 const b=new Bridge(exe,[],{cwd:path.dirname(exe)});
 try{
  const gpu=await b.ready;
  const ask=(command,args)=>b.request('world',{command,args});
  await ask('load',{project,scene});
  const base={width:960,height:540,mode:'lit',ortho:false,auditTiming:true,camera:{eye:[-610,-670,435],target:[0,0,55],orthoHalfHeight:420},viewport:{up:[0,0,1],fov:51,showGrid:true}};
  const frame=p=>b.request('frame',p);
  const unsupported=[];
  for(const [width,height] of [[1280,720],[1920,1080]]){
   await assert.rejects(frame({...base,width,height}),e=>{unsupported.push({width,height,reason:e.message});return true});
  }
  for(let i=0;i<120;i++)await frame(base);
  const before=memory(b.child.pid), samples=[];
  const start=performance.now();let previous=start,last;
  for(let i=0;i<600;i++){
   last=await frame(base);assert.equal(last.stats.errors,0);assert.equal(last.rgba.length,960*540*4);
   const now=performance.now(),{submitMs,readbackMs,gpuMs,frames}=last.stats;
   samples.push({frames,intervalMs:now-previous,submitMs,readbackMs,gpuMs,nativeRoundTripMs:last.nativeRoundTripMs});
   previous=now;
  }
  const elapsedMs=performance.now()-start;
  const after=memory(b.child.pid);
  const metrics={};
  for(const key of ['intervalMs','submitMs','readbackMs','gpuMs','nativeRoundTripMs']){
   const values=samples.map(s=>s[key]).filter(Number.isFinite).sort((a,b)=>a-b);
   metrics[key]=values.length?{n:values.length,p50:values[Math.ceil(values.length*.5)-1],p95:values[Math.ceil(values.length*.95)-1]}:null;
  }
  const summary={gpu,base,unsupported,objects:scene.entities.length,draws:last.stats.draws,triangles:last.stats.triangles,storageBytes:last.stats.storageBytes,elapsedMs,fps:600000/elapsedMs,payloadBytesPerSecond:600*last.rgba.length*1000/elapsedMs,sequenceGaps:samples.at(-1).frames-samples[0].frames-599,metrics,before,after};
  fs.writeFileSync(path.join(folder,'bridge.json'),JSON.stringify(summary,null,2));
  fs.writeFileSync(path.join(folder,'frames.json'),JSON.stringify(samples));
  for(const [name,params] of Object.entries({
   lit:base,unlit:{...base,mode:'unlit'},wireframe:{...base,mode:'wireframe'},
   near:{...base,camera:{...base.camera,eye:[-167,-184,159]}},far:{...base,camera:{...base.camera,eye:[-1830,-2010,1195]}},
   top:{...base,ortho:true,camera:{...base.camera,eye:[0,0,790],target:[0,0,55]},viewport:{...base.viewport,up:[1,0,0]}},
   front:{...base,ortho:true,camera:{...base.camera,eye:[-790,0,55],target:[0,0,55]}},
  }))bmp(path.join(folder,name+'.bmp'),await frame(params));
  await ask('new',{project,id:'f354e047-147f-490a-8d73-330ae5749b1a',name:'Picking reproduction'});
  const pickView={...base,camera:{...base.camera,target:[0,0,0]},viewport:{...base.viewport,showGrid:false}};
  const blank=await frame(pickView);
  for(const operation of ['add','subtract'])
   await ask('create',{name:operation,components:{brush:{primitive:'box',size:[100,100,100],segments:12,operation}}});
  const cut=await frame(pickView);
  const picked=await ask('pick',{view:pickView,pixel:[480,270]});
  assert.equal(cut.stats.draws,0);
  assert.ok(blank.rgba.equals(cut.rgba));
  assert.ok(picked>0);
  fs.writeFileSync(path.join(folder,'picking.json'),JSON.stringify({pixel:[480,270],draws:cut.stats.draws,matchedBlank:true,picked},null,2));
  console.log(JSON.stringify(summary,null,2));
 }finally{await b.close();}
}
main().catch(e=>{console.error(e);process.exitCode=1});