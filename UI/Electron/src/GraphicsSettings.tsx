import React,{useEffect,useRef,useState} from 'react';
export type GraphicsApi='OpenGL'|'Vulkan';
export type GraphicsState={preferred:GraphicsApi;requested:GraphicsApi;active:GraphicsApi|null;warning:string;available:Record<GraphicsApi,boolean>};
export type GraphicsAPI={ (action:'get'):Promise<GraphicsState>; (action:'apply',api:GraphicsApi):Promise<{restart?:boolean;cancelled?:boolean}> };
export function GraphicsSettings({onClose}:{onClose:()=>void}){
 const [state,setState]=useState<GraphicsState>(),[choice,setChoice]=useState<GraphicsApi>('OpenGL'),[busy,setBusy]=useState(false),[error,setError]=useState('');
 const lock=useRef(false);
 useEffect(()=>{let alive=true;window.stratum.graphics('get').then(s=>{if(alive){setState(s);setChoice(s.requested)}}).catch(e=>{if(alive)setError(String(e))});return()=>{alive=false}},[]);
 async function apply(){if(lock.current||!state?.available[choice])return;lock.current=true;setBusy(true);setError('');try{const r=await window.stratum.graphics('apply',choice);if(!r.cancelled&&!r.restart)onClose();if(r.restart)return;}catch(e){setError(String(e))}finally{lock.current=false;setBusy(false)}}
 return <div className="pm-settings-overlay" onKeyDown={e=>{if(e.key==='Escape'){e.stopPropagation();if(!busy)onClose()}}}><form className="pm-settings" role="dialog" aria-modal="true" aria-label="Graphics API Settings" onSubmit={e=>{e.preventDefault();void apply()}}>
 <header><b>Graphics API Settings</b><button type="button" disabled={busy} aria-label="Close graphics settings" onClick={onClose}>×</button></header>
 <div className="pm-settings-body">
 {error&&<div className="pm-alert" role="alert">{error}</div>}
 {state?<><div className="pm-data"><span>Active API</span><b>{state.active??'Engine offline'}</b><span>Saved API</span><b>{state.preferred}</b></div>
 {state.warning&&<div className="pm-warn" role="status">{state.warning}</div>}
 <label>Graphics API<select autoFocus aria-label="Graphics API" className="graphics-api-select" disabled={busy} value={choice} onChange={e=>setChoice(e.target.value as GraphicsApi)}><option value="OpenGL" disabled={!state.available.OpenGL}>OpenGL 4.5{state.available.OpenGL?'':' — not built'}</option><option value="Vulkan" disabled={!state.available.Vulkan}>Vulkan{state.available.Vulkan?'':' — not built'}</option></select></label>
 <p className="pm-note">Installed bridges are listed above. GPU and Vulkan driver compatibility are checked when starting the engine. Build with -VulkanPreview if the Vulkan bridge is missing.</p>
 <p className="pm-note">Applying a different API restarts the native engine and reloads the current project and last saved level. Save changes when prompted. Camera state, selection and undo history reset. If Vulkan fails to initialize, Stratum attempts OpenGL once.</p></>:<p className="pm-note">{error?'Graphics settings unavailable.':'Loading graphics settings…'}</p>}
 <div className="pm-actions"><button type="button" className="pm-secondary" disabled={busy} onClick={onClose}>Cancel</button><button type="submit" className="pm-primary" disabled={busy||!state?.available[choice]}>{busy?'Restarting…':state?.active===choice?'Save preference':'Apply & Restart Engine'}</button></div>
 </div></form></div>
}
