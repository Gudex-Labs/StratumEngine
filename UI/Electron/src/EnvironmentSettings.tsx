import React,{useEffect,useState} from 'react';
import type {Asset} from './ContentBrowser';

type Settings={texture:string;intensity:number;yaw:number;samples:number};
type State={value:Settings;warning:string};
export type EnvironmentAPI=(action:'get'|'apply',value?:Settings)=>Promise<State>;
const studio:Settings={texture:'',intensity:.6,yaw:0,samples:8};
function isHdri(item:Asset){
 const t=item.texture;
 return item.kind==='texture'&&!item.missing&&t?.format===3&&t.height>0&&t.width===2*t.height;
}

export function EnvironmentSettings({assets,onAssets,connected}:{
 assets:Asset[];onAssets:(items:Asset[])=>void;connected:boolean;
}){
 const [saved,setSaved]=useState<State>(),[draft,setDraft]=useState<Settings>(studio);
 const [busy,setBusy]=useState(false),[error,setError]=useState(''),[message,setMessage]=useState('');
 useEffect(()=>{
  if(!connected)return;
  let active=true;
  window.stratum.environment('get').then(state=>{
   if(active){setSaved(state);setDraft(state.value);setError('');}
  }).catch(error=>{if(active)setError(String(error));});
  return()=>{active=false;};
 },[connected]);
 const choices=assets.filter(isHdri);
 const missing=draft.texture!==''&&!choices.some(item=>item.id===draft.texture);
 const dirty=saved&&Object.keys(draft).some(k=>draft[k as keyof Settings]!==saved.value[k as keyof Settings]);
 function update(change:Partial<Settings>){setDraft(current=>({...current,...change}));setMessage('');}
 async function importHdri(){
  setBusy(true);setError('');setMessage('');
  try{
   const result=await window.stratum.assets('importTexture',{folder:'',hdri:true}) as {id:string;items:Asset[]}|null;
   if(result){onAssets(result.items);update({texture:result.id});}
  }catch(error){setError(String(error));}finally{setBusy(false);}
 }
 async function apply(){
  setBusy(true);setError('');
  try{const state=await window.stratum.environment('apply',draft);setSaved(state);setDraft(state.value);setMessage('Saved to project.');}
  catch(error){setError(String(error));}finally{setBusy(false);}
 }
 const disabled=busy||!connected||!saved;
 return <div className="properties world-properties">
  <details open>
   <summary>Environment Lighting</summary>
   <form className="environment-settings" onSubmit={event=>{event.preventDefault();if(!disabled&&!missing)void apply()}}
    onPointerDownCapture={event=>{if(event.target instanceof HTMLInputElement||event.target instanceof HTMLSelectElement)
     void window.stratum.window('focusEditor').catch(error=>setError(String(error)))}}
   >
    <label>HDRI<select disabled={disabled} value={draft.texture} onChange={event=>update({texture:event.target.value})}>
     <option value="">Studio</option>
     {missing&&<option value={draft.texture}>Unavailable HDRI</option>}
     {choices.map(item=><option key={item.id} value={item.id}>{item.path}</option>)}
    </select></label>
    <button type="button" className="tool" disabled={disabled} onClick={()=>void importHdri()}>Import HDRI…</button>
    <label>Intensity <output>{draft.intensity.toFixed(2)}×</output>
     <input type="range" min={0} max={4} step={.01} value={draft.intensity} disabled={disabled} onChange={event=>update({intensity:event.target.valueAsNumber})}/>
    </label>
    <label>Rotation <output>{draft.yaw}°</output>
     <input type="range" min={-180} max={180} step={1} value={draft.yaw} disabled={disabled} onChange={event=>update({yaw:event.target.valueAsNumber})}/>
    </label>
    <label>Reflection Samples<select disabled={disabled} value={draft.samples} onChange={event=>update({samples:Number(event.target.value)})}>
     <option value={8}>8 · Standard</option><option value={16}>16 · High</option><option value={32}>32 · Ultra</option>
    </select></label>
    <p>Provides indirect light and reflections for MaterialX surfaces. Use a 2:1 equirectangular .hdr image.</p>
    {!connected&&<p role="status">Connect the engine to edit environment lighting.</p>}
    {saved?.warning&&<p className="environment-warning" role="status">{saved.warning}</p>}
    {missing&&<p className="environment-warning" role="status">Studio lighting is used while the saved HDRI is unavailable.</p>}
    {error&&<p className="environment-warning" role="alert">{error}</p>}
    <div className="environment-actions">
     <button type="button" className="tool" disabled={disabled} onClick={()=>update(studio)}>Restore Studio Defaults</button>
     <button className="tool active" type="submit" disabled={disabled||missing||(!dirty&&!saved?.warning)}>{busy?'Working…':'Apply'}</button>
    </div>
    {message&&<p role="status">{message}</p>}
   </form>
  </details>
 </div>;
}
