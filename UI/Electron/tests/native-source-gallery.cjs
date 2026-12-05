'use strict';
const {Bridge}=require('./diagnostic-bridge.cjs');
const assert=require('node:assert/strict');
const fs=require('node:fs');const path=require('node:path');const {createHash}=require('node:crypto');
const root=path.resolve(__dirname,'../../..','tests/fixtures/SourceLightingGallery');
const manifest=JSON.parse(fs.readFileSync(path.join(root,'Source Lighting Gallery.stratum'),'utf8'));
const scene=JSON.parse(fs.readFileSync(path.join(root,'Maps/Untitled.stratumscene'),'utf8'));
async function run(){
 const exe=path.resolve(process.argv[2]),b=new Bridge(exe,[],{cwd:path.dirname(exe)});
 const world=(command,args={})=>b.request('world',{command,args});
 const frame=(shadowSize=1024,ortho=false)=>b.request('frame',{width:640,height:360,mode:'lit',ortho,previewLighting:true,shadowSize,sky:false,auditTiming:true,
 camera:{eye:[-1750,-1700,1200],target:[-200,0,100],orthoHalfHeight:1700},viewport:{fov:62,up:[0,0,1],showGrid:false}});
 const digest=f=>createHash('sha256').update(f.rgba).digest('hex');
 try{
  await b.ready;const state=await world('load',{project:manifest.id,scene});
  assert.equal(state.entities.length,scene.entities.length);
  const off=await frame(0),on=await frame(1024),ortho=await frame(1024,true);
  assert.equal(on.stats.errors,0);assert.equal(on.stats.lighting.cascadeCount,3);
  assert.equal(on.stats.lighting.shadowDraws,scene.entities.length*3);
  assert.equal(ortho.stats.lighting.cascadeCount,1);
  assert.equal(on.stats.lighting.gpuTimerIncludesShadows,true);
  assert.notEqual(digest(off),digest(on));
  const floor=state.entities.find(x=>x.name==='Courtyard asphalt');assert.ok(floor);
  await world('component',{id:floor.id,key:'mesh',action:'update',values:{previewMaterial:'none'}});
  const flat=await frame(0);assert.notEqual(digest(off),digest(flat),'Preview texture must affect real pixels');
  await world('undo');const restored=await frame(0);assert.equal(digest(off),digest(restored));
  console.log(`PASS Source Lighting Gallery (${scene.entities.length} meshes), material pixels, 3 cascades, orthographic, undo`);
 }finally{await b.close();}
 assert.equal(b.child.exitCode,0);
}
run().catch(e=>{console.error(e);process.exitCode=1});
