import React,{useEffect,useMemo,useRef,useState} from 'react';
import type {Level} from './WorldPanels';
import {materialSwatch,type Material} from './legacy-material';

export type Asset={id:string;root:'project'|'engine'|'maps';path:string;name:string;kind:string;stamp?:string;bytes?:number;primitive?:string;material?:Material;texture?:{width:number;height:number;format:number};missing?:boolean;error?:string;legacyGraphRetired?:boolean};
type Location={root:Asset['root'];folder:string};
type Icon=React.ComponentType<{name:string;size?:number}>;
type Props={items:Asset[];setItems:(items:Asset[])=>void;selected?:number;materialTargets:number[];call:(action:string,args?:unknown)=>Promise<unknown>;
 setLevel:(level:Level,select?:boolean)=>void;inspect:(shader:string)=>void;onError:(error:unknown)=>void;armNativeDrop?:(token:string,id:string)=>void;
 list:boolean;setList:(value:boolean)=>void;size:number;setSize:(value:number)=>void;Icon:Icon};
const labels={project:'Project Content',engine:'Engine Content',maps:'Levels'};
const dir=(name:string)=>name.includes('/')?name.slice(0,name.lastIndexOf('/')):'';
const text=(name:string)=>name.slice(name.lastIndexOf('/')+1);
const glyph=(kind:string)=>kind==='folder'?'folder':['shader','materialx'].includes(kind)?'code':kind==='level'?'world':['primitive','brush'].includes(kind)?'box':'info';

export function ContentBrowser(props:Props){
 const {items,Icon}=props;
 const [location,setLocation]=useState<Location>({root:'project',folder:''}),[back,setBack]=useState<Location[]>([]),[forward,setForward]=useState<Location[]>([]);
 const [query,setQuery]=useState(''),[filter,setFilter]=useState(''),[sort,setSort]=useState('name'),[ids,setIds]=useState<string[]>([]);
 const [menu,setMenu]=useState<{x:number;y:number;id?:string}>();
 const currentLocation=useRef(location);currentLocation.current=location;
 const [renameDraft,setRenameDraft]=useState<{id:string;path:string;name:string}>();
 const renameRef=useRef<typeof renameDraft>(undefined);
 const [focusedMaterial,setFocusedMaterial]=useState<string>();
 const materialCreating=useRef(false);
 function beginMaterialRename(item:Asset){
  const draft={id:item.id,path:item.path,name:item.name.replace(/\.mtlx$/i,'')};
  renameRef.current=draft;setRenameDraft(draft);setFocusedMaterial(item.id);setIds([item.id]);anchor.current=item.id;
 }
 function finishMaterialRename(commit:boolean,name:string){
  const draft=renameRef.current;if(!draft)return;
  renameRef.current=undefined;setRenameDraft(undefined);
  if(!commit)return;
  const stem=name.trim().replace(/\.mtlx$/i,'');
  if(stem&&stem!==draft.name)void action('rename',{path:draft.path,name:stem+'.mtlx'});
 }
 async function createMaterial(baseColorTexture?:string){
  setMenu(undefined);
  if(materialCreating.current||location.root!=='project')return;
  materialCreating.current=true;
  const folder=location.folder;
  try{
   const result=await props.call('createMaterialX',{folder,...(baseColorTexture?{baseColorTexture}:{})}) as {id:string;items:Asset[]};
   if(!result||!Array.isArray(result.items))throw new Error('Material creation did not return an asset listing');
   const created=result.items.find(item=>item.id===result.id&&item.kind==='materialx'&&!item.missing);
   if(!created)throw new Error('Created MaterialX asset was not registered');
   props.setItems(result.items);
   if(currentLocation.current.root==='project'&&currentLocation.current.folder===folder){
    setQuery('');setFilter('');beginMaterialRename(created);
   }
  }catch(error){props.onError(error)}finally{materialCreating.current=false;}
 }

 useEffect(()=>{const close=()=>setMenu(undefined);window.addEventListener('stratum:dismiss-popup',close);return()=>window.removeEventListener('stratum:dismiss-popup',close)},[]);
 const [entry,setEntry]=useState<{title:string;value:string;submit:(value:string)=>void}>();
 const [clipboard,setClipboard]=useState<{paths:string[];action:'move'|'copy'}>();
 const [thumbs,setThumbs]=useState<Record<string,string>>({});
 const dragToken=useRef<{id:string;token:string}|undefined>(undefined);
 const [limit,setLimit]=useState(80),anchor=useRef<string|undefined>(undefined);
 const all=useMemo(()=>{
  const next=items.slice(), engine=items.filter(i=>i.root==='engine');
  for(const folder of new Set(engine.map(i=>dir(i.path))))if(folder)next.push({root:'engine',path:folder,id:'root:'+folder,kind:'folder',name:text(folder)});
  return next;
 },[items]);
 const visible=useMemo(()=>all.filter(item=>item.root===location.root&&
  (query.trim()?item.path.startsWith(location.folder+(location.folder?'/':''))&&item.path.toLocaleLowerCase().includes(query.toLocaleLowerCase()):
   dir(item.path)===location.folder)&&(!filter||item.kind===filter))
 .sort((a,b)=>(Number(b.id===focusedMaterial)-Number(a.id===focusedMaterial))||(Number(b.kind==='folder')-Number(a.kind==='folder'))||(sort==='type'?a.kind.localeCompare(b.kind):sort==='size'?(b.bytes??0)-(a.bytes??0):0)||a.name.localeCompare(b.name)),[all,location,query,filter,sort,focusedMaterial]);
 const active=all.filter(item=>ids.includes(item.id));
 const thumbnailKey=(item:Asset)=>item.id+':'+(item.stamp||'');
 const preview=visible.slice(0,Math.min(limit,48)).filter(item=>['primitive','texture'].includes(item.kind)&&!item.missing&&!item.error);
 const previewKey=preview.map(thumbnailKey).join('|');
 useEffect(()=>{
  if(props.list)return;
  let live=true;
  void (async()=>{
   for(const item of preview){
    if(!live)return;
    const key=thumbnailKey(item);
    if(thumbs[key])continue;
    try{
     const value=await props.call('preview',{id:item.id,stamp:item.stamp});
     if(live&&typeof value==='string')setThumbs(old=>{
      const trimmed=Object.entries(old).slice(-63);
      return {...Object.fromEntries(trimmed),[key]:value};
     });
    }catch(error){if(live)props.onError(error);}
   }
  })();
  return()=>{live=false};
 },[previewKey,props.list]);
 function navigate(next:Location,record=true){
  if(next.root===location.root&&next.folder===location.folder)return;
  if(record){setBack(old=>[...old.slice(-31),location]);setForward([]);}
  renameRef.current=undefined;setRenameDraft(undefined);setFocusedMaterial(undefined);setLocation(next);setIds([]);anchor.current=undefined;setLimit(80);setMenu(undefined);
 }
 function selectAsset(item:Asset,e:React.MouseEvent){
  if(item.id!==focusedMaterial)setFocusedMaterial(undefined);
  if(e.shiftKey&&anchor.current){
   const a=visible.findIndex(row=>row.id===anchor.current),b=visible.findIndex(row=>row.id===item.id);
   if(a>=0&&b>=0){setIds(visible.slice(Math.min(a,b),Math.max(a,b)+1).map(row=>row.id));return;}
  }
  anchor.current=item.id;
  setIds(old=>e.ctrlKey||e.metaKey?(old.includes(item.id)?old.filter(id=>id!==item.id):[...old,item.id]):[item.id]);
 }
 async function action(command:string,args?:unknown){
  setMenu(undefined);
  try{
   const result=await props.call(command,args);
   if(Array.isArray(result)){props.setItems(result as Asset[]);setThumbs({});}
   else if(command==='importTexture'&&result&&typeof result==='object'&&'failures' in result){
    if('items' in result&&Array.isArray(result.items)){props.setItems(result.items as Asset[]);setThumbs({});}
    if(Array.isArray(result.failures)&&result.failures.length)props.onError(new Error(result.failures.join('\n')));
   }
   else if(result&&['openLevel','instantiate','assign'].includes(command))props.setLevel(result as Level,command==='instantiate');
  }catch(error){props.onError(error);}
 }
 function open(item:Asset){
  if(item.missing||item.error)return;
  if(item.kind==='folder')navigate({root:item.root,folder:item.path});
  else if(item.kind==='level'&&item.root==='maps')void action('openLevel',{id:item.id});
  else if(item.kind==='shader'&&item.root==='engine')props.inspect(item.name);
  else if(item.kind==='texture')void action('openTextureEditor',{id:item.id});
  else if(item.kind==='materialx')void action('openMaterialXEditor',{id:item.id});
  else if(item.kind==='material')props.onError(new Error('Legacy material: graph authoring retired. Existing assets are preserved.'));
  else if(['primitive','brush'].includes(item.kind))void action('instantiate',{id:item.id});
 }
 function drop(e:React.DragEvent,folder:string){
  if(location.root!=='project')return;
  const data=e.dataTransfer.getData('application/x-stratum-asset-paths');
  if(!data)return;
  e.preventDefault();e.stopPropagation();
  try{
   const paths:unknown=JSON.parse(data);
   if(Array.isArray(paths)&&paths.every(p=>typeof p==='string'))void action('move',{paths,folder});
  }catch(error){props.onError(error);}
 }
 function dialog(title:string,value:string,submit:(value:string)=>void){setMenu(undefined);setEntry({title,value,submit});}
 function createFolder(){dialog('New Folder','',name=>void action('mkdir',{name,folder:location.folder}));}
 const shownMenu=active.find(item=>item.id===menu?.id);
 const writable=active.length>0&&active.every(item=>item.root==='project'&&!item.missing);
 const button=(label:string,icon:string,run:()=>void,disabled=false)=><button type="button" className="tool" title={label} aria-label={label} onClick={run} disabled={disabled}><Icon name={icon} size={14}/></button>;
 const segments=location.folder.split('/').filter(Boolean);
 return <>
  <div className="content project-content" onClick={()=>setMenu(undefined)}>
   <aside>
    <div className="source-heading"><span>Sources</span><Icon name="folder" size={14}/></div>
    {(['project','engine','maps'] as const).map(root=><React.Fragment key={root}>
     <button className={'folder-row '+(location.root===root&&!location.folder?'selected':'')} onClick={()=>navigate({root,folder:''})}
      onDragOver={e=>{if(root==='project'&&e.dataTransfer.types.includes('application/x-stratum-asset-paths'))e.preventDefault()}}
      onDrop={e=>{if(root==='project')drop(e,'')}}><Icon name={root==='maps'?'world':'folder'} size={14}/>{labels[root]}</button>
     {location.root===root&&all.filter(i=>i.root===root&&i.kind==='folder'&&!i.missing).sort((a,b)=>a.path.localeCompare(b.path)).map(item=>
      <button key={item.id} className={'folder-row '+(location.folder===item.path?'selected':'')} title={item.path}
       style={{paddingLeft:Math.min(58,12+item.path.split('/').length*10)}} onClick={()=>navigate({root,folder:item.path})}
       onDragOver={e=>{if(root==='project'&&e.dataTransfer.types.includes('application/x-stratum-asset-paths'))e.preventDefault()}}
       onDrop={e=>drop(e,item.path)}><Icon name="folder" size={13}/>{item.name}</button>)}
    </React.Fragment>)}
   </aside>
   <div className="assets" onDragOver={e=>{if(location.root==='project'&&e.dataTransfer.types.includes('application/x-stratum-asset-paths'))e.preventDefault()}}
    onDrop={e=>drop(e,location.folder)}>
    <div className="asset-toolbar">
     {button('Back','back',()=>{const prev=back.at(-1);if(prev){setBack(back.slice(0,-1));setForward(old=>[...old,location]);navigate(prev,false)}},!back.length)}
     {button('Forward','arrow',()=>{const next=forward.at(-1);if(next){setForward(forward.slice(0,-1));setBack(old=>[...old,location]);navigate(next,false)}},!forward.length)}
     {button('Refresh','refresh',()=>void action('list'))}
     {button('New Folder','folder',createFolder,location.root!=='project')}
     <button className="tool" disabled={location.root!=='project'} title="Import PNG, JPEG, BMP, TGA, DDS or HDR" onClick={()=>void action('importTexture',{folder:location.folder})}>Import Textures</button>
     <div className="crumb"><button onClick={()=>navigate({root:location.root,folder:''})}>{labels[location.root]}</button>
      {segments.map((part,index)=><React.Fragment key={index}><Icon name="arrow" size={11}/><button onClick={()=>navigate({root:location.root,folder:segments.slice(0,index+1).join('/')})}>{part}</button></React.Fragment>)}</div>
     {button('List View','list',()=>props.setList(true))}
     {button('Grid View','grid',()=>props.setList(false))}
    </div>
    <div className="asset-search">
     {!props.list&&<input aria-label="Thumbnail size" className="tile-size" type="range" min="75" max="140" step="5" value={props.size} onChange={e=>props.setSize(Number(e.target.value))}/>}
     <input className="asset-query inline-edit" aria-label="Search assets" placeholder="Search assets" value={query} onChange={e=>{setQuery(e.target.value);setLimit(80)}}/>
     <select aria-label="Asset type" value={filter} onChange={e=>setFilter(e.target.value)}><option value="">All types</option>{['folder','level','primitive','brush','material','materialx','texture','shader','file'].map(type=><option key={type} value={type}>{type}</option>)}</select>
     <select aria-label="Sort assets" value={sort} onChange={e=>setSort(e.target.value)}><option value="name">Name</option><option value="type">Type</option><option value="size">Size</option></select>
    </div>
    <div className={props.list?'assetlist':'assetgrid'} style={{'--asset-size':props.size/100} as React.CSSProperties}
     onContextMenu={e=>{e.preventDefault();setMenu({x:Math.min(e.clientX,innerWidth-220),y:Math.min(e.clientY,innerHeight-225)})}}>
     {visible.slice(0,limit).map(item=>renameDraft?.id===item.id?<div key={item.id} className="asset selected materialx-renaming" onClick={e=>e.stopPropagation()}>
      <div className="thumb"><Icon name="code" size={32}/></div>
      <input className="inline-edit materialx-name" aria-label="Material name" autoFocus defaultValue={renameDraft.name}
       onFocus={e=>e.currentTarget.select()} onBlur={e=>finishMaterialRename(true,e.currentTarget.value)}
       onKeyDown={e=>{if(e.key==='Enter'||e.key==='Escape'){e.preventDefault();e.stopPropagation();finishMaterialRename(e.key==='Enter',e.currentTarget.value)}}}/>
      <small>MaterialX</small>
     </div>:<button key={item.id} className={'asset '+(ids.includes(item.id)?'selected ':'')+(item.missing?'asset-missing':'')}
      onClick={e=>selectAsset(item,e)} onDoubleClick={()=>open(item)} title={item.error||item.path} draggable={!item.missing&&(item.root==='project'||['primitive','brush'].includes(item.kind))}
      onPointerDown={e=>{
       if(e.button!==0||!props.armNativeDrop||item.missing||item.error||!['primitive','brush','material','materialx'].includes(item.kind))return;
       const token=crypto.randomUUID();dragToken.current={id:item.id,token};props.armNativeDrop(token,item.id);
      }}
      onDragStart={e=>{
       if(['primitive','brush','material','materialx'].includes(item.kind)&&!item.error&&!item.missing){
        e.dataTransfer.setData(['material','materialx'].includes(item.kind)?'application/x-stratum-material':'application/x-stratum-primitive',item.id);
        if(props.armNativeDrop){
         const prepared=dragToken.current?.id===item.id?dragToken.current.token:undefined;
         const token=prepared??crypto.randomUUID();
         e.dataTransfer.setData('text/plain','stratum-viewport:'+token);
         e.dataTransfer.effectAllowed='copyMove';
         if(!prepared)props.armNativeDrop(token,item.id);
        }
       }
       if(item.root==='project'){
        const paths=(ids.includes(item.id)?active:[item]).filter(i=>i.root==='project'&&!i.missing).map(i=>i.path);
        e.dataTransfer.setData('application/x-stratum-asset-paths',JSON.stringify(paths));
       }
      }}
      onDragEnd={()=>{dragToken.current=undefined;}}
      onContextMenu={e=>{e.preventDefault();e.stopPropagation();if(!ids.includes(item.id))setIds([item.id]);setMenu({id:item.id,x:Math.min(e.clientX,innerWidth-220),y:Math.min(e.clientY,innerHeight-265)})}}>
      <div className="thumb">{thumbs[thumbnailKey(item)]?<img src={thumbs[thumbnailKey(item)]} alt="" draggable={false}/>:item.material&&!item.error?<div className="material-swatch" style={{background:materialSwatch(item.material)}} title={item.legacyGraphRetired?"Legacy material: stored descriptor only; migration pending":"Tint swatch"}/>:<Icon name={glyph(item.kind)} size={32}/>}</div>
      <span>{item.name}</span><small>{item.missing?'Missing':item.error?'Invalid metadata':item.texture?`${item.texture.width} × ${item.texture.height}`:item.kind==='materialx'?'MaterialX':item.kind}</small>
     </button>)}
     {!visible.length&&<div className="no-results">No assets in this view</div>}
     {visible.length>limit&&<button className="tool" onClick={()=>setLimit(n=>n+80)}>Show more</button>}
    </div>
   </div>
  </div>
  <div className="panelstatus">{visible.length} assets{ids.length>0?' · '+ids.length+' selected':''}</div>
  {menu&&<div className="context-menu" style={{left:menu.x,top:menu.y,maxHeight:Math.max(80,innerHeight-menu.y-8),overflowY:"auto"}} onClick={e=>e.stopPropagation()}>
   {shownMenu&&!shownMenu.missing&&<>{shownMenu.kind!=='material'&&<button onClick={()=>{open(shownMenu);setMenu(undefined)}}>Open</button>}
    {shownMenu.root!=='engine'&&<button onClick={()=>void action('reveal',{id:shownMenu.id})}>Show in Explorer</button>}
    {['primitive','brush','material'].includes(shownMenu.kind)&&!shownMenu.error&&props.selected&&<button onClick={()=>void action('assign',{id:shownMenu.id,entity:props.selected})}>Assign to Selected Entity</button>}
    {shownMenu.kind==='materialx'&&!shownMenu.error&&props.materialTargets.length>0&&<button onClick={()=>void action('assign',{id:shownMenu.id,entities:props.materialTargets})}>
      {props.materialTargets.length===1?'Assign to Selected Mesh':`Assign to ${props.materialTargets.length} Selected Meshes`}</button>}</>}
   {writable&&shownMenu&&<>{ids.length===1&&<button onClick={()=>{if(shownMenu.kind==='materialx'){setMenu(undefined);beginMaterialRename(shownMenu)}else dialog('Rename Asset',shownMenu.name,name=>void action('rename',{name,path:shownMenu.path}))}}>Rename</button>}
    {ids.length===1&&shownMenu.kind==='texture'&&!shownMenu.error&&<button onClick={()=>void action('reimportTexture',{id:shownMenu.id})}>Reimport Texture</button>}
    {ids.length===1&&shownMenu.kind==='texture'&&!shownMenu.error&&<button onClick={()=>void createMaterial(shownMenu.id)}>Create Material from Base Color</button>}
    {(['copy','move'] as const).map(op=><button key={op} onClick={()=>{setClipboard({paths:active.map(a=>a.path),action:op});setMenu(undefined)}}>{op==='copy'?'Copy':'Cut'}</button>)}
    <button onClick={()=>void action('trash',{paths:active.map(a=>a.path)})}>Move to Trash</button></>}
   {location.root==='project'&&<><button onClick={()=>void createMaterial()}>Material</button><button onClick={createFolder}>New Folder</button>
    <button onClick={()=>void action('importTexture',{folder:location.folder})}>Import Textures</button>
    <button onClick={()=>void action('importTexture',{folder:location.folder,linear:true})}>Import Linear Textures</button>
        <button onClick={()=>dialog('New Brush Asset','Box',name=>void action('brush',{name,primitive:'box',folder:location.folder}))}>Create Brush asset</button>
    {clipboard&&<button onClick={()=>void action(clipboard.action,{paths:clipboard.paths,folder:location.folder})}>Paste</button>}
    {['cube','sphere','plane'].map(primitive=><button key={primitive}
      onClick={()=>dialog('New Primitive',primitive,name=>void action('primitive',{name,primitive,folder:location.folder}))}>Create {primitive} asset</button>)}</>}
  </div>}
  {entry&&<div className="overlay" onMouseDown={()=>setEntry(undefined)}><form className="dialog" aria-label={entry.title} onMouseDown={e=>e.stopPropagation()}
   onSubmit={e=>{e.preventDefault();const field=new FormData(e.currentTarget).get('name');if(typeof field==='string'&&field.trim()){entry.submit(field.trim());setEntry(undefined)}}}
   onKeyDown={e=>{if(e.key==='Escape'){e.stopPropagation();setEntry(undefined)}}}>
   <header>{entry.title}</header><input className="inline-edit" name="name" aria-label="Asset name" defaultValue={entry.value} autoFocus/>
   <div className="subbar"><button className="tool" type="submit">Apply</button><button className="tool" type="button" onClick={()=>setEntry(undefined)}>Cancel</button></div>
  </form></div>}
 </>;
}
