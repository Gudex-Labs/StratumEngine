'use strict';
const assert=require('node:assert/strict');
const fs=require('node:fs');
const os=require('node:os');
const path=require('node:path');
const {test}=require('node:test');
const {createProject}=require('../desktop/projects.cjs');
const {readScene,saveScene}=require('../desktop/levels.cjs');

function setup(t){
  const root=fs.mkdtempSync(path.join(os.tmpdir(),'stratum-level-test-'));
  t.after(()=>fs.rmSync(root,{recursive:true,force:true}));
  const project=createProject(root,{name:'Level QA',description:''});
  return {project,root,file:path.join(project.root,'Maps','Level.stratumscene')};
}

test('scene save is exclusive and detects concurrent file edits',t=>{
  const {project,file}=setup(t),first={format:'StratumScene',version:1,entities:[]};
  saveScene(project,file,first,null);
  assert.deepEqual(readScene(project,file),first);
  assert.throws(()=>saveScene(project,file,{other:true},null),{code:'EEXIST'});
  const second={...first,name:'Second'};
  saveScene(project,file,second,first);
  assert.throws(()=>saveScene(project,file,first,first),/changed on disk/);
  assert.deepEqual(readScene(project,file),second);
});

test('scene files are confined to active project Maps',t=>{
  const {project,root,file}=setup(t);
  assert.throws(()=>saveScene(project,path.join(root,'Outside.stratumscene'),{},null),/inside this project/);
  const other=createProject(root,{name:'Other',description:''});
  saveScene(project,file,{name:'Scene'},null);
  assert.throws(()=>readScene(other,file),/inside this project/);
  fs.writeFileSync(file,'broken');
  assert.throws(()=>readScene(project,file),SyntaxError);
});
