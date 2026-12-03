'use strict';
const path = require('node:path');

class Assets {
  constructor(project,bridge,levels,dialog,win,shell){
    Object.assign(this,{project,bridge,levels,dialog,win,shell});
    this.cache=new Map();
    this.previewBusy=false;
    this.operationBusy=false;
  }
  native(command,args={}){
    return this.bridge.request('assets',{command,args});
  }
  async initialize(){
    await this.native('bind',{root:this.project.root,project:this.project.id});
  }
  async preview(id,stamp){
    const key=JSON.stringify([id,stamp]);
    if(this.cache.has(key))return this.cache.get(key);
    if(this.previewBusy)return null;
    this.previewBusy=true;
    try{
      const asset=await this.native('resolve',{id});
      if(asset.kind!=='primitive'||!asset.primitive)return null;
      const image=await this.bridge.request('thumbnail',{primitive:asset.primitive});
      if(typeof image?.url!=='string'||!image.url.startsWith('data:image/bmp;base64,')||image.url.length>40000)
        throw new Error('Invalid native thumbnail');
      if(this.cache.size>=64)this.cache.delete(this.cache.keys().next().value);
      this.cache.set(key,image.url);
      return image.url;
    }finally{this.previewBusy=false;}
  }
  async action(command,options){
    const args=options??{};
    if(typeof args!=='object'||Array.isArray(args)||Buffer.byteLength(JSON.stringify(args))>16384)
      throw new Error('Invalid asset action');
    if(command==='preview')return this.preview(args.id,args.stamp);
    if(command==='list')return this.native('list');
    if(this.operationBusy)throw new Error('Asset operation in progress');
    this.operationBusy=true;
    try{
      if(command==='reveal'){
        const {absolute}=await this.native('resolve',{id:args.id});
        if(!absolute||!path.isAbsolute(absolute))throw new Error('Built-in asset has no editable file');
        this.shell.showItemInFolder(absolute);
        return null;
      }
      if(command==='openLevel'){
        const asset=await this.native('resolve',{id:args.id});
        if(asset.kind!=='level'||!asset.absolute)throw new Error('Expected an existing level resource');
        return this.levels.run(async()=>await this.levels.canReplace()?this.levels.openFile(asset.absolute):null);
      }
      if(command==='instantiate'||command==='assign'){
        const asset=await this.native('resolve',{id:args.id});
        if(asset.kind==='brush'&&asset.brush){
          const brush={...asset.brush,asset:asset.id};
          if(command==='assign')return this.levels.action('component',{id:args.entity,key:'brush',action:'update',values:brush});
          const position=args.drop?await this.levels.native('place',args.drop):[0,0,0];
          return this.levels.action('create',{name:path.basename(asset.absolute,path.extname(asset.absolute)),components:{brush},
            transform:{position,rotation:[0,0,0,1],scale:[1,1,1]}});
        }
        if(asset.kind!=='primitive'||!asset.primitive)throw new Error('Only usable native geometry can be assigned');
        const values={primitive:asset.primitive,asset:asset.id};
        if(command==='instantiate'){
          const position=args.drop?await this.levels.native('place',args.drop):[0,0,0];
          return this.levels.action('create',{name:asset.name||path.basename(asset.absolute,path.extname(asset.absolute)),
            components:{mesh:{...values,tint:[.75,.78,.82,1]}},transform:{position,rotation:[0,0,0,1],scale:[1,1,1]}});
        }
        return this.levels.action('batch',{edits:[{command:'component',args:{id:args.entity,key:'mesh',action:'update',values}}]});
      }
      if(!['mkdir','rename','move','copy','trash','primitive','brush'].includes(command))throw new Error('Unknown asset operation');
      const names=args.paths??[args.path];
      if(!Array.isArray(names)||names.length<1||names.length>64)throw new Error('Invalid asset selection');
      if(command==='trash'){
        const {response}=await this.dialog.showMessageBox(this.win,{type:'warning',title:'Remove project assets',
          message:'Move '+names.length+' selected item(s) to the project asset trash?',buttons:['Move to Trash','Cancel'],defaultId:1,cancelId:1});
        if(response!==0)return null;
      }
      let listing;
      for(const file of names) listing=await this.native(command,{...args,path:file});
      this.cache.clear();
      return listing;
    }finally{this.operationBusy=false;}
  }
}
module.exports={Assets};
