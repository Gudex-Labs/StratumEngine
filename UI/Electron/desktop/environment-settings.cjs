'use strict';
const fs=require('node:fs');
const path=require('node:path');
const {readJson,writeJson}=require('./projects.cjs');

const studio=Object.freeze({texture:'',intensity:.6,yaw:0,samples:8});
function settings(value,projectId){
  if(!value||typeof value!=='object'||Array.isArray(value)||Object.keys(value).length!==4)
    throw Error('Invalid environment lighting settings.');
  const {texture,intensity,yaw,samples}=value;
  if(typeof texture!=='string'||(texture!==''&&
    (!texture.startsWith(projectId+':')||!/^[1-9][0-9]{0,7}$/.test(texture.slice(projectId.length+1)))))
    throw Error('Select an HDRI from this project.');
  if(!Number.isFinite(intensity)||intensity<0||intensity>4||!Number.isFinite(yaw)||Math.abs(yaw)>180||![8,16,32].includes(samples))
    throw Error('Intensity must be 0–4, rotation −180° to 180°, and samples 8, 16 or 32.');
  return {texture,intensity,yaw,samples};
}
function isHdri(item){
  const t=item?.texture;
  return item?.kind==='texture'&&!item.missing&&t?.format===3&&Number.isInteger(t.height)&&t.height>0&&t.width===t.height*2;
}
function settingsPath(project,create=false){
  const dir=path.join(project.root,'Config');
  if(create){try{fs.mkdirSync(dir);}catch(e){if(e.code!=='EEXIST')throw e;}}
  const stat=fs.lstatSync(dir);
  if(!stat.isDirectory()||stat.isSymbolicLink())throw Error('Project Config must be a regular folder.');
  return path.join(dir,'Environment.json');
}
function read(project){
  try{
    const {schemaVersion,...value}=readJson(settingsPath(project));
    if(schemaVersion!==1)throw Error('Unsupported environment settings version.');
    return {value:settings(value,project.id),warning:''};
  }catch(e){
    return {value:studio,warning:e.code==='ENOENT'?'':'Environment settings could not be read. Studio lighting is active. '+e.message};
  }
}
function write(project,value){
  const file=settingsPath(project,true);
  try{
    const stat=fs.lstatSync(file);
    if(!stat.isFile()||stat.isSymbolicLink())throw Error('Environment.json must be a regular file.');
  }catch(e){if(e.code!=='ENOENT')throw e;}
  writeJson(file,{schemaVersion:1,...settings(value,project.id)});
}
module.exports={studio,settings,isHdri,read,write};
