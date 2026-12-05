'use strict';
const path=require('node:path');
const {ShaderValidator}=require('./shader-validation.cjs');
const previewPrefix='data:image/bmp;base64,';
function validateMaterialPreview(result){
 const side=result?.backend==='Vulkan'?384:result?.backend==='OpenGL'?192:0;
 if(!side||result.width!==side||result.height!==side||typeof result.url!=='string'||!result.url.startsWith(previewPrefix))throw Error('Invalid native material preview');
 const encoded=result.url.slice(previewPrefix.length),size=54+side*side*3;
 if(encoded.length!==Math.ceil(size/3)*4)throw Error('Invalid native material preview size');
 const bytes=Buffer.from(encoded,'base64');
 if(bytes.length!==size||bytes.toString('base64')!==encoded||bytes.toString('ascii',0,2)!=='BM'||bytes.readUInt32LE(2)!==size||bytes.readUInt32LE(10)!==54||bytes.readUInt32LE(14)!==40||bytes.readInt32LE(18)!==side||bytes.readInt32LE(22)!==side||bytes.readUInt16LE(26)!==1||bytes.readUInt16LE(28)!==24||bytes.readUInt32LE(30)!==0)throw Error('Invalid native material preview BMP');
 if(result.execution!==undefined&&(!["descriptor","graph"].includes(result.execution)))throw Error("Invalid native material preview execution");
 return {url:result.url,backend:result.backend,width:side,height:side,...(result.execution===undefined?{}:{execution:result.execution})};
}
// Single project-owned document window. Only its exact main frame may invoke these commands.
class MaterialEditorWindow {
 constructor({BrowserWindow,dialog,url,parent,owner}){Object.assign(this,{BrowserWindow,dialog,url,parent,owner});}
 get active(){return !!this.window&&!this.window.isDestroyed();}
 async open(args){
  if(this.active){this.window.focus();throw Error('Close the current Material Editor first');}
  if(this.opening)throw Error('Material Editor opening');this.opening=true;
  try{
   const owner=this.owner();if(!owner)throw Error('Asset registry unavailable');
   const listing=await owner.native('list');let asset;
   if(args?.id){asset=listing.find(a=>a.id===args.id&&a.kind==='material'&&a.root==='project'&&!a.error&&!a.missing);if(!asset)throw Error('Material unavailable');asset={...asset,...await owner.native('resolve',{id:asset.id})};}
   const folder=asset?asset.path.split('/').slice(0,-1).join('/'):args?.folder;
   if(typeof folder!=='string'||folder.length>1024)throw Error('Invalid folder');
   const textures=listing.filter(a=>a.kind==='texture'&&a.root==='project'&&!a.error&&!a.missing);
   const texture=args?.texture;if(texture&&!textures.some(a=>a.id===texture))throw Error('Texture unavailable');
   if(this.owner()!==owner)throw Error('Project changed');
   const win=new this.BrowserWindow({parent:this.parent,width:1440,height:900,minWidth:1050,minHeight:680,show:false,backgroundColor:'#171717',title:'Material Editor — Stratum',webPreferences:{preload:path.join(__dirname,'material-editor-preload.cjs'),sandbox:true,contextIsolation:true,nodeIntegration:false}});
   this.window=win;this.session={owner,asset,folder,textures,texture,dirty:false,busy:false,listing:null,shaderValidator:new ShaderValidator()};
   win.webContents.setWindowOpenHandler(()=>({action:'deny'}));win.webContents.on('will-navigate',(e,url)=>{if(url!==this.url)e.preventDefault();});
   win.on('close',e=>{if(this.session.busy){e.preventDefault();return;}if(this.session.dirty&&!this.session.discard){e.preventDefault();if(this.session.confirming)return;this.session.confirming=true;this.dialog.showMessageBox(win,{type:'warning',message:'Discard unsaved material graph changes?',buttons:['Keep Editing','Discard'],defaultId:0,cancelId:0}).then(r=>{if(r.response===1){this.session.discard=true;win.close();}}).finally(()=>{if(this.session)this.session.confirming=false;});}});
   return await new Promise((resolve,reject)=>{win.once('closed',async()=>{const session=this.session,result=session.listing;this.window=null;this.session=null;try{if(session.previewRequested&&this.owner()===session.owner)await session.owner.bridge.request('materialPreviewRelease');}catch{/* bridge shutdown also releases the device */}finally{resolve(result);}});win.once('ready-to-show',()=>win.show());win.loadURL(this.url).catch(err=>{reject(err);win.destroy();});});
  }finally{this.opening=false;}
 }
 async action(e,action,args){
  const w=this.window,s=this.session;
  if(!this.active||!s||e.sender!==w.webContents||e.senderFrame!==w.webContents.mainFrame||e.senderFrame.url!==this.url||e.senderFrame.detached||this.owner()!==s.owner)throw Error('Untrusted material editor IPC');
  if(action==='get')return {asset:s.asset,textures:s.textures,texture:s.texture};
  if(action==='dirty'){s.dirty=!!args;return null;}
  if(!['compile','save','renderPreview','buildShader'].includes(action)||!args||Buffer.byteLength(JSON.stringify(args))>15000)throw Error('Invalid material graph request');
  if(action==='compile')return s.owner.native('compileShaderGraph',{graph:args.graph});
  if(action==='buildShader'){
   // Always regenerate trusted shader source from the graph on the native side.
   // Renderer-provided source, command lines and paths are never accepted.
   if(s.shaderBuildBusy)throw Error('Shader compiler already running');s.shaderBuildBusy=true;
   try{const report=await s.owner.native('compileShaderGraph',{graph:args.graph});
    if(!this.active||this.session!==s||this.owner()!==s.owner)throw Error('Project changed');
    const result=await s.shaderValidator.build(report.shader);
    if(!this.active||this.session!==s||this.owner()!==s.owner)throw Error('Project changed');return result;
   }finally{s.shaderBuildBusy=false;}
  }
  if(action==='renderPreview'){
   if(!['sphere','cube','plane'].includes(args.primitive))throw Error('Invalid preview shape');
   const camera=args.camera;
   if(camera!==undefined){const bounds={yaw:[-360,360],pitch:[-85,85],distance:[140,900],panX:[-200,200],panY:[-200,200],lightYaw:[-360,360],background:[0,.3]};
    if(!camera||typeof camera!=='object'||Object.keys(camera).length!==7||Object.entries(bounds).some(([k,[min,max]])=>!Number.isFinite(camera[k])||camera[k]<min||camera[k]>max))throw Error('Invalid preview camera');}
   if(s.previewBusy)throw Error('Preview already rendering');s.previewBusy=true;
   let result;try{
   if(!this.active||this.session!==s||this.owner()!==s.owner)throw Error('Project changed');
   s.previewRequested=true;result=await s.owner.bridge.request('materialThumbnail',{primitive:args.primitive,graph:args.graph,...(camera===undefined?{}:{camera})});}finally{s.previewBusy=false;}
   if(!this.active||this.session!==s||this.owner()!==s.owner)throw Error('Project changed');
   return validateMaterialPreview(result);
  }
  if(s.busy)throw Error('Save in progress');s.busy=true;
  try{const listing=await s.owner.action(s.asset?'updateMaterial':'material',s.asset?{id:s.asset.id,graph:args.graph}:{folder:s.folder,name:args.name,graph:args.graph});
   const asset=listing.find(a=>s.asset?a.id===s.asset.id:a.path===(s.folder?s.folder+'/':'')+args.name+'.stratummaterial'&&a.root==='project');if(!asset||asset.error)throw Error('Saved material not found');s.asset=asset;s.listing=listing;s.dirty=false;return asset;
  }finally{s.busy=false;}
 }
}
module.exports={MaterialEditorWindow,validateMaterialPreview};
