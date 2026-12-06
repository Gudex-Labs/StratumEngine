'use strict';
const {createAssetWindow,controlAssetWindow}=require('./asset-window.cjs');
const {validateMaterialPreview}=require('./mx-preview-contract.cjs');
class MxEditorWindow {
 constructor({BrowserWindow,dialog,url,owner}){
  Object.assign(this,{BrowserWindow,dialog,url,owner});
  this.catalogPages=new WeakMap();
 }
 get active(){return !!this.window&&!this.window.isDestroyed();}
 environmentChanged(){if(this.active&&!this.window.webContents.isDestroyed())this.window.webContents.send('stratum:environment-changed');}
 async open(args){
  if(this.active){
   if(this.window.isMinimized())this.window.restore();
   this.window.focus();
   if(args?.id===this.session?.asset.id)return null;
   throw Error('Close the current MaterialX Editor first');
  }
  if(this.opening)throw Error('MaterialX Editor is opening');
  this.opening=true;
  try{
   const owner=this.owner();if(!owner||typeof args?.id!=='string')throw Error('Material unavailable');
   const listing=await owner.native('list');const asset=listing.find(a=>a.id===args.id&&a.kind==='materialx'&&a.root==='project'&&!a.error&&!a.missing);
   if(!asset||this.owner()!==owner)throw Error('Material unavailable');
   const document=await owner.action('materialxRead',{id:asset.id});
   if(this.owner()!==owner||document?.id!==asset.id||typeof document.originalXml!=='string'||typeof document.xml!=='string')throw Error('Material unavailable');
   const win=createAssetWindow(this.BrowserWindow,{title:asset.name+' — MaterialX Editor',width:1360,minWidth:960,preload:'mx-editor-preload.cjs'});
   this.window=win;const s=this.session={owner,asset,document,listing,busy:false,dirty:false};
   win.webContents.setWindowOpenHandler(()=>({action:'deny'}));win.webContents.on('will-navigate',(e,url)=>{if(url!==this.url)e.preventDefault();});
   win.on('close',e=>{if(s.busy){e.preventDefault();return;}if(s.dirty&&!s.discard){e.preventDefault();if(s.confirming)return;s.confirming=true;this.dialog.showMessageBox(win,{type:'warning',message:'Discard unsaved material changes?',buttons:['Keep Editing','Discard'],defaultId:0,cancelId:0}).then(r=>{if(r.response===1&&this.session===s){s.discard=true;win.close();}}).catch(()=>{}).finally(()=>{s.confirming=false;});}});
   return await new Promise((resolve,reject)=>{
    win.once('closed',()=>{this.window=null;this.session=null;Promise.resolve().then(()=>owner.bridge.request('materialPreviewRelease')).catch(()=>{}).finally(()=>resolve(s.listing));});
    win.once('ready-to-show',()=>win.show());win.loadURL(this.url).catch(e=>{reject(e);win.destroy();});
   });
  }finally{this.opening=false;}
 }
 async action(e,action,args){
  const w=this.window,s=this.session;
  const trusted=()=>this.active&&this.session===s&&s&&e.sender===w.webContents&&e.senderFrame===w.webContents.mainFrame&&e.senderFrame.url===this.url&&!e.senderFrame.detached&&this.owner()===s.owner;
  if(!trusted())throw Error('Untrusted MaterialX editor IPC');
  if(action==='window')return controlAssetWindow(w,args);
  const textures=()=>s.listing.filter(a=>a.kind==='texture'&&a.root==='project'&&!a.error&&!a.missing);
  if(action==='get')return {asset:s.asset,document:s.document,textures:textures()};
  if(action==='textures'){
   const listing=await s.owner.native('list');
   if(!trusted()||!Array.isArray(listing))throw Error('Texture listing unavailable');
   s.listing=listing;
   return textures();
  }
  if(action==='catalog'){
   if(!args||Object.keys(args).length!==1||!Number.isSafeInteger(args.offset)||args.offset<0||args.offset>4096)throw Error('Invalid MaterialX catalog page');
   let pages=this.catalogPages.get(s.owner);
   if(!pages){pages=new Map();this.catalogPages.set(s.owner,pages);}
   if(pages.has(args.offset))return pages.get(args.offset);
   const page=await s.owner.native('materialxCatalog',{offset:args.offset,count:16});
   if(!trusted()||page?.offset!==args.offset||!Number.isSafeInteger(page.total)||page.total<args.offset||page.total>4096||
      !Array.isArray(page.items)||page.items.length!==Math.min(16,page.total-page.offset))throw Error('Invalid MaterialX catalog response or project changed');
   pages.set(args.offset,page);
   return page;
  }
  if(action==='textureThumbnail'){
   if(!args||Object.keys(args).length!==1||typeof args.id!=='string')throw Error('Invalid texture thumbnail request');
   const texture=s.listing.find(a=>a.id===args.id&&a.kind==='texture'&&a.root==='project'&&!a.error&&!a.missing);
   if(!texture)throw Error('Texture unavailable');
   const thumbnail=await s.owner.preview(texture.id,texture.stamp);
   if(!trusted())throw Error('Project changed');
   return thumbnail;
  }
  if(action==='dirty'){if(typeof args!=='boolean')throw Error('Invalid dirty state');s.dirty=args;return null;}
  if(s.busy)throw Error('MaterialX editor busy');
  s.busy=true;
  try{
   if(action==='save'){
    if(!args||Object.keys(args).length!==1||typeof args.xml!=='string'||Buffer.byteLength(args.xml)>12000||!args.xml.trim())throw Error('Invalid MaterialX document');
    const result=await s.owner.action('materialxSave',{id:s.asset.id,xml:args.xml,expectedXml:s.document.originalXml});
    if(!trusted()||result?.id!==s.asset.id||typeof result.xml!=='string'||!Array.isArray(result.items))throw Error('Material save result invalid or project changed');
    s.document={...s.document,xml:result.xml,originalXml:result.xml};s.listing=result.items;s.dirty=false;return s.document;
   }
   if(action==='preview'){
    if(!args||Object.keys(args).some(key=>!['primitive','camera','xml','stage'].includes(key))||
       !['sphere','cube','plane'].includes(args.primitive)||
       (args.stage!==undefined&&typeof args.stage!=='boolean')||
       (args.xml!==undefined&&(typeof args.xml!=='string'||Buffer.byteLength(args.xml)>12000||!args.xml.trim())))
        throw Error('Invalid MaterialX preview request');
    const camera=args.camera;
    if(!camera||Object.keys(camera).length!==7||!['yaw','pitch','distance','panX','panY','lightYaw','background'].every(k=>Number.isFinite(camera[k])))throw Error('Invalid MaterialX camera');
    const frame=validateMaterialPreview(await s.owner.bridge.request('materialThumbnail',{
      materialx:s.asset.id,primitive:args.primitive,camera,...(args.xml!==undefined?{xml:args.xml}:{}),
      ...(args.stage?{stage:true}:{})}));
    if(!trusted()||frame.execution!=='materialx')throw Error('Expected native MaterialX preview');return frame;
   }
   throw Error('Unknown MaterialX editor command');
  }finally{s.busy=false;}
 }
}
module.exports={MxEditorWindow};
