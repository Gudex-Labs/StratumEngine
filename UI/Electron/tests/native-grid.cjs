'use strict';
// Uses ONLY the dedicated diagnostic executable; production HWND remains readback-free.
const assert=require('node:assert/strict'),path=require('node:path'),{randomUUID}=require('node:crypto');
const {Bridge}=require('./diagnostic-bridge.cjs');
async function run(){
 const exe=path.resolve(process.argv[2]||'../../out/windows-msvc/bin/Release/StratumEditorGpuTest.exe');
 const b=new Bridge(exe,[],{cwd:path.dirname(exe)});
 const world=(command,args={})=>b.request('world',{command,args});
 const size=400;
 const frame=async(x=0,y=0,showGrid=true,{plane=0,sign=1,half=200}={})=>{
  const target=plane===0?[x,y,0]:plane===1?[x,0,y]:[0,x,y];
  const eye=[...target];eye[[2,1,0][plane]]=1000*sign;
  const f=await b.request('frame',{width:size,height:size,mode:'lit',ortho:true,auditTiming:true,
   camera:{eye,target,orthoHalfHeight:half},viewport:{up:plane===0?[0,1,0]:[0,0,1],fov:51,showGrid}});
  assert.equal(f.rgba.length,size*size*4);assert.equal(f.stats.errors,0);assert.equal(f.stats.debugHigh,0);return f;
 };
 const colors=f=>{const set=new Set();for(let i=0;i<f.rgba.length;i+=4)set.add(f.rgba[i]*65536+f.rgba[i+1]*256+f.rgba[i+2]);return set.size;};
 const fraction=(on,off)=>{let changed=0;for(let i=0;i<on.rgba.length;i+=4)if(on.rgba[i]!==off.rgba[i]||on.rgba[i+1]!==off.rgba[i+1]||on.rgba[i+2]!==off.rgba[i+2])changed++;return changed/(size*size);};
 const visible=(on,off,label)=>{const f=fraction(on,off);assert.ok(f>.01&&f<.6,`${label}: grid must cover a nontrivial sparse fraction of pixels (${f})`);};
 try{
  assert.equal((await b.ready).version,'0.1.0-editor.hwnd.8');
  await world('new',{project:randomUUID(),id:randomUUID(),name:'Grid QA'});
  await world('grid',{step:1});
  const a=await frame(),panned=await frame(123,0),far=await frame(25000,25000),blank=await frame(0,0,false);
  assert.equal(a.stats.draws,1);assert.equal(blank.stats.draws,0);assert.equal(colors(blank),1);
  // Exact analytic coverage may produce only a few distinct colors at an
  // integer-aligned orthographic scale. Test actual sparse pixels instead.
  visible(a,blank,'Top');visible(far,blank,'Far outside the old finite square');
  let total=0,n=0;
  for(let y=0;y<size;y++)for(let x=0;x<size-123;x++)for(let k=0;k<3;k++){
   total+=Math.abs(a.rgba[(y*size+x+123)*4+k]-panned.rgba[(y*size+x)*4+k]);++n;
  }
  assert.ok(total/n<1.5,`World anchored grid; translated overlap mean RGB error ${total/n}`);
  for(const plane of [0,1,2])for(const sign of [1,-1]){
   const opts={plane,sign};visible(await frame(0,0,true,opts),await frame(0,0,false,opts),`Plane ${plane}, sign ${sign}`);
  }
  for(const half of [5,20,500,5000]){
   const opts={half};visible(await frame(0,0,true,opts),await frame(0,0,false,opts),`Zoom ${half} cm`);
  }
  await world('grid',{step:5000});const coarse=await frame();assert.notDeepEqual(coarse.rgba,a.rgba,'Selected minimum changes visible detail');
  assert.ok(fraction(coarse,blank)<fraction(a,blank),'Coarse minimum must reduce grid density');
  await world('grid',{step:1});assert.deepEqual((await frame()).rgba,a.rgba,'Restoring minimum restores pixels');
  const times={on:[],off:[]};for(let i=0;i<6;i++)for(const on of [false,true]){const f=await frame(0,0,on);if(Number.isFinite(f.stats.gpuMs))times[on?'on':'off'].push(f.stats.gpuMs);}
  const median=v=>v.length?[...v].sort((a,b)=>a-b)[Math.floor(v.length/2)]:null;
  console.log('Grid paired whole-frame GPU medians (ms; includes other passes):',JSON.stringify({on:median(times.on),off:median(times.off)}));
  const occluder=(await world('create',{name:'Occluder',primitive:'cube',transform:{position:[0,0,300],rotation:[0,0,0,1],scale:[8,8,1]}})).affected;
  const covered=await frame(),coveredOff=await frame(0,0,false);
  assert.deepEqual(covered.rgba,coveredOff.rgba,'Opaque geometry occludes grid across the entire view');
  await world('destroy',{id:occluder});
  // The existing plane primitive is at local z=-0.4, so translate it to z=0.
  await world('create',{name:'Coplanar floor',primitive:'plane',transform:{position:[0,0,.4],rotation:[0,0,0,1],scale:[1,1,1]}});
  assert.deepEqual((await frame()).rgba,(await frame(0,0,false)).rgba,'Coplanar floor wins the depth test');
  console.log('PASS procedural grid: six axial directions, world-anchored pan, distant view, zoom, minimum, visibility, occlusion, coplanar');
 }finally{await b.close();}
 assert.equal(b.child.exitCode,0);
}
run().catch(e=>{console.error(e);process.exitCode=1});
