'use strict';
const fs = require('node:fs');
const path = require('node:path');
const {randomUUID} = require('node:crypto');
const {projectName,readProject} = require('./projects.cjs');
const EXT='.stratumscene', LIMIT=1700000;
const editable=new Set(['metadata','get','create','duplicate','destroy','rename','active','transform','parent','component','clear','batch','undo','redo','pick','gizmo','gizmoBegin','gizmoUpdate','gizmoCancel','gizmoCommit','brushEdit','brushSurface','brushInfo','brushPick','brushOutline','grid']);
const key=p=>process.platform==='win32'?p.toLowerCase():p;

function maps(project) {
  const fresh=readProject(project.manifestPath);
  if(fresh.id!==project.id||key(fresh.root)!==key(project.root)) throw new Error('Project identity changed');
  const dir=path.join(fresh.root,'Maps');
  try{fs.mkdirSync(dir)}catch(error){if(error.code!=='EEXIST')throw error;}
  if(!fs.lstatSync(dir).isDirectory()||key(fs.realpathSync(dir))!==key(dir))
    throw new Error('Project Maps must be a direct regular directory');
  return dir;
}
function sceneFile(project,file) {
  const dir=maps(project);
  if(typeof file!=='string'||!path.isAbsolute(file)||key(path.dirname(file))!==key(dir)||
     path.extname(file).toLowerCase()!==EXT)throw new Error('Choose a .stratumscene inside this project Maps folder');
  projectName(path.basename(file,path.extname(file)));
}
function readScene(project,file) {
  sceneFile(project,file);
  const stat=fs.lstatSync(file);
  if(!stat.isFile()||stat.isSymbolicLink()||stat.size>LIMIT||key(fs.realpathSync(file))!==key(file))
    throw new Error('Expected a regular .stratumscene file');
  const fd=fs.openSync(file,'r');
  try{
    const data=Buffer.alloc(stat.size+1);
    let total=0;
    while(total<data.length){
      const n=fs.readSync(fd,data,total,data.length-total,null);
      if(!n)break;
      total+=n;
    }
    if(total!==stat.size)throw new Error('Level changed while reading');
    return JSON.parse(data.subarray(0,total).toString('utf8'));
  }finally{fs.closeSync(fd);}
}
function saveScene(project,file,value,replace) {
  sceneFile(project,file);
  const bytes=Buffer.from(JSON.stringify(value)+'\n');
  if(bytes.length>LIMIT)throw new Error('Level exceeds maximum file size');
  const temp=path.join(path.dirname(file),'.stratum-'+randomUUID()+'.tmp');
  const fd=fs.openSync(temp,'wx',0o600);
  try {
    try{fs.writeFileSync(fd,bytes);fs.fsyncSync(fd)}finally{fs.closeSync(fd);}
    sceneFile(project,file);
    if(replace){
      if(JSON.stringify(readScene(project,file))!==JSON.stringify(replace))throw new Error('Level changed on disk; save under a new name');
      fs.renameSync(temp,file);
    }else fs.linkSync(temp,file);
  }finally{try{fs.unlinkSync(temp)}catch(error){if(error.code!=='ENOENT')throw error;}}
}
function activeFile(project) {
  const folder=maps(project),pointer=path.join(folder,'.stratum-active-level.json');
  try{
    const stat=fs.lstatSync(pointer);
    if(!stat.isFile()||stat.isSymbolicLink()||stat.size>1024||key(fs.realpathSync(pointer))!==key(pointer))
      throw new Error('Invalid active level pointer');
    const name=JSON.parse(fs.readFileSync(pointer,'utf8'));
    if(typeof name!=='string'||path.basename(name)!==name)throw new Error('Invalid active level name');
    const file=path.join(folder,name);
    sceneFile(project,file);
    return file;
  }catch(error){if(error.code!=='ENOENT')throw error;return path.join(folder,'Untitled'+EXT);}
}
function rememberFile(project,file) {
  sceneFile(project,file);
  const folder=maps(project),pointer=path.join(folder,'.stratum-active-level.json');
  if(fs.existsSync(pointer)) {
    const prev=fs.lstatSync(pointer);
    if(!prev.isFile()||prev.isSymbolicLink()||key(fs.realpathSync(pointer))!==key(pointer))
      throw new Error('Invalid active level pointer');
  }
  const temp=path.join(folder,'.stratum-active-'+randomUUID()+'.tmp');
  const fd=fs.openSync(temp,'wx',0o600);
  try{
    try{fs.writeFileSync(fd,JSON.stringify(path.basename(file))+'\n');fs.fsyncSync(fd)}finally{fs.closeSync(fd);}
    fs.renameSync(temp,pointer);
  }finally{try{fs.unlinkSync(temp)}catch(error){if(error.code!=='ENOENT')throw error;}}
}
class LevelSession {
  constructor(project,bridge,dialog,win){
    this.project=project;this.bridge=bridge;this.dialog=dialog;this.win=win;
    this.file=null;this.disk=null;this.tail=Promise.resolve();
  }
  native(command,args={}){return this.bridge.request('world',{command,args});}
  run(task){
    const result=this.tail.then(task);this.tail=result.catch(()=>{});return result;
  }
  async initialize(){
    const file=activeFile(this.project);
    try{
      const scene=readScene(this.project,file);
      const state=await this.native('load',{project:this.project.id,scene});
      this.file=file;this.disk=scene;return state;
    }catch(error){
      if(error.code!=='ENOENT')throw error;
      await this.native('new',{project:this.project.id,id:randomUUID(),name:'Untitled'});
      return this.write(path.join(maps(this.project),'Untitled'+EXT),false);
    }
  }
  async write(file,replace){
    const {scene,revision}=await this.native('export');
    saveScene(this.project,file,scene,replace?this.disk:null);
    rememberFile(this.project,file);
    this.file=file;this.disk=scene;
    return this.native('saved',{revision});
  }
  async save(as=false){
    if(this.file&&!as)return this.write(this.file,true);
    const result=await this.dialog.showSaveDialog(this.win,{title:'Save Level As',
      defaultPath:path.join(maps(this.project),'New Level'+EXT),filters:[{name:'Stratum Level',extensions:['stratumscene']}]});
    return result.canceled||!result.filePath?null:this.write(result.filePath,false);
  }
  async canReplace(){
    const state=await this.native('gizmoCancel');
    if(!state?.dirty)return true;
    const {response}=await this.dialog.showMessageBox(this.win,{type:'warning',title:'Unsaved level',
      message:'Save changes to '+state.name+'?',buttons:['Save','Discard','Cancel'],defaultId:0,cancelId:2});
    return response===1||(response===0&&!!await this.save());
  }
  async openFile(file){
    const scene=readScene(this.project,file);
    const state=await this.native('load',{project:this.project.id,scene});
    rememberFile(this.project,file);
    this.file=file;this.disk=scene;return state;
  }
  action(command,args){
    return this.run(async()=>{
      if(editable.has(command)){
        const p=args??{};
        if(Array.isArray(p)||typeof p!=='object'||Buffer.byteLength(JSON.stringify(p))>16384)throw new Error('Invalid world command');
        return this.native(command,p);
      }
      if(command==='save'||command==='saveAs')return this.save(command==='saveAs');
      if(command==='new'){
        if(!await this.canReplace())return null;
        const state=await this.native('new',{project:this.project.id,id:randomUUID(),name:'Untitled'});
        this.file=null;this.disk=null;return state;
      }
      if(command==='open'){
        const d=await this.dialog.showOpenDialog(this.win,{title:'Open Level',defaultPath:maps(this.project),
          properties:['openFile'],filters:[{name:'Stratum Level',extensions:['stratumscene']}]});
        if(d.canceled||!await this.canReplace())return null;
        return this.openFile(d.filePaths[0]);
      }
      throw new Error('Unknown level command');
    });
  }
}
module.exports={LevelSession,readScene,saveScene};
