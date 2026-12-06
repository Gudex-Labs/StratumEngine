'use strict';
const fs=require('node:fs');
const path=require('node:path');
const {randomUUID}=require('node:crypto');
const LIMIT=64*1024, MAX_RECENT=30;
const FOLDERS=Object.freeze(['Content','Config','Maps','Saved']);
const ENGINE='0.1.0';
function projectName(raw){
  if(typeof raw!=='string'||raw.length>64||!raw.trim()||raw!==raw.trim()||/[<>:"/\\|?*\u0000-\u001f\u007f]/u.test(raw)||/[. ]$/.test(raw)||/^(?:CON|PRN|AUX|NUL|COM[1-9¹²³]|LPT[1-9¹²³])(?:\.|$)/i.test(raw))throw new Error('Use a project name of 1–64 characters without reserved Windows names, slashes or trailing spaces/dots.');
  return raw;
}
function description(raw=''){if(typeof raw!=='string'||raw.length>2000||raw.includes('\0'))throw new Error('Description must be at most 2000 characters.');return raw;}
function date(raw){if(typeof raw!=='string'||!Number.isFinite(Date.parse(raw))||new Date(raw).toISOString()!==raw)throw new Error('Invalid project timestamp.');return raw;}
function validateManifest(m){
  if(!m||typeof m!=='object'||Array.isArray(m)||m.format!=='StratumProject'||m.schemaVersion!==1)throw new Error('Unsupported or invalid Stratum project format (expected schema 1).');
  if(m.engineVersion!==ENGINE)throw new Error(`Incompatible engine version; expected ${ENGINE}.`);
  if(typeof m.id!=='string'||!/^[a-f0-9]{8}-[a-f0-9]{4}-4[a-f0-9]{3}-[89ab][a-f0-9]{3}-[a-f0-9]{12}$/.test(m.id))throw new Error('Invalid project ID.');
  const createdAt=date(m.createdAt),updatedAt=date(m.updatedAt);if(updatedAt<createdAt)throw new Error('Invalid project timestamp order.');
  if(typeof m.description!=='string')throw new Error('Invalid project description.');
  return {format:'StratumProject',schemaVersion:1,engineVersion:ENGINE,id:m.id,name:projectName(m.name),description:description(m.description),createdAt,updatedAt};
}
function readJson(file){
  const st=fs.lstatSync(file);if(!st.isFile()||st.isSymbolicLink()||st.size>LIMIT)throw new Error('Expected a regular JSON file of at most 64 KiB.');
  const fd=fs.openSync(file,'r');try{const buf=Buffer.alloc(LIMIT+1);let n=0;while(n<buf.length){const k=fs.readSync(fd,buf,n,buf.length-n,null);if(!k)break;n+=k;}if(n>LIMIT)throw new Error('JSON file too large.');return JSON.parse(buf.subarray(0,n).toString('utf8'));}finally{fs.closeSync(fd);}
}
function writeJson(file,value){
  const data=JSON.stringify(value,null,2)+'\n';if(Buffer.byteLength(data)>LIMIT)throw new Error('JSON file too large.');
  const temp=path.join(path.dirname(file),`.stratum-${randomUUID()}.tmp`);let fd;
  try{fd=fs.openSync(temp,'wx',0o600);fs.writeFileSync(fd,data,'utf8');fs.fsyncSync(fd);fs.closeSync(fd);fd=undefined;fs.renameSync(temp,file);}finally{if(fd!==undefined)fs.closeSync(fd);try{fs.unlinkSync(temp)}catch(e){if(e.code!=='ENOENT')throw e;}}
}
function readProject(file){
  if(typeof file!=='string'||!path.isAbsolute(file)||path.extname(file).toLowerCase()!=='.stratum')throw new Error('Select a .stratum project file.');
  const m=validateManifest(readJson(file));const manifestPath=fs.realpathSync(file);const root=path.dirname(manifestPath);
  return {...m,manifestPath,root};
}
function createProject(parent,input){
  const name=projectName(input?.name),desc=description(input?.description);const base=fs.realpathSync(parent);if(!fs.statSync(base).isDirectory())throw new Error('Select a project parent folder.');
  const root=path.join(base,name);const file=path.join(root,`${name}.stratum`);const now=new Date().toISOString();const m={format:'StratumProject',schemaVersion:1,engineVersion:ENGINE,id:randomUUID(),name,description:desc,createdAt:now,updatedAt:now};
  // Exclusive mkdir: never overwrite an existing project or adopt a nonempty directory.
  fs.mkdirSync(root);const made=[];
  try{for(const dir of FOLDERS){const p=path.join(root,dir);fs.mkdirSync(p);made.push(p);}writeJson(file,m);made.push(file);return readProject(file);}catch(e){for(const p of made.reverse()){try{p===file?fs.unlinkSync(p):fs.rmdirSync(p)}catch{}}try{fs.rmdirSync(root)}catch{}throw e;}
}
function updateProject(project,input){
  const current=readProject(project.manifestPath);if(current.id!==project.id)throw new Error('Project identity changed on disk. Reopen the project.');
  const m=validateManifest({...current,name:projectName(input?.name),description:description(input?.description),updatedAt:new Date(Math.max(Date.now(),Date.parse(current.updatedAt))).toISOString()});writeJson(current.manifestPath,m);return readProject(current.manifestPath);
}
const key=p=>process.platform==='win32'?p.toLowerCase():p;
class ProjectStore{
  constructor(directory){this.file=path.join(directory,'recent-projects-v1.json');this.warning='';}
  entries(){try{const raw=readJson(this.file);if(!Array.isArray(raw))throw new Error('Invalid recent project list.');return raw.filter(x=>x&&typeof x.path==='string'&&x.path.length<=4096&&path.isAbsolute(x.path)&&typeof x.name==='string'&&x.name.length<=64&&typeof x.lastOpened==='string'&&Number.isFinite(Date.parse(x.lastOpened))).slice(0,MAX_RECENT);}catch(e){if(e.code!=='ENOENT')this.warning='Could not read recent projects: '+e.message;return [];}}
  list(){this.warning='';const entries=this.entries();return {entries:entries.map(x=>{try{const p=readProject(x.path);return {...x,name:p.name,description:p.description,available:true};}catch(e){return {...x,description:'',available:false,reason:e.message};}}),warning:this.warning};}
  remember(p){const entries=this.entries().filter(x=>key(x.path)!==key(p.manifestPath));const item={path:p.manifestPath,name:p.name,lastOpened:new Date().toISOString()};try{fs.mkdirSync(path.dirname(this.file),{recursive:true});writeJson(this.file,[item,...entries].slice(0,MAX_RECENT));return '';}catch(e){return 'Project opened, but recent history could not be saved: '+e.message;}}
  openRecent(file){if(typeof file!=='string'||!this.entries().some(x=>key(x.path)===key(file)))throw new Error('Project is not in recent history. Use Browse.');return readProject(file);}
  remove(file){if(typeof file!=='string')throw new Error('Invalid recent project.');const entries=this.entries();if(!entries.some(x=>key(x.path)===key(file)))return;writeJson(this.file,entries.filter(x=>key(x.path)!==key(file)));}
}
module.exports={createProject,readProject,updateProject,projectName,validateManifest,ProjectStore,FOLDERS,readJson,writeJson};
