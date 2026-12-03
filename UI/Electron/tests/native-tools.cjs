'use strict';
const assert=require('node:assert/strict');
const path=require('node:path');
const {randomUUID}=require('node:crypto');
const {Bridge}=require('../desktop/bridge.cjs');

async function run(){
 const exe=path.resolve(process.argv[2]);
 const bridge=new Bridge(exe,[],{cwd:path.dirname(exe)});
 const world=(command,args={})=>bridge.request('world',{command,args});
 const view={width:640,height:360,ortho:true,camera:{eye:[0,0,700],target:[0,0,0],orthoHalfHeight:305},viewport:{up:[1,0,0],fov:51}};
 try{
  await bridge.ready;
  await world('new',{id:randomUUID(),project:randomUUID(),name:'Editor QA'});
  const first=(await world('create',{name:'First',primitive:'cube'})).affected;
  const second=(await world('create',{name:'Second'})).affected;
  const edit=await world('batch',{edits:[first,second].map(id=>({command:'active',args:{id,active:false}}))});
  assert.ok(edit.entities.every(e=>!e.active));
  assert.ok((await world('undo')).entities.every(e=>e.active));
  const rotation={id:first,axis:2,space:'world',tool:'rotate',view,snap:15};
  const axes=(await world('gizmo',rotation)).axes;
  assert.equal(axes.find(a=>a.axis===2).ring.length,49);
  const center=axes.find(a=>a.axis===2).from;
  await world('gizmoBegin',{...rotation,start:[center[0]+60,center[1]]});
  await world('gizmoUpdate',{delta:[-60,-60]});
  const rotated=await world('gizmoCommit');
  const obj=rotated.entities.find(e=>e.id===first);
  assert.ok(Math.abs(Math.abs(obj.transform.rotation[2])-Math.SQRT1_2)<.001);
  const scale={id:first,axis:0,space:'local',tool:'scale',view,snap:.25};
  const axis=(await world('gizmo',scale)).axes.find(a=>a.axis===0);
  await world('gizmoBegin',{...scale,start:axis.to});
  await world('gizmoUpdate',{delta:axis.to.map((p,i)=>(p-axis.from[i])*.5)});
  const scaled=await world('gizmoCommit');
  assert.ok(Math.abs(scaled.entities.find(e=>e.id===first).transform.scale[0]-1.5)<.001);
  const restored=await world('undo');
  assert.deepEqual(restored.entities.find(e=>e.id===first).transform.scale,obj.transform.scale);
  console.log('PASS multi-edit, orthographic native rotation, local snapping scale and undo');
 }finally{await bridge.close();}
 assert.equal(bridge.child.exitCode,0);
}
run().catch(error=>{console.error(error);process.exitCode=1;});
