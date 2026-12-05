'use strict';
const {Bridge}=require('./diagnostic-bridge.cjs');
const assert=require('node:assert/strict');
const {createHash,randomUUID}=require('node:crypto');
const path=require('node:path');

async function run(){
  const exe=path.resolve(process.argv[2]),b=new Bridge(exe,[],{cwd:path.dirname(exe)});
  const world=(command,args={})=>b.request('world',{command,args});
  const frame=()=>b.request('frame',{width:640,height:360,mode:'lit',ortho:false,
    camera:{eye:[-420,-540,305],target:[0,0,58],orthoHalfHeight:305},
    viewport:{fov:51,up:[0,0,1],showGrid:false}});
  const image=f=>createHash('sha256').update(f.rgba).digest('hex');
  try {
    await b.ready;
    const builtIn=await frame(),project=randomUUID();
    assert.ok(builtIn.stats.draws>1);
    const blank=await world('new',{project,id:randomUUID(),name:'QA'});
    assert.ok(blank.dirty);
    assert.equal((await frame()).stats.draws,0);
    const state=await world('create',{name:'Native cube',primitive:'cube'});
    const cube=await frame();assert.equal(cube.stats.draws,1);assert.equal(cube.stats.errors,0);
    const {scene}=await world('export');
    await world('destroy',{id:state.affected});
    assert.equal((await frame()).stats.draws,0);
    await world('load',{project,scene});
    assert.equal(image(await frame()),image(cube));
    await assert.rejects(world('destroy',{id:state.affected}),/stale entity handle/);
    console.log('PASS project-bound native World, blank/cube draw, save-load pixels, stale IDs');
  }finally{await b.close();}
  assert.equal(b.child.exitCode,0);
}
run().catch(e=>{console.error(e);process.exitCode=1});
