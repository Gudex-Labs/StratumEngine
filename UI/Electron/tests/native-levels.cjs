'use strict';
const assert=require('node:assert/strict');
const fs=require('node:fs');
const os=require('node:os');
const path=require('node:path');
const {Bridge}=require('./diagnostic-bridge.cjs');
const {createProject}=require('../desktop/projects.cjs');
const {LevelSession}=require('../desktop/levels.cjs');

async function run(){
 const exe=path.resolve(process.argv[2]);
 const root=fs.mkdtempSync(path.join(os.tmpdir(),'stratum-level-e2e-'));
 const project=createProject(root,{name:'Level Storage QA',description:''});
 const alternate=path.join(project.root,'Maps','Brush Level.stratumscene');
 let bridge;
 const open=async()=>{
  bridge=new Bridge(exe,[],{cwd:path.dirname(exe)});
  await bridge.ready;
  const session=new LevelSession(project,bridge,{showSaveDialog:async()=>({canceled:false,filePath:alternate})},null);
  const loaded=await session.initialize();
  return {session,loaded};
 };
 try{
  const {session,loaded}=await open();
  assert.equal(loaded.entities.length,0);
  assert.equal(loaded.dirty,false);
  const created=await session.action('create',{name:'Test Wall',components:{brush:{primitive:'box',operation:'add',size:[400,28,300],segments:12}}});
  assert.ok(created.dirty);
  const edited=await session.action('brushEdit',{id:created.affected,edit:{mode:'face',index:1,delta:[0,0,0],extrude:30}});
  assert.ok(edited.dirty);
  const saved=await session.action('saveAs');
  assert.equal(saved.dirty,false);
  const scene=JSON.parse(fs.readFileSync(alternate,'utf8'));
  assert.equal(scene.entities[0].components.brush.edits[0].extrude,30);
  await bridge.close();
  assert.equal(bridge.child.exitCode,0);
  const reopened=await open();
  assert.equal(reopened.loaded.id,saved.id);
  assert.equal(reopened.loaded.entities[0].name,'Test Wall');
  assert.equal(reopened.loaded.entities[0].components.brush.edits[0].extrude,30);
  assert.equal(reopened.session.file,alternate);
  console.log('PASS disk Save As, active level preference, bridge process restart and native Brush edit restoration');
 }finally{await bridge?.close();fs.rmSync(root,{recursive:true,force:true});}
}
run().catch(error=>{console.error(error);process.exitCode=1;});
