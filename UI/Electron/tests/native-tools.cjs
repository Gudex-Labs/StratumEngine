'use strict';
const assert=require('node:assert/strict');
const path=require('node:path');
const {randomUUID}=require('node:crypto');
const {Bridge}=require('./diagnostic-bridge.cjs');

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
  // Stage 10.1.12 uses a 96-segment closed ring and hides edge-on axes.
  assert.deepEqual(axes.map(a=>a.axis),[2]);
  const {ring,from:center}=axes[0];
  assert.equal(ring.length,97);
  const distance=(a,b)=>Math.hypot(a[0]-b[0],a[1]-b[1]);
  assert.ok(distance(ring[0],ring[96])<.01,'Ring is closed');
  for(let i=0;i<96;++i){
   assert.ok(ring[i].length===2&&ring[i].every(Number.isFinite),'Finite projected ring point');
   assert.ok(Math.abs(distance(ring[i],center)-75)<.05,'Stable orthographic ring radius');
   assert.ok(distance(ring[i],ring[i+1])>1,'Nondegenerate ring segment');
  }
  const start=ring[0];
  const deltaTo=index=>ring[index].map((p,i)=>p-start[i]);
  const initial=(await world('get')).entities.find(e=>e.id===first).transform;
  assert.equal(await world('gizmoBegin',{...rotation,start}),true);
  // 11 segments = 41.25 degrees, snapped to 45. A quarter ring = 90.
  assert.equal(await world('gizmoUpdate',{delta:deltaTo(11)}),true);
  assert.ok(Math.abs(await world('gizmoAngle')-45)<.01,'15 degree rotation snap');
  assert.equal(await world('gizmoUpdate',{delta:deltaTo(24)}),true);
  assert.ok(Math.abs(await world('gizmoAngle')-90)<.01,'Signed quarter turn');
  const rotated=await world('gizmoCommit');
  const obj=rotated.entities.find(e=>e.id===first);
  const [qx,qy,qz,qw]=obj.transform.rotation;
  assert.ok(Math.abs(qx)<.001&&Math.abs(qy)<.001&&Math.abs(Math.abs(qz)-Math.SQRT1_2)<.001&&Math.abs(Math.abs(qw)-Math.SQRT1_2)<.001&&qz*qw>0,'Positive Z quaternion');
  assert.deepEqual(obj.transform.position,initial.position);
  assert.deepEqual(obj.transform.scale,initial.scale);
  assert.deepEqual((await world('undo')).entities.find(e=>e.id===first).transform,initial);
  assert.deepEqual((await world('redo')).entities.find(e=>e.id===first).transform,obj.transform);
  const scale={id:first,axis:0,space:'local',tool:'scale',view,snap:.25};
  const axis=(await world('gizmo',scale)).axes.find(a=>a.axis===0);
  await world('gizmoBegin',{...scale,start:axis.to});
  await world('gizmoUpdate',{delta:axis.to.map((p,i)=>(p-axis.from[i])*.5)});
  const scaled=await world('gizmoCommit');
  assert.ok(Math.abs(scaled.entities.find(e=>e.id===first).transform.scale[0]-1.5)<.001);
  const restored=await world('undo');
  assert.deepEqual(restored.entities.find(e=>e.id===first).transform.scale,obj.transform.scale);
  // Two selected entities use one native group transaction, with the primary as pivot.
  await world('transform',{id:second,position:[100,0,0],scale:[-1,2,1]});
  const beforeGroup=await world('get');
  const uniform=(await world('gizmo',scale)).uniform;
  assert.ok(Array.isArray(uniform)&&uniform.length===2);
  assert.equal(await world('gizmoBegin',{...scale,ids:[second,first],axis:3,start:uniform,snap:.25}),true);
  assert.equal(await world('gizmoUpdate',{delta:[33,0]}),true);
  assert.equal(await world('gizmoFactor'),1.5);
  const group=await world('gizmoCommit');
  assert.equal(group.revision,beforeGroup.revision+1);
  for(const id of [first,second]){
   const before=beforeGroup.entities.find(e=>e.id===id),after=group.entities.find(e=>e.id===id);
   for(let i=0;i<3;++i)assert.ok(Math.abs(after.transform.scale[i]-before.transform.scale[i]*1.5)<.001);
  }
  assert.ok(Math.abs(group.entities.find(e=>e.id===second).transform.position[0]-150)<.001);
  assert.deepEqual((await world('undo')).entities,beforeGroup.entities);
  assert.deepEqual((await world('redo')).entities,group.entities);
  console.log('PASS multi-edit, orthographic native rotation, local and group snapping scale, atomic undo/redo');
 }finally{await bridge.close();}
 assert.equal(bridge.child.exitCode,0);
}
run().catch(error=>{console.error(error);process.exitCode=1;});
