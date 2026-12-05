import React,{useEffect,useMemo,useRef,useState} from 'react';
import {parseNumericDraft} from './numeric-edit';

export type Entity={id:number;stableId:number;parent:number;name:string;active:boolean;effectiveActive:boolean;
 model:number[];euler:number[];components:Record<string,Record<string,unknown>>;
 transform:{position:number[];rotation:number[];scale:number[]}};
export type Level={id:string;name:string;dirty:boolean;revision:number;generation?:number;entities:Entity[];affected?:number;undo?:boolean;redo?:boolean};
export type Edit={command:string;args:Record<string,unknown>};
type Icon=React.ComponentType<{name:string;size?:number}>;
export type Field={key:string;label:string;type:'number'|'bool'|'enum'|'color'|'string';options?:string[]};
export type Component={key:string;label:string;default:Record<string,unknown>;fields:Field[]};
type Ops=(command:string,args?:unknown)=>void;

export function selectionEdits(action:'delete'|'duplicate',ids:number[],entities:Entity[]):Edit[]{
 const lookup=new Map(entities.map(e=>[e.id,e]));
 const selected=new Set(ids);
 return ids.flatMap(id=>{
  const entity=lookup.get(id);if(!entity)return [];
  if(action==='duplicate')return [{command:'duplicate',args:{id,name:entity.name.slice(0,28)+' Copy'}}];
  for(let p=entity.parent;p;p=lookup.get(p)?.parent??0)if(selected.has(p))return [];
  return [{command:'destroy',args:{id}}];
 });
}

export function Outliner({level,entities,ids,query,select,edit,Icon}:{level:string;entities:Entity[];ids:number[];query:string;
 select:(ids:number[])=>void;edit:Ops;Icon:Icon}){
 const [closed,setClosed]=useState<Set<number>>(()=>new Set()),[anchor,setAnchor]=useState(0);
 const [renaming,setRenaming]=useState(0),[expanded,setExpanded]=useState(true);
 const [menu,setMenu]=useState<{id:number;x:number;y:number}>();
 useEffect(()=>{const close=()=>setMenu(undefined);window.addEventListener('stratum:dismiss-popup',close);return()=>window.removeEventListener('stratum:dismiss-popup',close)},[]);
 const children=useMemo(()=>{
  const result=new Map<number,Entity[]>();
  for(const item of entities){const group=result.get(item.parent);if(group)group.push(item);else result.set(item.parent,[item]);}
  return result;
 },[entities]);
 const search=query.trim().toLocaleLowerCase();
 const rows:{entity:Entity;depth:number}[]=[];
 function walk(parent:number,depth:number){
  for(const entity of children.get(parent)||[]){
   rows.push({entity,depth});if(!closed.has(entity.id))walk(entity.id,depth+1);
  }
 }
 if(search){for(const entity of entities)if(entity.name.toLocaleLowerCase().includes(search))rows.push({entity,depth:0});}
 else if(expanded)walk(0,0);
 const isOn=(id:number)=>ids.includes(id);
 function click(id:number,e:React.MouseEvent){
  if(e.shiftKey&&anchor){
   const a=rows.findIndex(r=>r.entity.id===anchor),b=rows.findIndex(r=>r.entity.id===id);
   if(a>=0&&b>=0){select(rows.slice(Math.min(a,b),Math.max(a,b)+1).map(r=>r.entity.id));return;}
  }
  setAnchor(id);select(e.ctrlKey||e.metaKey?(isOn(id)?ids.filter(t=>t!==id):[...ids,id]):[id]);
 }
 function move(e:React.DragEvent,parent:number){
  const raw=e.dataTransfer.getData('application/x-stratum-entity');
  const id=Number(raw);
  if(!Number.isSafeInteger(id)||id<=0||!entities.some(ent=>ent.id===id))return;
  e.preventDefault();e.stopPropagation();edit('parent',{id,parent});
 }
 function visibility(entity:Entity){
  const exists=!!entity.components.visibility;
  const values={visible:entity.components.visibility?.visible===false};
  if(exists)edit('component',{id:entity.id,key:'visibility',action:'update',values});
  else edit('batch',{edits:[{command:'component',args:{id:entity.id,key:'visibility',action:'add'}},
    {command:'component',args:{id:entity.id,key:'visibility',action:'update',values}}]});
 }
 function remove(targets:number[]){
  const edits=selectionEdits('delete',targets,entities);
  if(edits.length)edit('batch',{edits});
 }
 function duplicate(targets:number[]){
  const edits=selectionEdits('duplicate',targets,entities);
  if(edits.length)edit('batch',{edits});
 }
 return <>
  <div className="treehead"><span>Item Label</span><span>Type</span></div>
  <div className="tree world-tree" tabIndex={0} aria-label="Entity tree" onBlur={e=>{if(!e.currentTarget.contains(e.relatedTarget))setMenu(undefined)}}
   onKeyDown={e=>{
    if(e.target instanceof HTMLInputElement)return;
    if(e.key==='F2'&&ids.length===1){e.preventDefault();setRenaming(ids[0]);}
    if(e.key==='Delete'&&ids.length){e.preventDefault();remove(ids);}
    if(e.ctrlKey&&e.code==='KeyD'&&ids.length){e.preventDefault();duplicate(ids);}
    if(e.key==='Escape')setMenu(undefined);
   }} onContextMenu={e=>{e.preventDefault();setMenu({id:0,x:Math.min(e.clientX,innerWidth-200),y:Math.min(e.clientY,innerHeight-160)})}}>
   <button className="treerow world" aria-expanded={expanded} onClick={()=>setExpanded(v=>!v)}
    onDragOver={e=>{if(e.dataTransfer.types.includes('application/x-stratum-entity'))e.preventDefault()}} onDrop={e=>move(e,0)}>
    <span><Icon name={expanded?'down':'arrow'} size={12}/><Icon name="world"/>{level}</span><span>World</span>
   </button>
   {rows.map(({entity,depth})=>{
    const branch=children.has(entity.id),open=!closed.has(entity.id),visible=entity.components.visibility?.visible!==false;
    return <div key={entity.id} className={'treerow object entity-row '+(isOn(entity.id)?'selected':'')}
      draggable={renaming!==entity.id} onDragStart={e=>e.dataTransfer.setData('application/x-stratum-entity',String(entity.id))}
      onDragOver={e=>{if(e.dataTransfer.types.includes('application/x-stratum-entity'))e.preventDefault()}} onDrop={e=>move(e,entity.id)}
      onContextMenu={e=>{e.preventDefault();e.stopPropagation();if(!isOn(entity.id))select([entity.id]);setMenu({id:entity.id,x:Math.min(e.clientX,innerWidth-200),y:Math.min(e.clientY,innerHeight-160)})}}>
      <span style={{paddingInlineStart:Math.min(depth,18)*12}}>
       <button className="entity-toggle" disabled={!branch} aria-label={open?'Collapse children':'Expand children'} onClick={()=>setClosed(old=>{
        const next=new Set(old);if(open)next.add(entity.id);else next.delete(entity.id);return next;
       })}>{branch&&<Icon name={open?'down':'arrow'} size={12}/>}</button>
       <Icon name={entity.components.camera?'camera':'box'} size={14}/>
       {renaming===entity.id?<input className="inline-edit" aria-label="Rename entity" autoFocus defaultValue={entity.name}
        onBlur={()=>setRenaming(0)} onFocus={e=>e.currentTarget.select()} onKeyDown={e=>{
         if(e.key==='Enter'){edit('rename',{id:entity.id,name:e.currentTarget.value.trim()});setRenaming(0)}
         if(e.key==='Escape')setRenaming(0);
        }}/>:<button className="entity-name" aria-pressed={isOn(entity.id)} onClick={e=>click(entity.id,e)} onDoubleClick={()=>setRenaming(entity.id)}>
         {entity.name}</button>}
      </span>
      <span><span>{entity.components.brush?'Brush':entity.components.mesh?'Mesh':entity.components.camera?'Camera':'Entity'}</span>
       <button className={'entity-toggle '+(!visible?'hidden-entity':'')} aria-label={visible?'Hide entity':'Show entity'} onClick={()=>visibility(entity)}><Icon name="eye" size={14}/></button></span>
     </div>;
   })}
   {expanded&&!rows.length&&<div className="empty">{search?'No matching entities':'No entities in this level'}</div>}
   {menu&&<div className="context-menu" style={{left:menu.x,top:menu.y}} onClick={e=>e.stopPropagation()}>
    {menu.id?<><button onClick={()=>{setRenaming(menu.id);setMenu(undefined)}}>Rename</button>
     <button onClick={()=>{duplicate(ids.includes(menu.id)?ids:[menu.id]);setMenu(undefined)}}>Duplicate</button>
     <button onClick={()=>{remove(ids.includes(menu.id)?ids:[menu.id]);setMenu(undefined)}}>Delete</button></>:
     [undefined,'cube','sphere','plane'].map(kind=><button key={kind||'entity'} onClick={()=>{edit('create',{name:kind||'Entity',primitive:kind});setMenu(undefined)}}>Add {kind||'empty entity'}</button>)}
   </div>}
  </div><div className="panelstatus">{entities.length} entities{ids.length>0?' · '+ids.length+' selected':''}</div>
 </>;
}

function NumberField({value,label,apply,step=1}:{value:number|undefined;label:string;apply:(value:number)=>void;step?:number}){
 const [draft,setDraft]=useState<string>(),draftRef=useRef<string|undefined>(undefined),drag=useRef<{start:number;value:number;current:number}|undefined>(undefined);
 function change(text:string|undefined){draftRef.current=text;setDraft(text);}
 function commit(){
  const raw=draftRef.current;if(raw===undefined)return;
  const next=parseNumericDraft(raw);change(undefined);
  if(next!==undefined&&next!==value)apply(next);
 }
 return <div className="number-field">
  <button type="button" className="numeric-drag" title={'Drag '+label} aria-label={'Drag '+label}
   onPointerDown={e=>{if(e.button!==0)return;const n=value??0;drag.current={start:e.clientX,value:n,current:n};e.currentTarget.setPointerCapture(e.pointerId);}}
   onPointerMove={e=>{if(!drag.current)return;const d=drag.current;d.current=Math.round((d.value+(e.clientX-d.start)*step*.25)*10000)/10000;change(String(d.current));}}
   onPointerUp={()=>{const d=drag.current;drag.current=undefined;change(undefined);if(d&&d.current!==d.value)apply(d.current);}}
   onLostPointerCapture={()=>{drag.current=undefined;change(undefined);}}>↔</button>
  <input aria-label={label} type="text" inputMode="decimal" placeholder={value===undefined?'Multiple values':undefined}
   value={draft??(value===undefined?'':String(Number(value.toFixed(5))))}
   aria-invalid={draft!==undefined&&parseNumericDraft(draft)===undefined||undefined}
   title="Enter or click away to apply; Escape cancels"
   onChange={e=>change(e.target.value)} onBlur={()=>{if(!drag.current)commit()}} onKeyDown={e=>{
    if(e.key==='Enter'){e.preventDefault();e.stopPropagation();if(draftRef.current===undefined||parseNumericDraft(draftRef.current)!==undefined){commit();e.currentTarget.blur()}}
    if(e.key==='Escape'){e.preventDefault();e.stopPropagation();change(undefined);e.currentTarget.blur()}
   }}/>
 </div>;
}

export function WorldDetails({entities,metadata,query,edit}:{entities:Entity[];metadata:Component[];query:string;edit:Ops}){
 const search=query.trim().toLocaleLowerCase();
 const match=(...values:string[])=>values.some(v=>v.toLocaleLowerCase().includes(search));
 const obj=entities[0];
 if(!obj)return <div className="empty">Select an entity</div>;
 function batch(command:string,values:(e:Entity)=>Record<string,unknown>){
  edit('batch',{edits:entities.map(entity=>({command,args:{id:entity.id,...values(entity)}}))});
 }
 function equal<T,>(get:(e:Entity)=>T):T|undefined{
  const first=get(obj);return entities.every(e=>get(e)===first)?first:undefined;
 }
 const setProp=(key:string,field:string,value:unknown)=>batch('component',()=>({key,action:'update',values:{[field]:value}}));
 return <div className="properties world-edit-properties">
 {match('Entity','Name','Active')&&<details open><summary>Entity</summary>
  {entities.length===1&&<label className="prop"><span>Name</span><input className="inline-edit" key={obj.id+' '+obj.name} aria-label="Entity name" defaultValue={obj.name}
    onKeyDown={e=>{if(e.key==='Enter')edit('rename',{id:obj.id,name:e.currentTarget.value.trim()});if(e.key==='Escape'){e.currentTarget.value=obj.name;e.currentTarget.blur();e.stopPropagation()}}}/></label>}
  <label className="prop"><span>Active</span><input type="checkbox" checked={equal(e=>e.active)??false} onChange={e=>{const active=e.target.checked;batch('active',()=>({active}));}}/></label>
 </details>}
 {match('Transform','Position','Rotation','Scale')&&<details open><summary>Transform</summary>
  {(['position','euler','scale'] as const).map(field=>{
   const get=(e:Entity)=>field==='euler'?e.euler:e.transform[field];
   const label=field==='euler'?'Rotation':field==='position'?'Position':'Scale';
   return <div className="prop world-vector" key={field}><span>{label}</span><div className="xyz">
    {[0,1,2].map((axis)=><div key={axis} className={'axis axis'+axis}><NumberField value={equal(e=>get(e)[axis])}
     label={label+' '+['X','Y','Z'][axis]} step={field==='scale'?.02:1} apply={value=>batch('transform',()=>({axisEdit:{field,index:axis,value}}))}/></div>)}
   </div></div>;
  })}
  <button className="tool" onClick={()=>batch('transform',()=>({position:[0,0,0],euler:[0,0,0],scale:[1,1,1]}))}>Reset Transform</button>
 </details>}
 {metadata.filter(component=>entities.every(e=>e.components[component.key])&&match(component.label,...component.fields.map(f=>f.label))).map(component=>
  <details key={component.key} open><summary>{component.label}</summary>
   {component.fields.filter(field=>match(component.label,field.label)).map(field=>{
    if(component.key==='mesh'&&['tint','previewMaterial'].includes(field.key)&&entities.some(e=>!!e.components.mesh.materialAsset))return null;
    const value=equal(e=>e.components[component.key][field.key]);
    const apply=(v:unknown)=>setProp(component.key,field.key,v);
    return <div className="prop" key={field.key}><label>{field.label}</label>
     <div>{field.type==='number'?<NumberField label={field.label} value={typeof value==='number'?value:undefined} apply={apply}/>:
      field.type==='bool'?<input aria-label={field.label} type="checkbox" checked={value===true} onChange={e=>apply(e.target.checked)}/>:
      field.type==='string'?<input key={String(value)} className="inline-edit" aria-label={field.label}
       defaultValue={typeof value==='string'?value:''} placeholder="Multiple values"
       onKeyDown={e=>{if(e.key==='Enter')apply(e.currentTarget.value);if(e.key==='Escape'){e.currentTarget.value=String(value??'');e.stopPropagation()}}}/>:
      field.type==='enum'?<select aria-label={field.label} value={typeof value==='string'?value:''} onChange={e=>apply(e.target.value)}>
       {value===undefined&&<option value="" disabled>Multiple values</option>}{field.options?.map(x=><option value={x} key={x}>{x}</option>)}</select>:
      <div className="xyz">{[0,1,2,3].map(index=><NumberField key={index} label={field.label+' '+['R','G','B','A'][index]}
       value={equal(e=>(e.components[component.key][field.key] as number[])[index])} step={.02}
       apply={v=>batch('component',e=>({key:component.key,action:'update',values:{[field.key]:(e.components[component.key][field.key] as number[]).map((n,i)=>i===index?v:n)}}))}/>)}</div>}</div>
    </div>;
   })}
   {component.key==='mesh'&&entities.some(e=>!!e.components.mesh.materialAsset)&&<><small>Appearance follows the saved Material asset.</small><button className="tool" onClick={()=>batch('component',()=>({key:'mesh',action:'update',values:{materialAsset:''}}))}>Detach Material (restore local values)</button></>}
   <button className="tool" onClick={()=>batch('component',()=>({key:component.key,action:'reset'}))}>Reset to Default</button>
   <button className="tool" onClick={()=>batch('component',()=>({key:component.key,action:'remove'}))}>Remove Component</button>
  </details>)}
 <label className="prop"><span>Add Component</span><select aria-label="Add Component" value="" onChange={e=>{
  const key=e.target.value;if(key)batch('component',()=>({key,action:'add'}));
 }}><option value="" disabled>Select type</option>{metadata.filter(c=>entities.every(entity=>!entity.components[c.key])).map(c=><option key={c.key} value={c.key}>{c.label}</option>)}</select></label>
 </div>;
}
