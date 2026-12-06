// This is a UI-level document editor. Validation, graph evaluation and ShaderGen
// remain in MaterialXCore/MaterialXGenGlsl in the native asset service.
export const fields=[
 {name:'base_color',label:'Base Color',type:'color3',value:'0.8, 0.8, 0.8',map:true},
 {name:'base',label:'Base Weight',type:'float',value:'1',map:false},
 {name:'metalness',label:'Metallic',type:'float',value:'0',map:true},
 {name:'specular_roughness',label:'Roughness',type:'float',value:'0.2',map:true},
 {name:'specular',label:'Specular',type:'float',value:'1',map:true},
 {name:'normal',label:'Normal Map',type:'vector3',value:'',map:true},
 {name:'emission',label:'Emission Weight',type:'float',value:'0',map:false},
 {name:'emission_color',label:'Emission Color',type:'color3',value:'1, 1, 1',map:true},
 {name:'opacity',label:'Opacity',type:'color3',value:'1, 1, 1',map:true},
 {name:'coat',label:'Clear Coat Weight',type:'float',value:'0',map:false},
 {name:'coat_roughness',label:'Clear Coat Roughness',type:'float',value:'0.1',map:false}
];
const children=n=>Array.from(n.children);
const input=(node,name)=>children(node).find(n=>n.localName==='input'&&n.getAttribute('name')===name);
function parse(xml){
 const doc=new DOMParser().parseFromString(xml,'application/xml');
 if(doc.querySelector('parsererror')||doc.documentElement.localName!=='materialx'||doc.documentElement.getAttribute('version')!=='1.39')throw Error('Expected a MaterialX 1.39 XML document');
 const root=doc.documentElement,find=name=>children(root).find(n=>n.getAttribute('name')===name);
 const mats=children(root).filter(n=>n.localName==='surfacematerial');
 const surface=mats.length===1?find(input(mats[0],'surfaceshader')?.getAttribute('nodename')):undefined;
 if(!surface||surface.localName!=='standard_surface')throw Error('Surface controls require a Standard Surface material. Use the XML tab to inspect this document.');
 return {doc,root,find,surface};
}
function info(ctx,field){
 const p=input(ctx.surface,field.name),nodeName=p?.getAttribute('nodename')||'',n=ctx.find(nodeName);
 const normal=field.name==='normal'&&n?.localName==='normalmap'?n:null;
 const opacity=field.name==='opacity'&&n?.localName==='convert'&&n.getAttribute('doc')==='Stratum surface editor'?n:null;
 const source=(normal||opacity)?ctx.find(input(normal||opacity,'in')?.getAttribute('nodename')):n;
 const image=source?.localName==='image'&&source.getAttribute('type')===(opacity?'vector3':field.type)?source:null;
 const id=input(image||ctx.root,'file')?.getAttribute('value')||'';
 const mapped=!!(nodeName&&image&&id&&(field.name!=='normal'||normal));
 const scale=normal?input(normal,'scale'):undefined;
 return {value:p?.getAttribute('value')??field.value,connected:nodeName,texture:mapped?id:'',strength:scale?.getAttribute('value')??'1',strengthConnected:!!scale?.getAttribute('nodename'),custom:!!nodeName&&!mapped};
}
export function readSurface(xml){const ctx=parse(xml);return Object.fromEntries(fields.map(f=>[f.name,info(ctx,f)]));}
export function readRendering(xml){
 const ctx=parse(xml),opacity=info(ctx,fields.find(field=>field.name==='opacity'));
 const mode=ctx.root.getAttribute('stratumBlend')??'auto';
 return {mode,automatic:opacity.connected||opacity.value.split(',').some(value=>Number(value)!==1)?'Translucent':'Opaque',
  cutoff:ctx.root.getAttribute('stratumOpacityCutoff')??'0.5',twoSided:ctx.root.getAttribute('stratumTwoSided')==='true'};
}
export function editRendering(xml,key,value){
 const {doc,root}=parse(xml);
 if(key==='mode'&&['auto','opaque','masked','translucent','additive'].includes(value)){
  if(value==='auto')root.removeAttribute('stratumBlend');else root.setAttribute('stratumBlend',value);
 }else if(key==='cutoff'&&typeof value==='string'&&value.trim()&&Number.isFinite(Number(value))&&Number(value)>=0&&Number(value)<=1){
  root.setAttribute('stratumOpacityCutoff',String(Number(value)));
 }else if(key==='twoSided'&&typeof value==='boolean'){
  if(value)root.setAttribute('stratumTwoSided','true');else root.removeAttribute('stratumTwoSided');
 }else throw Error('Invalid material rendering setting');
 return new XMLSerializer().serializeToString(doc);
}
function port(ctx,node,name,type,attrs){
 let p=input(node,name);if(!p){p=ctx.doc.createElement('input');p.setAttribute('name',name);node.append(p);}
 p.setAttribute('type',type);for(const k of ['value','nodename','output'])p.removeAttribute(k);
 for(const [k,v] of Object.entries(attrs))p.setAttribute(k,v);return p;
}
function add(ctx,tag,stem,type){let name=stem,i=1;while(ctx.find(name))name=stem+'_'+i++;const n=ctx.doc.createElement(tag);n.setAttribute('name',name);n.setAttribute('type',type);n.setAttribute('doc','Stratum surface editor');ctx.root.insertBefore(n,ctx.surface);return n;}
function prune(ctx,name){const n=ctx.find(name);if(!n||n.getAttribute('doc')!=='Stratum surface editor')return;if(children(ctx.root).some(node=>children(node).some(p=>p.getAttribute('nodename')===name)))return;const upstream=children(n).map(p=>p.getAttribute('nodename')).filter(Boolean);n.remove();for(const id of upstream)prune(ctx,id);}
export function editSurface(xml,key,op,value){
 const ctx=parse(xml),f=fields.find(x=>x.name===key);if(!f)throw Error('Unknown surface input');const current=info(ctx,f);
 if(op==='value'){
  if(current.connected||f.type==='vector3')throw Error('Disconnect the map before editing a constant');
  const a=String(value).split(',').map(s=>s.trim());if(a.length!==(f.type==='color3'?3:1)||a.some(s=>!s||!Number.isFinite(Number(s))||Number(s)<0||Number(s)>1))throw Error('Expected values between 0 and 1');
  port(ctx,ctx.surface,key,f.type,{value:a.map(Number).join(', ')});
 }else if(op==='map'){
  if(!f.map||typeof value!=='string')throw Error('Unknown texture input');
  if(value){
   // A fresh image per input prevents changes from affecting shared nodes.
   const image=add(ctx,'image','stratum_'+key+'_image',key==='opacity'?'vector3':f.type);port(ctx,image,'file','filename',{value});let source=image;
   if(key==='normal'){source=add(ctx,'normalmap','stratum_normal_map','vector3');port(ctx,source,'in','vector3',{nodename:image.getAttribute('name')});port(ctx,source,'scale','float',{value:current.strengthConnected?'1':current.strength});}
   if(key==='opacity'){source=add(ctx,'convert','stratum_opacity_data','color3');source.setAttribute('nodedef','ND_convert_vector3_color3');port(ctx,source,'in','vector3',{nodename:image.getAttribute('name')});}
   port(ctx,ctx.surface,key,f.type,{nodename:source.getAttribute('name')});
  }else{input(ctx.surface,key)?.remove();}
  if(current.connected)prune(ctx,current.connected);
 }else if(op==='strength'){
  if(key!=='normal'||!current.texture||current.strengthConnected||String(value).trim()===''||!Number.isFinite(Number(value))||Number(value)<0||Number(value)>4)throw Error('Expected a normal map strength from 0 to 4');
  // Clone the normal-map node if shared, keeping its source connection intact.
  let node=ctx.find(current.connected);
  const refs=children(ctx.root).flatMap(n=>children(n)).filter(p=>p.getAttribute('nodename')===current.connected);
  if(refs.length>1){const copy=add(ctx,'normalmap','stratum_normal_map','vector3');for(const a of Array.from(node.attributes))if(!['name','doc'].includes(a.name))copy.setAttribute(a.name,a.value);for(const p of children(node))copy.append(p.cloneNode(true));port(ctx,ctx.surface,key,f.type,{nodename:copy.getAttribute('name')});node=copy;}
  port(ctx,node,'scale','float',{value:String(Number(value))});
 }else throw Error('Unknown surface operation');
 return new XMLSerializer().serializeToString(ctx.doc);
}
