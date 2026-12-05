import React,{useEffect,useState} from 'react';
import type {Entity} from './WorldPanels';
import type {Asset} from './ContentBrowser';
import {SurfacePanel,type SurfaceOverride} from './SurfacePanel';

export type GeometryMode='object'|'face'|'edge'|'vertex';
const presets=['box','wedge','cylinder','cone','sphere','staircase','floor','wall','ceiling'] as const;
type Preset=typeof presets[number];
const shapes:Record<string,[number,number,number]>={floor:[500,500,20],wall:[400,25,300],ceiling:[500,500,20],staircase:[360,160,180]};

export function GeometryPanel({entity,mode,setMode,index,setIndex,revision,grid,edit,info,onError,assets}:{
 entity?:Entity;mode:GeometryMode;setMode:(mode:GeometryMode)=>void;index:number;setIndex:(value:number)=>void;revision:number;
 assets:Asset[];grid:number;edit:(action:string,params?:unknown)=>void;info:(id:number)=>Promise<unknown>;onError:(error:unknown)=>void}){
 const [preset,setPreset]=useState<Preset>('box'),[sizes,setSizes]=useState(['100','100','100']);
 const [segments,setSegments]=useState(16),[operation,setOperation]=useState('add');
 const [geometry,setGeometry]=useState<{faces:number;edges:number;vertices:number;bounds:{min:number[];max:number[]}}>();
 const [delta,setDelta]=useState(['0','0','0']),[extrude,setExtrude]=useState('25'),[factor,setFactor]=useState('1');
 const brush=entity?.components.brush;
 const surfaceOverrides=(brush?.surfaces as SurfaceOverride[]|undefined)??[];
 const surface=surfaceOverrides.find(s=>s.face===index)?.surface;
 useEffect(()=>{
  setGeometry(undefined);
  if(!entity||!brush)return;
  let live=true;
  void info(entity.id).then(value=>{if(live)setGeometry(value as NonNullable<typeof geometry>)}).catch(error=>{if(live)onError(error)});
  return()=>{live=false};
 },[entity?.id,revision,!!brush]);
 const count=mode==='face'?geometry?.faces:mode==='edge'?geometry?.edges:geometry?.vertices;
 function create(e:React.FormEvent){
  e.preventDefault();
  const primitive=['floor','wall','ceiling'].includes(preset)?'box':preset;
  const z=preset==='floor'?-10:preset==='wall'?150:preset==='ceiling'?290:0;
  edit('create',{name:preset[0].toUpperCase()+preset.slice(1),components:{brush:{primitive,operation,size:sizes.map(Number),segments,order:0,group:'Geometry',edits:[]}},
   transform:{position:[0,0,z],rotation:[0,0,0,1],scale:[1,1,1]}});
 }
 function update(values:Record<string,unknown>){if(entity)edit('component',{id:entity.id,key:'brush',action:'update',values});}
 function apply(extrusion=0){
  if(!entity||mode==='object'||!count||index<0||index>=count)return;
  const round=(value:number)=>grid>0?Math.round(value/grid)*grid:value;
  edit('brushEdit',{id:entity.id,edit:{mode,index,delta:delta.map(v=>round(Number(v))),extrude:round(extrusion),scale:Number(factor)}});
 }
 return <div className="geometry-panel">
  <div className="subbar geometry-modes">{(['object','face','edge','vertex'] as const).map(value=>
   <button type="button" key={value} className={'tool '+(mode===value?'active':'')} onClick={()=>{setMode(value);setIndex(0)}}>{value[0].toUpperCase()+value.slice(1)}</button>)}</div>
  <details open><summary>Create Brush</summary>
   <form onSubmit={create}>
    <div className="prop"><label htmlFor="brush-shape">Shape</label><select id="brush-shape" value={preset} onChange={e=>{
     const shape=e.target.value as Preset;setPreset(shape);setSizes((shapes[shape]||[100,100,100]).map(String));
    }}>{presets.map(shape=><option key={shape} value={shape}>{shape[0].toUpperCase()+shape.slice(1)}</option>)}</select></div>
    <div className="prop"><span>Size XYZ (cm)</span><div className="xyz">{sizes.map((n,i)=><input key={i} type="number" min="1" max="50000" required
     aria-label={'Brush size '+['X','Y','Z'][i]} value={n} onChange={e=>setSizes(old=>old.map((v,j)=>i===j?e.target.value:v))}/>)}</div></div>
    <div className="prop"><label htmlFor="brush-segments">Segments / Steps</label><input id="brush-segments" type="number" min="4" max="48" required value={segments} onChange={e=>setSegments(Number(e.target.value))}/></div>
    <div className="prop"><label htmlFor="brush-operation">Operation</label><select id="brush-operation" value={operation} onChange={e=>setOperation(e.target.value)}>
     <option value="add">Additive / Union</option><option value="subtract">Subtractive</option><option value="intersect">Intersection</option></select></div>
    <button className="tool" type="submit">Create {preset[0].toUpperCase()+preset.slice(1)}</button>
   </form>
  </details>
  {brush&&entity&&<details open><summary>{entity.name}</summary>
   <div className="subbar">{[['Union','add'],['Subtract','subtract'],['Intersect','intersect']].map(([title,op])=>
    <button key={op} className={'tool '+(brush.operation===op?'active':'')} onClick={()=>update({operation:op})}>{title}</button>)}</div>
   <div className="prop"><span>Bounds (local)</span><span>{geometry?geometry.bounds.max.map((v,i)=>(v-geometry.bounds.min[i]).toFixed(1)).join(' × ')+' cm':'—'}</span></div>
   <div className="prop"><span>Source size XYZ</span><div className="xyz">{(brush.size as number[]).map((n,i)=><input key={i+':'+n}
     aria-label={'Source size '+['X','Y','Z'][i]} type="number" min="1" max="50000" defaultValue={n}
     onKeyDown={e=>{if(e.key==='Enter')update({size:(brush.size as number[]).map((v,j)=>i===j?Number(e.currentTarget.value):v)});if(e.key==='Escape'){e.currentTarget.value=String(n);e.stopPropagation()}}}/>)}</div></div>
   {mode!=='object'&&<><div className="prop"><span>{mode} index</span><input aria-label="Element index" type="number" min={0} max={Math.max(0,(count||1)-1)} value={index} onChange={e=>setIndex(Number(e.target.value))}/></div>
    <div className="prop"><span>Move XYZ (cm)</span><div className="xyz">{delta.map((n,i)=><input type="number" key={i} aria-label={'Element delta '+['X','Y','Z'][i]}
     value={n} onChange={e=>setDelta(old=>old.map((v,j)=>i===j?e.target.value:v))}/>)}</div></div>
    <label className="prop"><span>Element scale</span><input type="number" min=".01" max="100" step=".1" value={factor} onChange={e=>setFactor(e.target.value)}/></label>
    <button className="tool" onClick={()=>apply()} disabled={!count}>Apply Element Transform</button>
    {mode==='face'&&<div className="prop"><button className="tool" disabled={!count} onClick={()=>apply(Number(extrude))}>Extrude Face</button><input type="number" aria-label="Extrude centimeters" value={extrude} onChange={e=>setExtrude(e.target.value)}/></div>}
   </>}
   {surfaceOverrides.length>0&&<div className="subbar"><small>Reset surfaces before changing source topology.</small><button className="tool" onClick={()=>edit('brushSurface',{id:entity.id,resetAll:true})}>Reset All Surfaces</button></div>}
   {mode==='face'&&geometry&&Number.isInteger(index)&&index>=0&&index<geometry.faces&&<SurfacePanel key={entity.id+':'+index+':'+JSON.stringify(surface??null)} face={index} current={surface} assets={assets} apply={value=>edit('brushSurface',{id:entity.id,face:index,surface:value})} reset={()=>edit('brushSurface',{id:entity.id,face:index,reset:true})}/>}
  </details>}
 </div>;
}
