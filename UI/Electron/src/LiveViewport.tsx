import React,{useEffect,useLayoutEffect,useRef,useState} from 'react';
import {loadViewport,saveViewport,DEFAULT_VIEWPORT,type View,type ViewportSettings,type AntiAliasing} from './camera';
import type {GeometryMode} from './GeometryPanel';
import type {Level} from './WorldPanels';
import {DISPLAY_GRID_STEPS} from './gridSettings';
import {displayGrid,QUALITY_PROFILES,type ViewMode} from './viewportModes';
import {viewportUnavailable} from './viewportLifecycle';

export type EditTool='select'|'translate'|'rotate'|'scale';
type Editing={tool:EditTool;space:'world'|'local';snap:boolean;snapStep:number;rotationStep:number;scaleStep:number;brushMode?:GeometryMode;brushIndex:number};
type Mode=ViewMode;
type Metrics={backend?:string;graphicsApi?:string;fps?:number;submitMs?:number;gpuMs?:number;swapMs?:number;presentationWidth?:number;presentationHeight?:number;framebufferReadBytes?:number;resourceCount?:number;gpuDroppedQueries?:number;lighting?:{shadowSize?:number};version:string;protocol:number;gpu:string;gl:string;draws:number;triangles:number;frames:number;errors:number;storageBytes:number};
type ViewportEvent={kind:'cameraSpeed';value:number}|{kind:'selection';value:number[]}|{kind:'tool';value:EditTool}|{kind:'level'|'dropLevel';value:Level}|{kind:'brush';value:number}|{kind:'command'|'dropError';value:string};
type PipelineInfo={requestedAA:number;activeAA:number;samples:number;exposureEV:number};
type HwndStatus={camera?:{configuration:number;presented:number};stats:Metrics&{presented?:number;width?:number;height?:number;pipeline?:PipelineInfo};events:ViewportEvent[]};
type Props={selection:number[];onNativeEvent:(event:ViewportEvent)=>void;editing:Editing;toolbar?:React.ReactNode;
 gameView:boolean;gridStep:number;onGridStep:(step:number)=>void;showStats:boolean;connected:boolean;mode:Mode;view:View;refresh:number;onStats:(s:Metrics)=>void;
 onOffline:()=>void;onError:(e:unknown)=>void;request:(m:string,p?:unknown)=>Promise<unknown>};

export function LiveViewport(props:Props){
 const holder=useRef<HTMLDivElement>(null);
 const latest=useRef(props);latest.current=props;
 const [options,setOptions]=useState(loadViewport),[settingsOpen,setSettingsOpen]=useState(false);
 const [diagnostics,setDiagnostics]=useState<HwndStatus['stats']|null>(null);
 const [actualPipeline,setActualPipeline]=useState<PipelineInfo|null>(null);
 const [paused,setPaused]=useState(false),[nativeVsync,setNativeVsync]=useState(true),[presented,setPresented]=useState(false);
 const useVsync=useRef(nativeVsync);useVsync.current=nativeVsync;
 const state=useRef({paused,options});state.current={paused,options};
 const scheduleNative=useRef<()=>void>(()=>{});
 const nativeCamera=useRef({reset:0,focus:0});
 function updateOptions(delta:Partial<ViewportSettings>){setOptions(old=>({...old,...delta}));}
 function reset(){nativeCamera.current.reset++;scheduleNative.current();}
 function focus(){nativeCamera.current.focus++;scheduleNative.current();}
 useEffect(()=>saveViewport(options),[options]);
 useEffect(()=>{
  const element=holder.current;
  if(!props.connected||!element){setPresented(false);setDiagnostics(null);setActualPipeline(null);return;}
  let disposed=false,scheduled=0,sending=false,queued=false,polling=false,firstFrame=false,last='',aperture='',firstConfiguration=0,unavailable=false,offline=false;
  const observations={resize:0,mutations:0,measurements:0,updates:0};
  const root=document.documentElement;
  const rect=(e:Element)=>{
   const {left,top,right,bottom}=e.getBoundingClientRect();return {left,top,right,bottom};
  };
  const interrupted=(value:unknown)=>{
   const reason=viewportUnavailable(value);if(!reason)return false;
   unavailable=true;last='';
   if(reason==='offline'&&!offline){offline=true;latest.current.onOffline();}
   return true;
  };
  const send=async()=>{
   scheduled=0;
   if(disposed||unavailable||offline)return;
   if(sending){queued=true;return;}
   ++observations.measurements;
   const p=latest.current,o=state.current.options;
   const fits=element.clientWidth>=16&&element.clientHeight>=16;
   const shown=(e:Element)=>{const r=e.getBoundingClientRect(),style=getComputedStyle(e);return r.width>0&&r.height>0&&style.visibility!=='hidden'&&style.display!=='none';};
   const occlusions=[...document.querySelectorAll('.dropdown,.context-menu,.viewport-settings-pop,.overlay .dialog,.pm-settings')].filter(shown).slice(0,16);
   const modal=[...document.querySelectorAll('.overlay,.pm-settings-overlay')].some(shown);
   const surface={...rect(element),visible:fits&&!document.hidden,occlusions:occlusions.map(rect)};
   const edges=[surface.left,surface.top,surface.right,surface.bottom];
   const hole=edges.join(',');
   if(firstFrame&&surface.visible&&hole!==aperture){
    aperture=hole;
    for(const [i,value] of edges.entries())root.style.setProperty('--hwnd-'+['left','top','right','bottom'][i],value+'px');
    root.classList.add('hwnd-editor');
   }
   const packet={surface,fps:o.cap,vsync:o.cap!==0&&useVsync.current,paused:state.current.paused,renderScale:o.quality,
    mode:p.mode,showGrid:displayGrid(o.showGrid,p.gameView),aa:o.aa,exposure:p.mode==='lit'?o.exposure:0,previewLighting:o.previewLighting,shadowSize:o.shadowSize,sky:o.sky,
     editor:{projection:p.view,selection:p.selection??[],tool:p.editing?.tool??'select',space:p.editing?.space??'world',
      snap:p.editing?.snap?p.editing.snapStep:0,rotationStep:p.editing?.rotationStep??15,scaleStep:p.editing?.scaleStep??10,brushMode:p.editing?.brushMode??'object',brushIndex:Math.max(0,p.editing?.brushIndex??0),
      showStats:p.showStats!==false,gameView:p.gameView,speed:o.speed,focus:null,reset:nativeCamera.current.reset,
      focusRequest:nativeCamera.current.focus,modal,popup:occlusions.length>0,fov:o.fov},
     revision:p.refresh};
   const key=JSON.stringify(packet);if(key===last)return;
   sending=true;
   try{const value=await p.request('hwndConfigure',packet);if(disposed||interrupted(value))return;const ack=value as {configuration:number;suspended:boolean};if(!ack.suspended&&!firstFrame)firstConfiguration=ack.configuration;last=ack.suspended?'':key;++observations.updates;}
   catch(e){if(!disposed)p.onError(e);}
   finally{sending=false;if(queued){queued=false;schedule();}}
  };
  const schedule=()=>{if(!scheduled&&!disposed)scheduled=requestAnimationFrame(()=>void send());};
  scheduleNative.current=schedule;
  const resize=new ResizeObserver(()=>{++observations.resize;schedule();});
  for(let e:HTMLElement|null=element;e;e=e.parentElement)resize.observe(e);
  const topology=new MutationObserver(()=>{++observations.mutations;schedule();});
  topology.observe(document.body,{subtree:true,childList:true,attributes:true,attributeFilter:['style','class','hidden']});
  const recover=()=>{if(disposed||offline||document.hidden)return;last='';schedule();};
  const visible=()=>{if(disposed||offline)return;last='';if(document.hidden)void latest.current.request('hwndSuspend').catch(()=>{});else recover();};
  window.addEventListener('resize',schedule);window.addEventListener('focus',recover);window.addEventListener('pageshow',recover);document.addEventListener('visibilitychange',visible);
  const poll=window.setInterval(()=>{
   if(disposed||offline||polling||document.hidden)return;
   polling=true;
   void latest.current.request('hwndStatus',{observations}).then(value=>{
    if(disposed||interrupted(value))return;
    if(unavailable){unavailable=false;last='';schedule();}
    const {stats,events,camera,suspended}=value as HwndStatus & {suspended?:boolean};
    if(suspended&&!document.hidden&&element.clientWidth>=16&&element.clientHeight>=16)recover();
    for(const event of events){
     if(event.kind==='cameraSpeed'){if([.25,.5,1,2,4].includes(event.value))updateOptions({speed:event.value});continue;}
     if(event.kind==='command'&&(event.value==='dismissPopup'||event.value==='escape'))setSettingsOpen(false);
     latest.current.onNativeEvent?.(event);
    }
    if(!stats.presented||!stats.width||!stats.height)return;
    if(!firstFrame&&(!firstConfiguration||!camera||camera.configuration<firstConfiguration||camera.presented!==stats.presented))return;
    const pipeline=stats.pipeline;
    if(pipeline)setActualPipeline(old=>old&&old.requestedAA===pipeline.requestedAA&&old.activeAA===pipeline.activeAA&&old.samples===pipeline.samples&&old.exposureEV===pipeline.exposureEV?old:pipeline);
    if(!firstFrame){firstFrame=true;setPresented(true);schedule();}
    setDiagnostics(stats);latest.current.onStats(stats);
   }).catch(e=>{if(!disposed)latest.current.onError(e);}).finally(()=>{polling=false;});
  },200);
  schedule();
  const dispose=()=>{if(disposed)return;disposed=true;scheduleNative.current=()=>{};resize.disconnect();topology.disconnect();cancelAnimationFrame(scheduled);clearInterval(poll);
   root.classList.remove('hwnd-editor');
   for(const edge of ['left','top','right','bottom'])root.style.removeProperty('--hwnd-'+edge);
   document.removeEventListener('visibilitychange',visible);window.removeEventListener('resize',schedule);window.removeEventListener('focus',recover);window.removeEventListener('pageshow',recover);window.removeEventListener('pagehide',dispose);};
  window.addEventListener('pagehide',dispose);return dispose;
 },[props.connected]);
 useLayoutEffect(()=>{scheduleNative.current();},[props.gameView,props.mode,props.view,props.refresh,props.selection,props.showStats,props.editing?.tool,props.editing?.space,props.editing?.snap,props.editing?.snapStep,props.editing?.rotationStep,props.editing?.scaleStep,props.editing?.brushMode,props.editing?.brushIndex,options,paused,settingsOpen,nativeVsync]);
return <div className="live-workspace"><div className="live-controls"><div className="viewport-toolgroup"><button className={'tool '+(paused?'active':'')} title={paused?'Resume rendering':'Pause rendering'} aria-label={paused?'Resume rendering':'Pause rendering'} onClick={()=>setPaused(v=>!v)} disabled={!props.connected}><svg viewBox="0 0 20 20" width="15" height="15" fill="currentColor">{paused?<path d="M6 3 17 10 6 17z"/>:<path d="M5 3h3v14H5zm7 0h3v14h-3z"/>}</svg></button><button className="tool" title="Reset camera" aria-label="Reset camera" onClick={reset}><svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="1.7"><path d="M3 4v7h7M3 11a9 9 0 1 1 2 7"/></svg></button><button className="tool" title="Frame selection (F)" aria-label="Frame selection" disabled={!props.selection.length} onClick={focus}><svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="1.7"><path d="M9 3H3v6m12-6h6v6M3 15v6h6m12-6v6h-6M12 8v8m-4-4h8"/></svg></button></div><label className="fps-select" title="Frame rate limit"><select aria-label="Frame rate limit" value={options.cap} onChange={e=>updateOptions({cap:Number(e.target.value)})}><option value={15}>15 FPS</option><option value={24}>24 FPS</option><option value={30}>30 FPS</option><option value={60}>60 FPS</option><option value={0}>Unlimited</option></select></label><label className="fps-select" title="Camera speed (RMB + Wheel)"><select aria-label="Quick camera speed" value={options.speed} onChange={e=>updateOptions({speed:Number(e.target.value)})}>{[.25,.5,1,2,4].map(v=><option key={v} value={v}>{v}×</option>)}</select></label><button className={'tool '+(options.showGrid&&!props.gameView?'active':'')} title="Show scene grid" aria-label="Toggle scene grid" aria-pressed={options.showGrid&&!props.gameView} disabled={props.gameView} onClick={()=>updateOptions({showGrid:!options.showGrid})}><svg viewBox="0 0 24 24" width="16" height="16" fill="none" stroke="currentColor" strokeWidth="1.5"><path d="M3 3h18v18H3zM3 9h18M3 15h18M9 3v18M15 3v18"/></svg></button><div className="viewport-settings"><button className={'tool '+(settingsOpen?'active':'')} aria-label="Viewport settings" title="Viewport settings" aria-expanded={settingsOpen} onClick={()=>setSettingsOpen(v=>!v)}><svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="1.7"><path d="M4 6h16M4 12h16M4 18h16M8 3v6m8 0v6m-6 0v6"/></svg></button>{settingsOpen&&<div className="viewport-settings-pop" onKeyDown={e=>{if(e.key==='Escape'){e.stopPropagation();setSettingsOpen(false)}}}><strong>Viewport Settings</strong><label>Quality preset<select aria-label="Quality preset" value="" onChange={e=>{const p=QUALITY_PROFILES[e.target.value as keyof typeof QUALITY_PROFILES];if(p)updateOptions(p)}}><option value="" disabled>Choose preset</option><option value="low">Low</option><option value="medium">Medium</option><option value="high">High</option></select></label><label title="Hold RMB and scroll to change fly speed">Camera speed<select aria-label="Camera speed" value={options.speed} onChange={e=>updateOptions({speed:Number(e.target.value)})}>{[.25,.5,1,2,4].map(v=><option key={v} value={v}>{v}×</option>)}</select></label><label>Field of view <span>{options.fov}°</span><input aria-label="Field of view" type="range" min="25" max="100" value={options.fov} onChange={e=>updateOptions({fov:Number(e.target.value)})}/></label><label>Render scale<select aria-label="Render scale" value={options.quality} onChange={e=>updateOptions({quality:Number(e.target.value)})}>{[.5,.75,1].map(v=><option key={v} value={v}>{v*100}%</option>)}</select></label><label>Anti-aliasing<select aria-label="Anti-aliasing" value={options.aa} onChange={e=>updateOptions({aa:e.target.value as AntiAliasing})}><option value="off">Off</option><option value="fxaa">FXAA</option><option value="msaa2">MSAA 2×</option><option value="msaa4">MSAA 4×</option></select></label><small>{actualPipeline?`Active: ${actualPipeline.activeAA===4?'MSAA 4×':actualPipeline.activeAA===2?'MSAA 2×':actualPipeline.activeAA===1?'FXAA':'Off'}${actualPipeline.requestedAA!==actualPipeline.activeAA?' (GPU / memory fallback)':''}`:'Waiting for renderer diagnostics'}</small><label>Exposure <span>{options.exposure.toFixed(1)} EV</span><input aria-label="Exposure" type="range" min="-4" max="4" step="0.5" value={options.exposure} onChange={e=>updateOptions({exposure:Number(e.target.value)})}/></label><label>Preview lighting<input type="checkbox" aria-label="Preview lighting" checked={options.previewLighting} onChange={e=>updateOptions({previewLighting:e.target.checked})}/></label><label>Shadows<select aria-label="Shadow quality" value={options.shadowSize} disabled={!options.previewLighting} onChange={e=>updateOptions({shadowSize:Number(e.target.value)})}><option value={0}>Off</option><option value={1024}>1024 · CSM / PCF</option><option value={2048}>2048 · CSM / PCF</option></select></label><label>Procedural sky<input type="checkbox" aria-label="Procedural sky" disabled={!options.previewLighting} checked={options.sky} onChange={e=>updateOptions({sky:e.target.checked})}/></label><label>VSync<input type="checkbox" aria-label="VSync" checked={nativeVsync} onChange={e=>setNativeVsync(e.target.checked)}/></label><label>Display grid minimum<select aria-label="Display grid minimum (cm)" value={props.gridStep} disabled={!props.connected} onChange={e=>props.onGridStep(Number(e.target.value))}>{DISPLAY_GRID_STEPS.map(step=><option key={step} value={step}>{step} cm</option>)}</select></label><small>Automatically coarsens with distance. Independent of translation snapping.</small><label>Show scene grid<input aria-label="Show scene grid" type="checkbox" checked={options.showGrid} onChange={e=>updateOptions({showGrid:e.target.checked})}/></label><small>100% uses the native drawable size, up to the UHD pixel budget. FOV applies to Perspective.</small><strong>Renderer diagnostics</strong><dl className="viewport-diagnostics">{Object.entries({Backend:diagnostics?.backend??'N/A',Renderer:diagnostics?.graphicsApi??'N/A',GPU:diagnostics?.gpu??'N/A',Frame:diagnostics?.width&&diagnostics.height?`${diagnostics.width} × ${diagnostics.height}`:'N/A',Presentation:diagnostics?.presentationWidth&&diagnostics.presentationHeight?`${diagnostics.presentationWidth} × ${diagnostics.presentationHeight}`:'N/A',FPS:diagnostics?.fps??'N/A','CPU submit':diagnostics?.submitMs===undefined?'N/A':`${diagnostics.submitMs.toFixed(2)} ms`,'GPU time':diagnostics?.gpuMs===undefined?'N/A':`${diagnostics.gpuMs.toFixed(2)} ms`,Draws:diagnostics?.draws??'N/A',Triangles:diagnostics?.triangles??'N/A','GPU storage (bytes)':diagnostics?.storageBytes??'N/A','Shadow map':diagnostics?.lighting?.shadowSize??'N/A','Framebuffer read (bytes)':diagnostics?.framebufferReadBytes??'N/A','Dropped frames':'N/A','Dropped GPU queries':diagnostics?.gpuDroppedQueries??'N/A','GPU resource count':diagnostics?.resourceCount??'N/A'}).map(([label,value])=><React.Fragment key={label}><dt>{label}</dt><dd>{value}</dd></React.Fragment>)}</dl><button className="tool" onClick={()=>setOptions({...DEFAULT_VIEWPORT})}>Reset viewport settings</button><button className="tool" onClick={()=>setSettingsOpen(false)}>Done</button></div>}</div>{props.toolbar}</div><div className="viewport live-viewport" ref={holder} tabIndex={0} onKeyDown={e=>{if(e.repeat||e.ctrlKey||e.altKey||e.metaKey||settingsOpen)return;if(e.code==='KeyG'){e.preventDefault();props.onNativeEvent({kind:'command',value:'gameView'});}}} aria-label="Native graphics viewport">{(!props.connected||!presented)&&<div className="live-empty">{props.connected?'Waiting for native viewport…':'Native bridge offline'}</div>}</div></div>
}
