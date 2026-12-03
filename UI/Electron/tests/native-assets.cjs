'use strict';
const {Bridge}=require('../desktop/bridge.cjs');
const {createProject}=require('../desktop/projects.cjs');
const assert=require('node:assert/strict');
const fs=require('node:fs');
const os=require('node:os');
const path=require('node:path');

async function run(){
 const exe=path.resolve(process.argv[2]);
 const root=fs.mkdtempSync(path.join(os.tmpdir(),'stratum-asset-qa-'));
 const project=createProject(root,{name:'Asset QA',description:''});
 const other=createProject(root,{name:'Isolated',description:''});
 const b=new Bridge(exe,[],{cwd:path.dirname(exe)});
 const asset=(command,args={})=>b.request('assets',{command,args});
 try{
  await b.ready;
  const bound=await asset('bind',{root:project.root,project:project.id});
  assert.ok(bound.some(item=>item.id==='engine:cube'));
  await assert.rejects(asset('bind',{root:other.root,project:other.id}),/another project/);
  await asset('mkdir',{name:'Props'});
  await asset('mkdir',{name:'Copies'});
  const list=await asset('primitive',{name:'Ball',folder:'Props',primitive:'sphere'});
  const id=list.find(item=>item.path==='Props/Ball.stratumprimitive').id;
  assert.ok(id);
  const moved=await asset('rename',{path:'Props/Ball.stratumprimitive',name:'Ball2.stratumprimitive'});
  assert.equal(moved.find(item=>item.path==='Props/Ball2.stratumprimitive').id,id);
  const movedAgain=await asset('move',{path:'Props/Ball2.stratumprimitive',folder:''});
  assert.equal(movedAgain.find(item=>item.path==='Ball2.stratumprimitive').id,id);
  const copied=await asset('copy',{path:'Ball2.stratumprimitive',folder:'Copies'});
  assert.notEqual(copied.find(item=>item.path==='Copies/Ball2.stratumprimitive').id,id);
  assert.equal((await asset('resolve',{id})).primitive,'sphere');
  await assert.rejects(asset('mkdir',{folder:'../Config',name:'Escaped'}),/Invalid asset path/);
  await assert.rejects(asset('mkdir',{folder:'',name:'COM1'}),/Reserved Windows asset name/);
  const link=path.join(project.root,'Content','Escape');
  fs.symlinkSync(path.join(other.root,'Content'),link,'junction');
  try{
   await assert.rejects(asset('mkdir',{folder:'Escape',name:'Escaped'}),/regular asset directory/);
   assert.ok(!(await asset('list')).some(item=>item.path==='Escape'));
  }finally{fs.rmdirSync(link);}
  const cube=await b.request('thumbnail',{primitive:'cube'});
  const sphere=await b.request('thumbnail',{primitive:'sphere'});
  assert.ok(cube.url.startsWith('data:image/bmp;base64,'));
  assert.notEqual(cube.url,sphere.url);
  const bmp=Buffer.from(cube.url.split(',')[1],'base64');
  assert.equal(bmp.toString('ascii',0,2),'BM');
  assert.equal(bmp.readUInt32LE(18),96);
  assert.ok(new Set(bmp.subarray(54)).size>8);
  const trashed=await asset('trash',{path:'Ball2.stratumprimitive'});
  assert.ok(trashed.some(item=>item.id===id&&item.missing));
  await assert.rejects(asset('resolve',{id}),/missing/);
  const large=path.join(project.root,'Content','Bulk');
  fs.mkdirSync(large);
  for(let i=0;i<1000;i++)fs.writeFileSync(path.join(large,'asset-'+i+'.txt'),'');
  const bulk=(await asset('list')).filter(item=>item.path.startsWith('Bulk/')&&!item.missing);
  assert.equal(bulk.length,1000);
  assert.equal(new Set(bulk.map(item=>item.id)).size,1000);
  const brush=(await asset('brush',{name:'Wedge',primitive:'wedge'})).find(item=>item.path==='Wedge.stratumbrush');
  assert.equal((await asset('resolve',{id:brush.id})).brush.primitive,'wedge');
  const bad=path.join(other.root,'Content','.stratum-assets.json');
  fs.writeFileSync(bad,'{"version":17}');
  const isolated=new Bridge(exe,[],{cwd:path.dirname(exe)});
  try{
   await isolated.ready;
   await assert.rejects(isolated.request('assets',{command:'bind',args:{root:other.root,project:other.id}}),/Unsupported or foreign asset registry/);
   assert.equal(fs.readFileSync(bad,'utf8'),'{"version":17}');
  }finally{await isolated.close();}
  console.log('PASS 1,000-file scan, reusable Brush descriptor and rejection of corrupt registry');
  console.log('PASS native asset identifiers, moves/copy/trash, project isolation, traversal/junction rejection and real GPU thumbnails');
 }finally{await b.close();fs.rmSync(root,{recursive:true,force:true});}
 assert.equal(b.child.exitCode,0);
}
run().catch(error=>{console.error(error);process.exitCode=1;});
