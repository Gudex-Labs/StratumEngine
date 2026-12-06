import React,{useCallback,useEffect,useMemo,useRef,useState} from 'react';
import {createRoot} from 'react-dom/client';
import {fields,readSurface,editSurface,readRendering,editRendering} from './mx-surface.mjs';
import {MxGraphEditor} from './MxGraphEditor';
import type {GraphTexture} from './MxGraphEditor';
import {materialChannelPreview, useNonMetalSurface, type Definition} from './mx-graph';
import {latestRunner} from './latest-runner.mjs';
import {AssetTitlebar} from './AssetTitlebar';
import './texture-editor.css';
import './mx-editor.css';
type Doc={id:string;xml:string;originalXml:string};
type Init={asset:GraphTexture;document:Doc;textures:GraphTexture[]};
type Frame={url:string;backend:string;width:number;height:number;compiled:number};
type Draft={present:string;past:string[];future:string[]};
type Page={offset:number;total:number;items:Definition[]};
type PreviewMode='lit'|'color'|'roughness';
type PreviewRequest={primitive:string;camera:typeof initialCamera;xml?:string;stage?:boolean};
type OrbitRequest={source:string;request:PreviewRequest};
declare global {interface Window{mxEditor:{call:(action:string,args?:unknown)=>Promise<unknown>;onEnvironmentChanged:(callback:()=>void)=>()=>void}}}
const api=(action:string,args?:unknown)=>window.mxEditor.call(action,args);
const thumbnail=(id:string)=>api('textureThumbnail',{id}) as Promise<string|null>;
const initialCamera={yaw:-130,pitch:32,distance:350,panX:0,panY:0,lightYaw:-140,background:.03};
const toSrgb=(value:number)=>value<=.0031308?value*12.92:1.055*value**(1/2.4)-.055;
const toLinear=(value:number)=>value<=.04045?value/12.92:((value+.055)/1.055)**2.4;
const hex=(s:string)=>'#'+s.split(',').map(n=>Math.round(toSrgb(Math.max(0,Math.min(1,Number(n))))*255).toString(16).padStart(2,'0')).join('');
function Editor({initial}:{initial:Init}){
 const [saved,setSaved]=useState(initial.document.xml),[draft,setDraft]=useState<Draft>({present:initial.document.xml,past:[],future:[]}),[tab,setTab]=useState<'graph'|'surface'|'xml'>('graph'),[frame,setFrame]=useState<Frame>(),[error,setError]=useState(''),[busy,setBusy]=useState(false),[primitive,setPrimitive]=useState('sphere'),[camera,setCamera]=useState(initialCamera);
 const [definitions,setDefinitions]=useState<Definition[]>(),[catalogError,setCatalogError]=useState(''),[catalogAttempt,setCatalogAttempt]=useState(0);
 const [previewMode,setPreviewMode]=useState<PreviewMode>('lit'),[previewSource,setPreviewSource]=useState<string>();
 const [studioStage,setStudioStage]=useState(true),[inspectorHost,setInspectorHost]=useState<HTMLDivElement|null>(null);
 const [textures,setTextures]=useState(initial.textures);
 const xml=draft.present;
 const setXml=useCallback((value:string)=>setDraft(current=>value===current.present?current:{
  present:value,past:[...current.past.slice(-39),current.present],future:[],
 }),[]);
 const history=useCallback((redo:boolean)=>{
  setDraft(current=>{
   if(redo){const [present,...future]=current.future;return present===undefined?current:{present,past:[...current.past,current.present],future};}
   const present=current.past.at(-1);return present===undefined?current:{present,past:current.past.slice(0,-1),future:[current.present,...current.future]};
  });
  setError('');
 },[]);
 const busyRef=useRef(false),dirty=xml!==saved,drag=useRef<{x:number;y:number;yaw:number;pitch:number}|null>(null);
 const orbit=useRef<ReturnType<typeof latestRunner<OrbitRequest,{frame:Frame;source:string}>>|undefined>(undefined);
 const orbitInFlight=useRef<Promise<unknown>|undefined>(undefined);
 const [environmentRevision,refreshEnvironment]=useState(0),renderedEnvironment=useRef(0);
 const model=useMemo(()=>{try{return {values:readSurface(xml),render:readRendering(xml),error:''}}catch(e){return {values:undefined,error:String(e)}}},[xml]);
 useEffect(()=>{void api('dirty',dirty).catch(e=>setError(String(e)))},[dirty]);
 function previewRequest(source:string,p:string,c:typeof initialCamera,mode:PreviewMode,stage:boolean,previewDraft:boolean):PreviewRequest{
  const draft=mode==='lit'?(previewDraft?source:undefined):materialChannelPreview(source,mode);
  return {primitive:p,camera:c,...(draft?{xml:draft}:{}),...(mode==='lit'&&stage?{stage:true}:{})};
 }
 async function run(save=false,p=primitive,c=camera,mode=previewMode,stage=studioStage){
  if(busyRef.current)return;busyRef.current=true;setBusy(true);setError('');
  try{
   orbit.current?.invalidate();
   await orbitInFlight.current?.catch(()=>{});
   let source=xml;
   if(save&&dirty){
    const d=await api('save',{xml}) as Doc;
    setSaved(d.xml);setDraft(current=>({...current,present:d.xml}));source=d.xml;
   }
   const frame=await api('preview',previewRequest(source,p,c,mode,stage,!save&&dirty)) as Frame;
   setFrame(frame);setPreviewSource(source);
  }catch(e){setError(String(e));}finally{busyRef.current=false;setBusy(false);}
 }
 useEffect(()=>{
  const runner=latestRunner<OrbitRequest,{frame:Frame;source:string}>(async({request,source})=>{
   const work=api('preview',request);
   orbitInFlight.current=work;
   try{return {frame:await work as Frame,source};}
   finally{if(orbitInFlight.current===work)orbitInFlight.current=undefined;}
  },result=>{setFrame(result.frame);setPreviewSource(result.source);},error=>setError(String(error)));
  orbit.current=runner;
  return()=>{runner.close();orbit.current=undefined;};
 },[]);
 useEffect(()=>{void run()},[]);
 useEffect(()=>window.mxEditor.onEnvironmentChanged(()=>refreshEnvironment(value=>value+1)),[]);
 useEffect(()=>{
  if(busy||renderedEnvironment.current===environmentRevision)return;
  renderedEnvironment.current=environmentRevision;
  orbitTo(camera);
 },[environmentRevision,busy]);
 useEffect(()=>{
  let active=true;
  const refresh=()=>{void api('textures').then(items=>{if(active)setTextures(items as GraphTexture[]);}).catch(error=>{if(active)setError(String(error));});};
  window.addEventListener('focus',refresh);
  return()=>{active=false;window.removeEventListener('focus',refresh);};
 },[]);
 useEffect(()=>{
  let active=true;
  async function load(){
   setCatalogError('');const items:Definition[]=[];
   for(let offset=0;;){
    const page=await api('catalog',{offset}) as Page;
    if(!active)return;
    items.push(...page.items);offset+=page.items.length;
    if(offset===page.total)break;
   }
   setDefinitions(items);
  }
  void load().catch(error=>{if(active)setCatalogError(String(error));});
  return()=>{active=false;};
 },[catalogAttempt]);
 useEffect(()=>{const listener=(e:KeyboardEvent)=>{
  if(!e.ctrlKey&&!e.metaKey)return;
  const key=e.key.toLowerCase();
  if(key==='s'){e.preventDefault();void run(true);return;}
  if(busyRef.current||(e.target instanceof HTMLElement&&e.target.closest('input, textarea, select, [contenteditable]')))return;
  if(key==='z'||key==='y'){e.preventDefault();history(key==='y'||e.shiftKey);}
 };window.addEventListener('keydown',listener);return()=>window.removeEventListener('keydown',listener)},[xml,saved,primitive,camera,history,previewMode,studioStage]);
 function change(key:string,op:'value'|'map'|'strength',value:string){try{setXml(editSurface(xml,key,op,value));setError('')}catch(e){setError(String(e))}}
 function changeRendering(key:string,value:string|boolean){try{setXml(editRendering(xml,key,value));setError('')}catch(e){setError(String(e))}}
 function selectPrimitive(p:string){setPrimitive(p);void run(false,p)}
 function mapChange(name:string,value:string){const current=model.values?.[name];if(current?.custom&&!window.confirm('Replace this existing graph connection? Other nodes will be preserved.'))return;change(name,'map',value)}
 function orbitTo(next:typeof initialCamera){
  if(busyRef.current)return;
  try{
   setCamera(next);setError('');
   orbit.current?.submit({source:xml,request:previewRequest(xml,primitive,next,previewMode,studioStage,dirty)});
  }catch(error){setError(String(error));}
 }
 return <div className="te-shell mx-shell"><AssetTitlebar editor="MaterialX Editor" name={initial.asset.name} dirty={dirty} call={api} onError={setError}/>
 <div className="te-toolbar mx-toolbar"><nav aria-label="Material views">
  <button className={tab==='graph'?'te-selected':''} onClick={()=>setTab('graph')}>Graph</button>
  <button className={tab==='surface'?'te-selected':''} onClick={()=>setTab('surface')}>Surface</button>
  <button className={tab==='xml'?'te-selected':''} onClick={()=>setTab('xml')}>MaterialX XML</button>
 </nav><span className="te-spacer"/>
 <button disabled={busy||!draft.past.length} onClick={()=>history(false)}>Undo</button>
 <button disabled={busy||!draft.future.length} onClick={()=>history(true)}>Redo</button>
 <button disabled={busy||!dirty} onClick={()=>{setXml(saved);setError('')}}>Revert</button><i/>
 <button disabled={busy} onClick={()=>void run()}>Refresh Preview</button>
 <button className="te-primary" disabled={busy||!dirty} onClick={()=>void run(true)}>Save &amp; Preview</button></div>
 <main className={tab==='graph'?'mx-main mx-main-graph':'mx-main'}><div className={tab==='graph'?'mx-side mx-side-docked':'mx-side'}><section className="te-preview"><div className="te-panel-title">Preview<span>{frame?.backend??''}</span></div>
 <div className="mx-mode"><label>Shading <select aria-label="Preview shading" value={previewMode} disabled={busy} onChange={event=>{
   const mode=event.target.value as PreviewMode;setPreviewMode(mode);void run(false,primitive,camera,mode);
 }}><option value="lit">Studio</option><option value="color">Base Color</option><option value="roughness">Roughness</option></select></label></div>
 <div className="mx-preview" onPointerDown={e=>{
   if(busy||e.button!==0)return;e.currentTarget.setPointerCapture(e.pointerId);
   drag.current={x:e.clientX,y:e.clientY,yaw:camera.yaw,pitch:camera.pitch};
 }} onPointerMove={e=>{
   const d=drag.current;if(!d||busy)return;
   const minimum=previewMode==='lit'&&studioStage?5:-80;
   orbitTo({...camera,yaw:((d.yaw+(e.clientX-d.x)*.5+540)%360)-180,pitch:Math.min(80,Math.max(minimum,d.pitch+(e.clientY-d.y)*.5))});
 }} onPointerUp={()=>drag.current=null} onPointerCancel={()=>drag.current=null} onWheel={e=>{
   orbitTo({...camera,distance:Math.min(700,Math.max(180,camera.distance*Math.exp(e.deltaY*.001)))});
 }}>
 {frame?<img draggable={false} src={frame.url} alt="Native MaterialX preview"/>:<span>{busy?'Rendering…':'Preview unavailable'}</span>}{busy&&frame&&<div className="mx-preview-status">Updating…</div>}</div>
 <div className="mx-shapes" aria-label="Preview shape">{['sphere','cube','plane'].map(p=><button key={p} disabled={busy} aria-pressed={primitive===p} onClick={()=>selectPrimitive(p)}>{p[0].toUpperCase()+p.slice(1)}</button>)}</div>
 <details className="mx-preview-settings"><summary>Preview settings</summary><div className="mx-preview-controls">
   <label>Stage <input aria-label="Preview stage" type="checkbox" checked={studioStage}
    disabled={busy||previewMode!=='lit'} onChange={e=>{
     setStudioStage(e.target.checked);const next={...camera,pitch:e.target.checked?Math.max(camera.pitch,5):camera.pitch};
     setCamera(next);void run(false,primitive,next,previewMode,e.target.checked);
    }}/></label>
   <label>Distance <input type="range" min="180" max="700" value={camera.distance} disabled={busy} onChange={e=>setCamera(c=>({...c,distance:Number(e.target.value)}))}/></label>
   <label>Light angle <input type="range" min="-180" max="180" value={camera.lightYaw} disabled={busy} onChange={e=>setCamera(c=>({...c,lightYaw:Number(e.target.value)}))}/></label>
   <button disabled={busy} onClick={()=>void run()}>Apply View</button>
   <button disabled={busy} onClick={()=>{setCamera(initialCamera);void run(false,primitive,initialCamera)}}>Reset Camera</button>
 </div></details></section>{tab==='graph'&&<div className="mx-details-dock" ref={setInspectorHost}/>}</div>
 {tab==='graph'?(definitions?<MxGraphEditor xml={xml} definitions={definitions} textures={textures} disabled={busy}
   onChange={setXml} onError={setError} thumbnail={thumbnail} inspectorHost={inspectorHost} onShowSurface={()=>setTab('surface')}/>:
   <section className="mxg-error" role="status">{catalogError||'Loading MaterialX nodes…'}{catalogError&&
     <button onClick={()=>setCatalogAttempt(value=>value+1)}>Retry</button>}</section>):
 <aside className="te-details mx-details"><div className="te-panel-title">{tab==='surface'?'Standard Surface':'Native document'}<span>{dirty?'Unsaved':'Saved'}</span></div>
 {tab==='xml'?<><p className="te-help">Edit native MaterialX XML. The asset service validates the document and texture IDs before saving. No legacy graph compiler is used.</p><textarea aria-label="MaterialX XML" className="mx-xml" spellCheck={false} value={xml} disabled={busy} onChange={e=>setXml(e.target.value)}/></>:model.values&&model.render?<><section className="mx-field"><h3>Rendering</h3>
  <label className="te-property"><span>Blend Mode</span><select aria-label="Blend Mode" disabled={busy} value={model.render.mode} onChange={e=>changeRendering('mode',e.target.value)}>
   <option value="auto">Automatic ({model.render.automatic})</option><option value="opaque">Opaque</option><option value="masked">Masked</option><option value="translucent">Translucent</option><option value="additive">Additive</option>
  </select></label>
  {model.render.mode==='masked'&&<label className="te-property"><span>Opacity Cutoff</span><input aria-label="Opacity Cutoff" type="number" min="0" max="1" step="0.01" disabled={busy}
   value={model.render.cutoff} onChange={e=>{if(e.target.value)changeRendering('cutoff',e.target.value)}}/></label>}
  <label className="te-property"><span>Two Sided</span><input aria-label="Two Sided" type="checkbox" checked={model.render.twoSided} disabled={busy} onChange={e=>changeRendering('twoSided',e.target.checked)}/></label>
 </section>{fields.map(f=>{const v=model.values![f.name];return <section className="mx-field" key={f.name}><h3>{f.label}</h3>
 {f.type==='float'&&<label className="te-property"><span>Value</span><input aria-label={f.label+' value'} type="number" step="0.01" min="0" max="1" value={v.connected?'':v.value} disabled={busy||!!v.connected} onChange={e=>{if(e.target.value!=='')change(f.name,'value',e.target.value)}}/></label>}
 {f.type==='color3'&&f.name!=='opacity'&&<label className="te-property"><span>Color</span><input aria-label={f.label+' color'} type="color" value={v.connected?'#ffffff':hex(v.value)} disabled={busy||!!v.connected} onChange={e=>change(f.name,'value',[1,3,5].map(i=>toLinear(parseInt(e.target.value.slice(i,i+2),16)/255).toFixed(5)).join(', '))}/></label>}
 {f.name==='opacity'&&<label className="te-property"><span>Coverage</span><input aria-label="Opacity value" type="number" min="0" max="1" step="0.01" disabled={busy||!!v.connected}
  value={v.connected?'':Number((v.value.split(',').reduce((sum,value)=>sum+Number(value),0)/3).toFixed(4))}
  onChange={e=>{if(e.target.value)change(f.name,'value',Array(3).fill(e.target.value).join(', '))}}/></label>}
 {f.map&&<label className="te-property"><span>Texture map</span><select aria-label={f.label+' texture'} disabled={busy} value={v.custom?'__custom':v.texture} onChange={e=>mapChange(f.name,e.target.value)}><option value="">None (constant)</option>{v.custom&&<option value="__custom" disabled>Custom connection: {v.connected}</option>}{v.texture&&!textures.some(t=>t.id===v.texture)&&<option value={v.texture}>Missing texture</option>}{textures.map(t=><option key={t.id} value={t.id}>{t.path} · {t.texture?.format===1?'sRGB':t.texture?.format===2?'Linear':'HDR'}</option>)}</select></label>}
 {v.connected&&<small className="mx-link">Connected: {v.connected}{v.custom?' · custom graph':''}</small>}
 {f.name==='metalness'&&(v.connected||Number(v.value)>0)&&<div className="mx-surface-action">
  {v.connected&&v.connected===model.values?.specular_roughness.connected&&
    <small className="mx-warning">Metallic and Roughness share the same source.</small>}
  <button disabled={busy} onClick={()=>{try {setXml(useNonMetalSurface(xml));setError('');}catch(error){setError(String(error));}}}>
    Set Metallic to 0
  </button>
 </div>}
 {f.name==='normal'&&v.texture&&<label className="te-property"><span>Normal Strength</span><input aria-label="Normal Strength" type="number" min="0" max="4" step="0.1" disabled={busy||v.strengthConnected} value={v.strength} onChange={e=>{if(e.target.value!=='')change(f.name,'strength',e.target.value)}}/></label>}
 {f.map&&v.texture&&['metalness','specular','specular_roughness','normal','opacity'].includes(f.name)&&textures.find(t=>t.id===v.texture)?.texture?.format===1&&<small className="mx-link">Sampled as linear data in this slot.</small>}
 </section>})}</>:<p className="te-error">{model.error}</p>}
 </aside>}</main><footer className={error?'te-error':''}><span role={error?'alert':undefined}>{error||(busy?'Rendering…':dirty?(previewSource===xml?'Previewing unsaved changes':'Preview out of date · Refresh Preview'):'MaterialX document saved')}</span><span className="mx-footer-note">Standard Surface</span></footer></div>
}
const root=createRoot(document.getElementById('root')!);api('get').then(a=>root.render(<Editor initial={a as Init}/>)).catch(e=>root.render(<div className="te-error">{String(e)}</div>));
