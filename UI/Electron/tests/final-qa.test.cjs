'use strict';
const {test}=require('node:test'),assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path');
const {readProject}=require('../desktop/projects.cjs');
const {distribution,summarizeSwaps}=require('./qa-metrics.cjs');
const fixture=path.resolve(__dirname,'../../../examples/ViewportValidation');
const scene=JSON.parse(fs.readFileSync(path.join(fixture,'Maps/Untitled.stratumscene')));
test('ViewportValidation is separate, editable, and preserves original Brush Workshop CSG',()=>{
 const p=readProject(path.join(fixture,'ViewportValidation.stratum'));
 const base=JSON.parse(fs.readFileSync(path.join(fixture,'../BrushWorkshop/Maps/Untitled.stratumscene')));
 assert.equal(p.name,scene.name);assert.notEqual(scene.id,base.id);
 assert.deepEqual(scene.entities.slice(0,base.entities.length),base.entities);
 const ids=new Set(scene.entities.map(e=>e.id));assert.equal(ids.size,scene.entities.length);assert.equal(scene.nextEntity,Math.max(...ids)+1);
 for(const e of scene.entities){assert.ok(e.parent===0||ids.has(e.parent));assert.ok(e.transform.scale.every(v=>Number.isFinite(v)&&Math.abs(v)>=.001));}
 assert.ok(scene.entities.some(e=>e.transform.scale.some(v=>v<0)));
 assert.ok(scene.entities.some(e=>e.parent&&scene.entities.find(p=>p.id===e.parent).parent));
 for(const primitive of ['box','staircase','cylinder','cone','sphere'])assert.ok(scene.entities.some(e=>e.components.brush?.primitive===primitive));
 assert.ok(scene.entities.some(e=>e.components.brush?.operation==='subtract'));
});
test('eight validation poses have finite noncollinear camera bases',()=>{
 const poses=JSON.parse(fs.readFileSync(path.join(fixture,'poses.json')));assert.equal(Object.keys(poses).length,8);
 for(const p of Object.values(poses)){
  const d=p.camera.eye.map((v,i)=>v-p.camera.target[i]),up=p.viewport.up;
  assert.ok([...d,...up].every(Number.isFinite));assert.ok(Math.hypot(d[1]*up[2]-d[2]*up[1],d[2]*up[0]-d[0]*up[2],d[0]*up[1]-d[1]*up[0])>0);
 }
});
test('benchmark quantiles exclude missing values and reject gaps or readback',()=>{
 assert.deepEqual(distribution([null,undefined,4,1,3,2,NaN]),{n:4,p50:2,p95:4});assert.equal(distribution([null]),null);
 const rows=Array.from({length:1000},(_,i)=>({presented:121+i,atMs:i*20,frameMs:4,errors:0,debugHigh:0,framebufferReadBytes:0,draws:2,width:960,height:540,mode:'lit'}));
 assert.equal(summarizeSwaps(rows).swapsPerSecond,50);assert.equal(summarizeSwaps(rows).ms.gpuTagged,null);
 rows[42].framebufferReadBytes=4;assert.throws(()=>summarizeSwaps(rows));rows[42].framebufferReadBytes=0;rows[42].presented++;assert.throws(()=>summarizeSwaps(rows));
});
test('QA launch is opt-in and rejects paths outside isolated out/qa',()=>{
 const os=require('node:os');const {qaLaunch}=require('../desktop/qa-launch.cjs');
 assert.equal(qaLaunch('not-a-real-root',{}),null);
 const root=fs.mkdtempSync(path.join(os.tmpdir(),'stratum-final-'));
 try{
  const qa=path.join(root,'out','qa','run');fs.mkdirSync(qa,{recursive:true});const p=path.join(qa,'project');fs.cpSync(fixture,p,{recursive:true});
  const profile=path.join(qa,'profile');fs.mkdirSync(profile);
  const env={STRATUM_QA_PROJECT:path.join(p,'ViewportValidation.stratum'),STRATUM_QA_PROFILE:profile,STRATUM_QA_RESULT:path.join(qa,'result.json')};
  assert.equal(qaLaunch(root,env).project.name,'ViewportValidation');
  assert.throws(()=>qaLaunch(root,{...env,STRATUM_QA_PROFILE:root}),/inside out\/qa/);
  assert.throws(()=>qaLaunch(root,{...env,STRATUM_QA_RESULT:path.join(root,'result.json')}),/inside out\/qa/);
 }finally{fs.rmSync(root,{recursive:true,force:true});}
});

test('offscreen QA isolates project ownership across native bridge lifecycles',async()=>{
 const {withProjectBridge}=require('./native-final-viewport.cjs');
 const events=[];let live=0;
 class BoundBridge {
  constructor(){assert.equal(live++,0,'previous process must exit before next starts');this.child={exitCode:null};this.ready=Promise.resolve({version:'0.1.0-editor.hwnd.8'});events.push('start');}
  async request(method,{command,args}){
   assert.equal(method,'world');assert.equal(command,'load');
   if(this.project&&this.project!==args.project)throw new Error('World belongs to another project');
   this.project=args.project;events.push(args.project);return {entities:args.scene.entities};
  }
  async close(){assert.equal(live--,1);this.child.exitCode=0;events.push('close');}
 }
 const p='validation',q='baseline',s={entities:[]};
 await withProjectBridge(BoundBridge,'test.exe',p,s,async({world})=>{
  await assert.rejects(world('load',{project:q,scene:s}),/World belongs to another project/);
  await world('load',{project:p,scene:s});
 });
 assert.equal(await withProjectBridge(BoundBridge,'test.exe',q,s,async()=>42),42);
 assert.deepEqual(events,['start',p,p,'close','start',q,'close']);assert.equal(live,0);
 await assert.rejects(withProjectBridge(BoundBridge,'test.exe',p,s,async()=>{throw new Error('phase failed');}),/phase failed/);
 assert.equal(live,0,'failed phase must close its process');
 class BadExit extends BoundBridge{async close(){await super.close();this.child.exitCode=1;}}
 await assert.rejects(withProjectBridge(BadExit,'test.exe',q,s,async()=>{}),/did not shut down cleanly/);
});
