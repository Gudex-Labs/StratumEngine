'use strict';
const {Bridge}=require('./diagnostic-bridge.cjs');
const assert=require('node:assert/strict');
const {randomUUID,createHash}=require('node:crypto');
const fs=require('node:fs');
const path=require('node:path');
const {performance}=require('node:perf_hooks');

async function run(){
 const executable=path.resolve(process.argv[2]);
 const bridge=new Bridge(executable,[],{cwd:path.dirname(executable)});
 const world=(command,args={})=>bridge.request('world',{command,args});
 const frame=(eye=[-430,-600,410],target=[0,0,20])=>bridge.request('frame',{
  width:800,height:450,mode:'lit',ortho:false,camera:{eye,target,orthoHalfHeight:420},
  viewport:{up:[0,0,1],fov:51,showGrid:true}});
 const bytes=f=>createHash('sha256').update(f.rgba).digest('hex');
 const fixture=(name,size,pos,operation='add')=>({name,components:{brush:{primitive:'box',size,segments:12,operation}},
  transform:{position:pos,rotation:[0,0,0,1],scale:[1,1,1]}});
 try{
  await bridge.ready;
  const project=randomUUID();
  await world('new',{project,id:randomUUID(),name:'CSG QA'});
  const blank=await frame();
  const add=await world('create',fixture('Solid',[200,160,120],[0,0,60]));
  const filled=await frame();
  assert.ok(filled.stats.triangles>blank.stats.triangles);
  const stable=await frame();
  assert.equal(stable.stats.storageBytes,filled.stats.storageBytes);
  assert.equal(bytes(stable),bytes(filled));
  await world('create',fixture('Opening',[220,60,85],[0,0,43],'subtract'));
  const carved=await frame();
  assert.notEqual(bytes(carved),bytes(filled));
  await world('undo');
  assert.equal(bytes(await frame()),bytes(filled));
  assert.equal((await frame()).stats.storageBytes,filled.stats.storageBytes);
  await world('redo');
  assert.equal(bytes(await frame()),bytes(carved));
  await world('brushEdit',{id:add.affected,edit:{mode:'face',index:1,delta:[0,0,0],extrude:30}});
  const loft=await frame();
  assert.notEqual(bytes(loft),bytes(carved));
  const {scene}=await world('export');
  await world('load',{project,scene});
  assert.equal(bytes(await frame()),bytes(loft));
  // Isolated source face with visible top: use actual GPU readback, not a
  // CSS preview. No existing scene or fixture is changed.
  await world('clear');
  const box=await world('create',fixture('Surface QA',[200,160,120],[0,0,60]));
  const plain=bytes(await frame());
  const surface={preset:'brick',tint:[1,1,1],repeat:[1,1],offset:[0,0],rotation:0};
  await world('brushSurface',{id:box.affected,face:1,surface});
  const painted=bytes(await frame());assert.notEqual(painted,plain,'Face material must change rendered pixels');
  await world('brushSurface',{id:box.affected,face:1,surface:{...surface,repeat:[2,3],offset:[.23,.41],rotation:37}});
  const mapped=bytes(await frame());assert.notEqual(mapped,painted,'UV controls must change rendered pixels');
  await world('undo');assert.equal(bytes(await frame()),painted,'UV undo restores pixels');
  await world('undo');assert.equal(bytes(await frame()),plain,'Material undo restores pixels');
  await world('redo');await world('redo');assert.equal(bytes(await frame()),mapped,'Surface redo restores pixels');
  const surfaceScene=(await world('export')).scene;
  await world('load',{project,scene:surfaceScene});assert.equal(bytes(await frame()),mapped,'Surface level roundtrip');
  console.log('PASS actual OpenGL surface material, UV pixel changes, undo/redo and roundtrip');
  const demo=JSON.parse(fs.readFileSync(path.resolve(__dirname,'../../../examples/BrushWorkshop/Maps/Untitled.stratumscene'),'utf8'));
  const start=performance.now();
  await world('load',{project,scene:demo});
  const loadMs=performance.now()-start;
  const captured=await frame([-610,-670,435],[0,0,55]);
  const sample=[];
  for(let i=0;i<120;++i){const rendered=await frame([-610,-670,435],[0,0,55]);sample.push(rendered.nativeRoundTripMs);}
  sample.sort((a,b)=>a-b);
  assert.ok(captured.stats.triangles>100&&captured.stats.errors===0&&captured.stats.debugHigh===0);
  console.log(JSON.stringify({test:'native-brush',entities:demo.entities.length,loadMs,frames:sample.length,
   triangles:captured.stats.triangles,draws:captured.stats.draws,storageBytes:captured.stats.storageBytes,
   rpcP50Ms:sample[59],rpcP95Ms:sample[113],pixelHash:bytes(captured)},null,2));
  console.log('PASS real CSG, undo/redo, face extrusion, mesh replacement, scene round trip and demo capture');
 }finally{await bridge.close();}
 assert.equal(bridge.child.exitCode,0);
}
run().catch(error=>{console.error(error);process.exitCode=1;});
