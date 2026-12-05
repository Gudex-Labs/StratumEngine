import React,{useState} from 'react';
import {materialPresets,materialSwatch,type Material} from './legacy-material';
import type {Asset} from './ContentBrowser';
export type Surface=Material&{materialAsset?:string;repeat:[number,number];offset:[number,number];rotation:number};
export type SurfaceOverride={face:number;surface:Surface};
const defaultSurface:Surface={preset:'none',tint:[.65,.68,.72],repeat:[1,1],offset:[0,0],rotation:0};
export function SurfacePanel({face,current,assets,apply,reset}:{face:number;current?:Surface;assets:Asset[];apply:(surface:Surface)=>void;reset:()=>void}){
 const saved=current??defaultSurface;
 const linked=assets.find(a=>a.id===saved.materialAsset&&!a.missing&&!a.error)?.material;
 const initial:Surface=linked?{...saved,...linked,texture:linked.texture}:saved;
 const [preset,setPreset]=useState(initial.preset),[tint,setTint]=useState(initial.tint);
 const [repeat,setRepeat]=useState(initial.repeat.map(String)),[offset,setOffset]=useState(initial.offset.map(String)),[rotation,setRotation]=useState(String(initial.rotation));
 const [assetId,setAssetId]=useState(initial.materialAsset??''),[texture,setTexture]=useState(initial.texture??'');
 const textures=assets.filter(a=>a.kind==='texture'&&a.root==='project'&&!a.missing&&!a.error);
 const valid=(values:string[],min:number,max:number)=>values.every(v=>v.trim()!==''&&Number.isFinite(Number(v))&&Number(v)>=min&&Number(v)<=max);
 const canApply=valid(repeat,.01,100)&&valid(offset,-100,100)&&valid([rotation],-360,360);
 const choices=assets.filter(a=>a.root==='project'&&(a.kind==='materialx'||(a.kind==='material'&&a.material))&&!a.missing&&!a.error);
 function pair(label:string,values:string[],setValues:React.Dispatch<React.SetStateAction<string[]>>,min:number,max:number){
  return <div className="prop"><span>{label} U/V</span><div className="xyz">{values.map((v,i)=><input key={i} aria-label={label+' '+['U','V'][i]} type="number" min={min} max={max} step="any" value={v} onChange={e=>setValues(old=>old.map((n,j)=>i===j?e.target.value:n))}/>)}</div></div>;
 }
 return <details open><summary>Surface — Face {face}</summary>
  <form onSubmit={e=>{e.preventDefault();if(canApply)apply({preset,tint,repeat:repeat.map(Number) as Surface['repeat'],offset:offset.map(Number) as Surface['offset'],rotation:Number(rotation),...(texture?{texture}:{}),...(assetId?{materialAsset:assetId}:{})});}}>
   <div className="prop"><span>Material asset</span><select aria-label="Face material asset" value={assetId} onChange={e=>{const id=e.target.value;setAssetId(id);const value=choices.find(a=>a.id===id)?.material;if(value){setPreset(value.preset);setTint(value.tint);setTexture(value.texture??'');}}}><option value="">Custom values</option>{assetId&&!choices.some(a=>a.id===assetId)&&<option value={assetId}>Missing material</option>}{choices.map(a=><option key={a.id} value={a.id}>{a.path}</option>)}</select></div>
   <div className="prop"><span>Surface preset</span><select aria-label="Face surface preset" value={preset} onChange={e=>{setPreset(e.target.value as Material['preset']);setAssetId('');setTexture('')}}>{materialPresets.map(p=><option key={p} value={p}>{p}</option>)}</select></div>
   <div className="prop"><span>Albedo texture</span><select aria-label="Face albedo texture" value={texture} onChange={e=>{setTexture(e.target.value);setAssetId('');if(e.target.value)setPreset('none')}}><option value="">None</option>{texture&&!textures.some(t=>t.id===texture)&&<option value={texture}>Missing texture</option>}{textures.map(t=><option key={t.id} value={t.id}>{t.path}</option>)}</select></div>
   <div className="prop"><span>Tint</span><input aria-label="Face tint" type="color" value={materialSwatch({preset,tint})} onChange={e=>{const h=e.target.value;setTint([1,3,5].map(i=>parseInt(h.slice(i,i+2),16)/255) as Material['tint']);setAssetId('')}}/></div>
   {pair('Repeat',repeat,setRepeat,.01,100)}{pair('Offset',offset,setOffset,-100,100)}
   <div className="prop"><span>Rotation (deg)</span><input aria-label="Surface rotation" type="number" min="-360" max="360" step="any" value={rotation} onChange={e=>setRotation(e.target.value)}/></div>
   <div className="subbar"><button className="tool" type="submit" disabled={!canApply}>Apply Surface</button><button className="tool" type="button" disabled={!current} onClick={reset}>Reset Face</button></div>
   <small>Planar world UVs. One repeat per metre at 1.0. Linked materials update when saved. Editing preset, texture or tint detaches the link; UV edits preserve it.</small>
  </form>
 </details>;
}
