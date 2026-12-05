import React,{useEffect,useMemo,useRef,useState} from 'react';
import {createRoot} from 'react-dom/client';
import {fields,readSurface,editSurface} from './mx-surface.mjs';
import './texture-editor.css';
import './mx-editor.css';
type Asset={id:string;name:string;path:string;texture?:{format:number}};
type Doc={id:string;xml:string;originalXml:string};
type Init={asset:Asset;document:Doc;textures:Asset[]};
type Frame={url:string;backend:string;width:number;height:number;compiled:number};
declare global {interface Window{mxEditor:{call:(action:string,args?:unknown)=>Promise<unknown>}}}
const api=(action:string,args?:unknown)=>window.mxEditor.call(action,args);
const initialCamera={yaw:-130,pitch:32,distance:350,panX:0,panY:0,lightYaw:-140,background:.03};
const hex=(s:string)=>'#'+s.split(',').map(n=>Math.round(Math.max(0,Math.min(1,Number(n)))*255).toString(16).padStart(2,'0')).join('');
function Editor({initial}:{initial:Init}){
 const [saved,setSaved]=useState(initial.document.xml),[xml,setXml]=useState(initial.document.xml),[tab,setTab]=useState<'surface'|'xml'>('surface'),[frame,setFrame]=useState<Frame>(),[error,setError]=useState(''),[busy,setBusy]=useState(false),[primitive,setPrimitive]=useState('sphere'),[camera,setCamera]=useState(initialCamera);
 const busyRef=useRef(false),dirty=xml!==saved,drag=useRef<{x:number;y:number;yaw:number;pitch:number}|null>(null);
 const model=useMemo(()=>{try{return {values:readSurface(xml),error:''}}catch(e){return {values:undefined,error:String(e)}}},[xml]);
 useEffect(()=>{void api('dirty',dirty).catch(e=>setError(String(e)))},[dirty]);
 async function render(p=primitive,c=camera){const f=await api('preview',{primitive:p,camera:c}) as Frame;setFrame(f)}
 async function run(save=false,p=primitive,c=camera){
  if(busyRef.current)return;busyRef.current=true;setBusy(true);setError('');
  try{if(save&&dirty){const d=await api('save',{xml}) as Doc;setSaved(d.xml);setXml(d.xml);}await render(p,c);}catch(e){setError(String(e));setFrame(undefined);}finally{busyRef.current=false;setBusy(false);}
 }
 useEffect(()=>{void run()},[]);
 useEffect(()=>{const listener=(e:KeyboardEvent)=>{if((e.ctrlKey||e.metaKey)&&e.key.toLowerCase()==='s'){e.preventDefault();void run(true)}};window.addEventListener('keydown',listener);return()=>window.removeEventListener('keydown',listener)},[xml,saved,primitive,camera]);
 function change(key:string,op:'value'|'map'|'strength',value:string){try{setXml(editSurface(xml,key,op,value));setError('')}catch(e){setError(String(e))}}
 function selectPrimitive(p:string){setPrimitive(p);void run(false,p)}
 function mapChange(name:string,value:string){const current=model.values?.[name];if(current?.custom&&!window.confirm('Replace this existing graph connection? Other nodes will be preserved.'))return;change(name,'map',value)}
 return <div className="te-shell mx-shell"><header className="te-menu"><span className="te-mark">S</span><strong>MaterialX Editor</strong><span className="te-name">{initial.asset.name}{dirty?' *':''}</span><span className="te-spacer"/><span className="te-muted">Standard Surface · MaterialX 1.39</span></header>
 <div className="te-toolbar"><button className="te-primary" disabled={busy||!dirty} onClick={()=>void run(true)}>Save &amp; Preview</button><button disabled={busy} onClick={()=>void run()}>Refresh Preview</button><button disabled={busy||!dirty} onClick={()=>{setXml(saved);setError('')}}>Revert</button><i/>{['sphere','cube','plane'].map(p=><button key={p} disabled={busy} className={primitive===p?'te-selected':''} onClick={()=>selectPrimitive(p)}>{p[0].toUpperCase()+p.slice(1)}</button>)}<button disabled={busy} onClick={()=>{setCamera(initialCamera);void run(false,primitive,initialCamera)}}>Reset Camera</button><span className="te-spacer"/><button disabled={busy} className={tab==='surface'?'te-selected':''} onClick={()=>setTab('surface')}>Surface</button><button disabled={busy} className={tab==='xml'?'te-selected':''} onClick={()=>setTab('xml')}>MaterialX XML</button></div>
 <main className="mx-main"><section className="te-preview"><div className="te-panel-title">Native Preview<span>{frame?`${frame.backend} · ${frame.width} × ${frame.height}`:'MaterialX'}</span></div>
 <div className="mx-preview" onPointerDown={e=>{if(busy||e.button!==0)return;e.currentTarget.setPointerCapture(e.pointerId);drag.current={x:e.clientX,y:e.clientY,yaw:camera.yaw,pitch:camera.pitch}}} onPointerUp={e=>{const d=drag.current;drag.current=null;if(!d||busy)return;const c={...camera,yaw:((d.yaw+(e.clientX-d.x)*.5+540)%360)-180,pitch:Math.min(80,Math.max(-80,d.pitch+(e.clientY-d.y)*.5))};setCamera(c);void run(false,primitive,c)}} onPointerCancel={()=>drag.current=null}>
 {frame?<img draggable={false} src={frame.url} alt="Native MaterialX preview"/>:<span>{busy?'Rendering…':'Preview unavailable'}</span>}{busy&&frame&&<div className="mx-preview-status">Updating…</div>}</div>
 <div className="mx-preview-controls"><label>Distance <input type="range" min="180" max="700" value={camera.distance} disabled={busy} onChange={e=>setCamera(c=>({...c,distance:Number(e.target.value)}))}/></label><label>Light angle <input type="range" min="-180" max="180" value={camera.lightYaw} disabled={busy} onChange={e=>setCamera(c=>({...c,lightYaw:Number(e.target.value)}))}/></label><button disabled={busy} onClick={()=>void run()}>Apply View</button></div>
 <p className="te-help">Drag to orbit. Preview displays the last saved document; Save &amp; Preview applies edits to linked scene objects. HDR IBL uses the active native renderer.</p></section>
 <aside className="te-details mx-details"><div className="te-panel-title">{tab==='surface'?'Standard Surface':'Native document'}<span>{dirty?'Unsaved':'Saved'}</span></div>
 {tab==='xml'?<><p className="te-help">Edit native MaterialX XML. The asset service validates the document and texture IDs before saving. No legacy graph compiler is used.</p><textarea aria-label="MaterialX XML" className="mx-xml" spellCheck={false} value={xml} disabled={busy} onChange={e=>setXml(e.target.value)}/></>:model.values?fields.map(f=>{const v=model.values![f.name];return <section className="mx-field" key={f.name}><h3>{f.label}</h3>
 {f.type==='float'&&<label className="te-property"><span>Value</span><input aria-label={f.label+' value'} type="number" step="0.01" min="0" max="1" value={v.connected?'':v.value} disabled={busy||!!v.connected} onChange={e=>{if(e.target.value!=='')change(f.name,'value',e.target.value)}}/></label>}
 {f.type==='color3'&&<label className="te-property"><span>Color (linear RGB)</span><input aria-label={f.label+' color'} type="color" value={v.connected?'#ffffff':hex(v.value)} disabled={busy||!!v.connected} onChange={e=>change(f.name,'value',[1,3,5].map(i=>(parseInt(e.target.value.slice(i,i+2),16)/255).toFixed(5)).join(', '))}/></label>}
 {f.map&&<label className="te-property"><span>Texture map</span><select aria-label={f.label+' texture'} disabled={busy} value={v.custom?'__custom':v.texture} onChange={e=>mapChange(f.name,e.target.value)}><option value="">None (constant)</option>{v.custom&&<option value="__custom" disabled>Custom connection: {v.connected}</option>}{v.texture&&!initial.textures.some(t=>t.id===v.texture)&&<option value={v.texture}>Missing texture</option>}{initial.textures.map(t=><option key={t.id} value={t.id}>{t.path} · {t.texture?.format===1?'sRGB':t.texture?.format===2?'Linear':'HDR'}</option>)}</select></label>}
 {v.connected&&<small className="mx-link">Connected: {v.connected}{v.custom?' · custom graph':''}</small>}
 {f.name==='normal'&&v.texture&&<label className="te-property"><span>Normal Strength</span><input aria-label="Normal Strength" type="number" min="0" max="4" step="0.1" disabled={busy||v.strengthConnected} value={v.strength} onChange={e=>{if(e.target.value!=='')change(f.name,'strength',e.target.value)}}/></label>}
 {f.map&&v.texture&&['metalness','specular','specular_roughness','normal'].includes(f.name)&&initial.textures.find(t=>t.id===v.texture)?.texture?.format===1&&<small className="mx-warning">Data maps should use Linear color space in Texture Editor.</small>}
 </section>}):<p className="te-error">{model.error}</p>}
 </aside></main><footer className={error?'te-error':''}><span>{error||(busy?'Working…':dirty?'Unsaved changes — preview shows saved material':'MaterialX document saved')}</span><span className="mx-footer-note">Opaque Standard Surface</span></footer></div>
}
const root=createRoot(document.getElementById('root')!);api('get').then(a=>root.render(<Editor initial={a as Init}/>)).catch(e=>root.render(<div className="te-error">{String(e)}</div>));
