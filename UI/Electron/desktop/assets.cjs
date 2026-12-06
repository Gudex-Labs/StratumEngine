'use strict';
const path = require('node:path');
// Native thumbnail is a bounded, bottom-up RGB sample. Construct an actual BMP.
function textureBmp(rgb){
  if(typeof rgb!=='string'||rgb.length!==64*64*6||!/^[0-9a-f]+$/.test(rgb))throw new Error('Invalid native texture thumbnail');
  const pixels=Buffer.from(rgb,'hex'),bmp=Buffer.alloc(54+pixels.length);
  bmp.write('BM');bmp.writeUInt32LE(bmp.length,2);bmp.writeUInt32LE(54,10);bmp.writeUInt32LE(40,14);
  bmp.writeInt32LE(64,18);bmp.writeInt32LE(64,22);bmp.writeUInt16LE(1,26);bmp.writeUInt16LE(24,28);bmp.writeUInt32LE(pixels.length,34);
  for(let i=0;i<pixels.length;i+=3){bmp[54+i]=pixels[i+2];bmp[55+i]=pixels[i+1];bmp[56+i]=pixels[i];}
  return 'data:image/bmp;base64,'+bmp.toString('base64');
}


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
      let image;
      if(asset.kind==='texture')image={url:textureBmp(await this.native('textureThumbnail',{id}))};
      else if(asset.kind==='primitive'&&asset.primitive)image=await this.bridge.request('thumbnail',{primitive:asset.primitive});
      else return null;
      if(typeof image?.url!=='string'||!image.url.startsWith('data:image/bmp;base64,')||image.url.length>40000)
        throw new Error('Invalid native thumbnail');
      if(this.cache.size>=64)this.cache.delete(this.cache.keys().next().value);
      this.cache.set(key,image.url);
      return image.url;
    }finally{this.previewBusy=false;}
  }
  async action(command,options){
    const args=options??{};
    if(typeof args!=='object'||Array.isArray(args)||Buffer.byteLength(JSON.stringify(args))>(command==='materialxSave'?30000:16384))
      throw new Error('Invalid asset action');
    if(['material','updateMaterial','importMaterialX','exportMaterialX','compileMaterialGraph','compileShaderGraph'].includes(command))throw Error('Legacy material authoring retired; MaterialX migration pending');
    if(command==='preview')return this.preview(args.id,args.stamp);
    if(command==='list')return this.native('list');
    if(this.operationBusy)throw new Error('Asset operation in progress');
    this.operationBusy=true;
    try{
      if(command==='createMaterialX'){
        if(Object.keys(args).some(key=>!['folder','baseColorTexture'].includes(key))||typeof args.folder!=='string'||
           (args.baseColorTexture!==undefined&&(typeof args.baseColorTexture!=='string'||!args.baseColorTexture)))
          throw new Error('Invalid MaterialX destination or base color texture');
        const result=await this.native(command,args);
        if(typeof result?.id!=='string'||!Array.isArray(result.items)||!result.items.some(item=>item.id===result.id&&item.kind==='materialx'&&!item.missing))throw new Error('Invalid MaterialX creation result');
        return result;
      }
      if(['materialxCatalog','materialxRead','materialxGenerate','materialxSave'].includes(command)){
        // The registry accepts project-local IDs and native documents, not resource paths or shader source.
        const allowed={materialxCatalog:['offset','count'],materialxRead:['id'],materialxGenerate:['id','xml'],materialxSave:['id','xml','expectedXml']}[command];
        if(Object.keys(args).some(key=>!allowed.includes(key))||(command!=='materialxCatalog'&&typeof args.id!=='string'))throw new Error('Invalid MaterialX request');
        if(command==='materialxSave'&&(typeof args.xml!=='string'||typeof args.expectedXml!=='string'))throw new Error('Invalid MaterialX save');
        if(command==='materialxGenerate'&&args.xml!==undefined&&typeof args.xml!=='string')throw new Error('Invalid MaterialX draft');
        return this.native(command,args);
      }
      if(command==='importTexture'||command==='reimportTexture'){
        // The renderer cannot supply a source path; only a trusted file picker can.
        const reimport=command==='reimportTexture';
        const hdri=args.hdri===true;
        if(args.source!==undefined||typeof (reimport?args.id:args.folder)!=='string'||
           (args.hdri!==undefined&&(reimport||!hdri))||
           (args.linear!==undefined&&typeof args.linear!=='boolean'))throw new Error('Invalid texture import');
        const picked=await this.dialog.showOpenDialog(this.win,{
          title:hdri?'Import HDRI':reimport?'Reimport Texture':'Import Textures',
          properties:reimport||hdri?['openFile']:['openFile','multiSelections'],
          filters:hdri?[{name:'Radiance HDR',extensions:['hdr']}]:[{name:'Images',extensions:['png','jpg','jpeg','bmp','tga','dds','hdr']}],
        });
        if(picked.canceled||picked.filePaths.length===0)return null;
        if(picked.filePaths.length>(reimport||hdri?1:32))throw new Error('Too many textures selected');
        const options=reimport?{id:args.id}:{folder:args.folder};
        if(args.linear!==undefined)options.linear=args.linear;
        if(hdri)options.hdri=true;
        if(picked.filePaths.length===1){
          const listing=await this.native(command,{...options,source:path.resolve(picked.filePaths[0])});
          this.cache.clear();return listing;
        }
        const failures=[];
        let items;
        for(const file of picked.filePaths){
          try{items=await this.native(command,{...options,source:path.resolve(file)});}
          catch(error){failures.push(path.basename(file)+' — '+error.message);}
        }
        this.cache.clear();
        return {items,failures};
      }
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
        if(asset.kind==='materialx'){
          if(command!=='assign')throw new Error('Materials cannot be instantiated as geometry');
          const entities=args.entities===undefined?[args.entity]:args.entities;
          if(!Array.isArray(entities)||entities.length<1||entities.length>64||
             entities.some(id=>!Number.isSafeInteger(id)||id<=0)||new Set(entities).size!==entities.length)
            throw Error('Select up to 64 distinct mesh entities');
          const report=await this.native('materialxGenerate',{id:asset.id});
          const profile=report?.previewCompatibility;
          if((profile?.standardSurface??profile?.opaqueStandardSurface)!==true)throw new Error(profile?.reason||'Unsupported MaterialX surface');
          // Preserve local descriptor for Detach. Only the registry-resolved ID is stored.
          return this.levels.action('batch',{edits:entities.map(id=>({command:'component',
            args:{id,key:'mesh',action:'update',values:{materialAsset:asset.id}}}))});
        }
        if(asset.kind==='material'){
          if(command!=='assign')throw new Error('Materials cannot be instantiated as geometry');
          // Only native validated descriptor values, not caller-provided fields, reach World.
          const {preset,tint,texture}=asset.material;
          return this.levels.action('batch',{edits:[{command:'component',args:{id:args.entity,key:'mesh',action:'update',values:{previewMaterial:preset,tint:[...tint,1],texture:texture??"",materialAsset:asset.id}}}]});
        }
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
      if(command==='updateTextureSettings'){
        const listing=await this.native(command,args);
        this.cache.clear();
        return listing;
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
module.exports={Assets,textureBmp};
