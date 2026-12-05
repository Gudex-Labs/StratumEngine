'use strict';
const path=require('node:path');
function validateSettings(s){
 if(!s||Object.keys(s).length!==7||![0,1].includes(s.mipmaps)||![0,1,2].includes(s.filter)||![0,1,2].includes(s.addressU)||![0,1,2].includes(s.addressV)||![1,2,4,8,16,32,64,128,256,512,1024,2048,4096,8192].includes(s.maxSize)||![0,1].includes(s.flipGreen)||![1,2,4,8,16].includes(s.anisotropy))throw Error('Invalid texture settings');
 return {mipmaps:s.mipmaps,filter:s.filter,addressU:s.addressU,addressV:s.addressV,maxSize:s.maxSize,flipGreen:s.flipGreen,anisotropy:s.anisotropy};
}
function validateFrame(f){
 if(!f||!Number.isInteger(f.width)||!Number.isInteger(f.height)||f.width<1||f.height<1||f.width>256||f.height>256||typeof f.rgba!=='string'||f.rgba.length!==f.width*f.height*8||!/^[0-9a-f]+$/.test(f.rgba))throw Error('Invalid native texture preview');
 return {width:f.width,height:f.height,rgba:f.rgba};
}
class TextureEditorWindow {
 constructor({BrowserWindow,dialog,url,parent,owner}){Object.assign(this,{BrowserWindow,dialog,url,parent,owner});}
 get active(){return !!this.window&&!this.window.isDestroyed();}
 async open(args){
  if(this.active||this.opening){this.window?.focus();throw Error('Close the current Texture Editor first');}
  this.opening=true;
  try{
   const owner=this.owner();if(!owner||typeof args?.id!=='string')throw Error('Texture unavailable');
   const listing=await owner.native('list');const asset=listing.find(a=>a.id===args.id&&a.kind==='texture'&&a.root==='project'&&!a.error&&!a.missing);
   if(!asset||!asset.texture?.settings||this.owner()!==owner)throw Error('Texture unavailable');
   const win=new this.BrowserWindow({parent:this.parent,width:1120,height:780,minWidth:840,minHeight:570,show:false,backgroundColor:'#171717',title:asset.name+' — Texture Editor',webPreferences:{preload:path.join(__dirname,'texture-editor-preload.cjs'),sandbox:true,contextIsolation:true,nodeIntegration:false}});
   this.window=win;const s=this.session={owner,asset,busy:false,previewBusy:false,dirty:false,listing:null};
   win.webContents.setWindowOpenHandler(()=>({action:'deny'}));win.webContents.on('will-navigate',(e,url)=>{if(url!==this.url)e.preventDefault();});
   win.on('close',e=>{if(s.busy){e.preventDefault();return;}if(s.dirty&&!s.discard){e.preventDefault();if(s.confirming)return;s.confirming=true;this.dialog.showMessageBox(win,{type:'warning',message:'Discard unsaved texture settings?',buttons:['Keep Editing','Discard'],defaultId:0,cancelId:0}).then(r=>{if(r.response===1&&this.session===s){s.discard=true;win.close();}}).catch(()=>{}).finally(()=>{s.confirming=false;});}});
   return await new Promise((resolve,reject)=>{win.once('closed',()=>{this.window=null;this.session=null;resolve(s.listing);});win.once('ready-to-show',()=>win.show());win.loadURL(this.url).catch(e=>{reject(e);win.destroy();});});
  }finally{this.opening=false;}
 }
 async action(e,action,args){
  const w=this.window,s=this.session;
  const trusted=()=>this.active&&this.session===s&&s&&e.sender===w.webContents&&e.senderFrame===w.webContents.mainFrame&&e.senderFrame.url===this.url&&!e.senderFrame.detached&&this.owner()===s.owner;
  if(!trusted())throw Error('Untrusted texture editor IPC');
  if(action==='get')return s.asset;
  if(action==='dirty'){if(typeof args!=='boolean')throw Error('Invalid dirty state');s.dirty=args;return null;}
  if(!['preview','save','reimport'].includes(action))throw Error('Unknown texture editor command');
  if(action!=='reimport'){
   if(!args||Buffer.byteLength(JSON.stringify(args))>2048)throw Error('Invalid texture request');
   const settings=validateSettings(args.settings),format=args.format;
   if(![1,2,3].includes(format)||(s.asset.texture.format===3)!==(format===3)||(settings.flipGreen&&format!==2))throw Error('Invalid texture format');
   if(action==='preview'){
    if(!Number.isInteger(args.mip)||args.mip<0||args.mip>13||!Number.isInteger(args.channel)||args.channel<0||args.channel>4)throw Error('Invalid preview options');
    if(s.previewBusy||s.busy)throw Error('Texture editor busy');s.previewBusy=true;
    try{const result=await s.owner.native('inspectTexture',{id:s.asset.id,settings,format,mip:args.mip,channel:args.channel});if(!trusted())throw Error('Project changed');return validateFrame(result);}finally{s.previewBusy=false;}
   }
  }
  if(s.busy||s.previewBusy)throw Error('Texture editor busy');
  if(action==='reimport'&&s.dirty)throw Error('Save texture settings before reimport');
  s.busy=true;
  try{
   const result=await s.owner.action(action==='save'?'updateTextureSettings':'reimportTexture',action==='save'?{id:s.asset.id,settings:validateSettings(args.settings),format:args.format}:{id:s.asset.id});
   if(!trusted())throw Error('Project changed');if(result===null)return s.asset;
   const asset=result.find(a=>a.id===s.asset.id&&a.kind==='texture'&&!a.error&&!a.missing);
   if(!asset)throw Error('Saved texture not found');s.asset=asset;s.listing=result;s.dirty=false;return asset;
  }finally{s.busy=false;}
 }
}
module.exports={TextureEditorWindow,validateSettings,validateFrame};
