import React,{useEffect,useLayoutEffect,useRef,useState} from 'react';
import {initialCamera,cameraPacket,basis,orbit,look,focusCamera,pan,zoom,fly,scaledFrameSize,axisCamera,isAxial,axialFly,loadViewport,saveViewport,DEFAULT_VIEWPORT,type View,type ViewportSettings,type Camera,type Vec3} from './camera';
import type {GeometryMode} from './GeometryPanel';
import type {Level} from './WorldPanels';
export type EditTool='select'|'translate'|'rotate'|'scale';
type Pixel=[number,number];
type BrushOutline={width:number;height:number;edges:[Pixel,Pixel][];selected:Pixel[]};
type GizmoAxis={axis:number;from:Pixel;to:Pixel;ring:Pixel[]};
type GizmoLayout={width:number;height:number;axes:GizmoAxis[]};
type Editing={entity?:number;revision:number;tool:EditTool;space:'world'|'local';snap:boolean;snapStep:number;brushMode?:GeometryMode;brushIndex:number;onBrushIndex:(index:number)=>void;
 call:(action:string,args?:unknown)=>Promise<unknown>;setTool:(tool:EditTool)=>void;
 select:(id:number,add:boolean)=>void;commit:(state:Level)=>void};
type Mode='lit'|'unlit'|'wireframe';
type Metrics={version:string;protocol:number;gpu:string;gl:string;draws:number;triangles:number;frames:number;errors:number;storageBytes:number;submitMs?:number;readbackMs?:number};
type Frame={width:number;height:number;rgba:Uint8Array;stats:Metrics;nativeRoundTripMs:number};
type Props={onDropAsset?:(id:string,drop:unknown)=>void;editing?:Editing;toolbar?:React.ReactNode;showStats?:boolean;connected:boolean;mode:Mode;view:View;refresh:number;focus?:Vec3;onStats:(s:Metrics)=>void;onError:(e:unknown)=>void;request:(m:string,p?:unknown)=>Promise<unknown>};
const movement=new Set(['KeyW','KeyA','KeyS','KeyD','KeyQ','KeyE','ShiftLeft','ShiftRight']);
export function LiveViewport(props:Props){
 const holder=useRef<HTMLDivElement>(null),canvas=useRef<HTMLCanvasElement>(null),camera=useRef<Camera>(initialCamera()),keys=useRef(new Set<string>()),drag=useRef<{id:number;kind:'look'|'orbit'|'pan';x:number;y:number}|null>(null);
 const latest=useRef(props);latest.current=props;
 const [overlay,setOverlay]=useState<GizmoLayout|null>(null),[activeAxis,setActiveAxis]=useState(-1);
 const outlineKey=useRef('');
 const [outline,setOutline]=useState<BrushOutline|null>(null);
 const frameView=useRef<{width:number;height:number;camera:ReturnType<typeof cameraPacket>;ortho:boolean;viewport:{up:Vec3;fov:number;showGrid:boolean}}|null>(null);
 const gizmoKey=useRef('');
 type Drag={id:number;start:Pixel;delta:Pixel;sent:Pixel;ready:Promise<unknown>;work:Promise<void>|null;ending:boolean;dirty:boolean};
 const gizmo=useRef<Drag|null>(null);
 function pixel(clientX:number,clientY:number):Pixel|null{
  const rect=holder.current?.getBoundingClientRect(),frame=frameView.current;
  if(!rect||!frame||!rect.width||!rect.height)return null;
  return [(clientX-rect.left)*frame.width/rect.width,(clientY-rect.top)*frame.height/rect.height];
 }
 function pumpGizmo(d:Drag){
  if(d.work||d.ending||!d.dirty)return;
  const edit=latest.current.editing;if(!edit)return;
  d.dirty=false;
  const delta=d.delta;
  d.work=d.ready.then(async()=>{await edit.call('gizmoUpdate',{delta});d.sent=delta;dirty.current=true;})
   .catch(error=>latest.current.onError(error)).finally(()=>{d.work=null;pumpGizmo(d)});
 }
 function endGizmo(cancel:boolean){
  const d=gizmo.current,edit=latest.current.editing;
  if(!d||d.ending||!edit)return;
  d.ending=true;
  if(holder.current?.hasPointerCapture(d.id))holder.current.releasePointerCapture(d.id);
  void (async()=>{
   try{
    await d.ready;await d.work;
    if(!cancel&&d.delta!==d.sent)await edit.call('gizmoUpdate',{delta:d.delta});
    const state=await edit.call(cancel?'gizmoCancel':'gizmoCommit') as Level;
    latest.current.editing?.commit(state);
   }catch(error){
    latest.current.onError(error);
    try{const state=await edit.call('gizmoCancel') as Level;latest.current.editing?.commit(state)}catch{}
   }finally{gizmo.current=null;setActiveAxis(-1);gizmoKey.current='';dirty.current=true;}
  })();
 }
 function startGizmo(e:React.PointerEvent,axis:number){
  const edit=props.editing,frame=frameView.current,at=pixel(e.clientX,e.clientY);
  if(!edit?.entity||!frame||!at||e.button!==0||e.altKey||gizmo.current)return;
  e.preventDefault();e.stopPropagation();holder.current?.focus();
  holder.current?.setPointerCapture(e.pointerId);
  const snap=edit.snap?(edit.tool==='rotate'?15:edit.tool==='scale'?.1:edit.snapStep):0;
  const zero:Pixel=[0,0];
  const ready=edit.call('gizmoBegin',{id:edit.entity,axis,tool:edit.tool,space:edit.space,view:frame,start:at,snap});
  gizmo.current={id:e.pointerId,start:at,delta:zero,sent:zero,ready,work:null,ending:false,dirty:false};
  void ready.catch(error=>{props.onError(error);endGizmo(true)});
  setActiveAxis(axis);
 }
 const [orientation,setOrientation]=useState(()=>basis(initialCamera()));
 const [options,setOptions]=useState(loadViewport),[settingsOpen,setSettingsOpen]=useState(false);
 const [paused,setPaused]=useState(false),[report,setReport]=useState({fps:0,width:0,height:0,ms:0,timing:''}),[failed,setFailed]=useState(false);
 const state=useRef({paused,cap:options.cap,failed,options});state.current={paused,cap:options.cap,failed,options};
 const perspective=useRef<Camera>(initialCamera()),previousView=useRef<View>('perspective');
 function updateOptions(delta:Partial<ViewportSettings>){setOptions(old=>({...old,...delta}));}
 useEffect(()=>{saveViewport(options);dirty.current=true;},[options]);
 useLayoutEffect(()=>{const before=previousView.current;if(before===props.view)return;
   if(before==='perspective')perspective.current=camera.current;
   if(props.view==='perspective')camera.current=perspective.current;
   else if(isAxial(props.view))camera.current=axisCamera(camera.current,props.view);
   else if(isAxial(before))camera.current={...camera.current,yaw:perspective.current.yaw,pitch:perspective.current.pitch};
   previousView.current=props.view;clearInput();dirty.current=true;
 },[props.view]);
 const dirty=useRef(true),pending=useRef(false),ready=useRef(false);
 useEffect(()=>{gizmoKey.current="";dirty.current=true;if(!props.editing?.entity||props.editing.tool==="select")setOverlay(null)},[props.editing?.entity,props.editing?.tool,props.editing?.space,props.editing?.revision]);
 function clearInput(){
  endGizmo(true);
  keys.current.clear();
  const active=drag.current;
  drag.current=null;
  if(active&&holder.current?.hasPointerCapture(active.id))holder.current.releasePointerCapture(active.id);
 }
 useEffect(()=>{
  outlineKey.current='';dirty.current=true;
  if(!props.editing?.brushMode||props.editing.brushMode==='object')setOutline(null);
 },[props.editing?.brushMode,props.editing?.brushIndex,props.editing?.entity,props.editing?.revision]);
 const displayedAngles=useRef<{yaw:number;pitch:number}|null>(null);
 useEffect(()=>{dirty.current=true;setFailed(false)},[props.refresh,props.mode,props.view,props.connected]);
 useEffect(()=>{if(!props.connected){ready.current=false;displayedAngles.current=null;setReport({fps:0,width:0,height:0,ms:0,timing:''});return;}let cancelled=false,timer=0,last=performance.now(),lastFrame=0,lastStats=0,windowStart=last,frames=0,lastMs=0;
  const loop=async()=>{
   if(cancelled)return;
   const now=performance.now(),dt=(now-last)/1000;last=now;
   if(keys.current.size&&!document.hidden){camera.current=isAxial(latest.current.view)?axialFly(camera.current,keys.current,dt,state.current.options.speed):fly(camera.current,keys.current,dt,state.current.options.speed);dirty.current=true;}
   const el=holder.current,c=canvas.current;const dims=el?scaledFrameSize(el.clientWidth,el.clientHeight,window.devicePixelRatio||1,state.current.options.quality):null;
   const active=!document.hidden&&!state.current.failed&&(!state.current.paused||dirty.current);
   if(active&&dims&&c&&!pending.current&&now-lastFrame>=1000/state.current.cap){
    pending.current=true;dirty.current=false;lastFrame=now;
    try{
     const p=latest.current;const renderedCamera=camera.current;
     const view={ortho:p.view!=='perspective',width:dims[0],height:dims[1],camera:cameraPacket(renderedCamera),viewport:{up:basis(renderedCamera).up,fov:state.current.options.fov,showGrid:state.current.options.showGrid}};
     const f=await p.request('frame',{mode:p.mode,...view}) as Frame;
     if(cancelled)return;
     if(f.width!==dims[0]||f.height!==dims[1]||!(f.rgba instanceof Uint8Array)||f.rgba.byteLength!==f.width*f.height*4)throw new Error('Invalid live frame');
     if(c.width!==f.width)c.width=f.width;if(c.height!==f.height)c.height=f.height;
     const context=c.getContext('2d',{alpha:false});if(!context)throw new Error('Canvas2D unavailable');
     const writeStart=performance.now();
     context.putImageData(new ImageData(new Uint8ClampedArray(f.rgba),f.width,f.height),0,0);
     const writeMs=performance.now()-writeStart;
     frameView.current=view;
     const edit=latest.current.editing;
     if(edit?.entity&&edit.brushMode&&edit.brushMode!=='object'){
      const key=JSON.stringify([edit.entity,edit.brushMode,edit.brushIndex,edit.revision,view]);
      if(key!==outlineKey.current){
       outlineKey.current=key;
       void edit.call('brushOutline',{id:edit.entity,mode:edit.brushMode,index:edit.brushIndex,view})
        .then(value=>{if(!cancelled&&outlineKey.current===key)setOutline(value as BrushOutline)})
        .catch(()=>{if(!cancelled&&outlineKey.current===key)setOutline(null)});
      }
     }
     if(edit?.entity&&edit.tool!=='select'&&!gizmo.current){
      const key=JSON.stringify([edit.entity,edit.tool,edit.space,edit.revision,view]);
      if(key!==gizmoKey.current){
       gizmoKey.current=key;
       void edit.call('gizmo',{id:edit.entity,tool:edit.tool,space:edit.space,view})
        .then(value=>{if(!cancelled&&gizmoKey.current===key)setOverlay(value as GizmoLayout)})
        .catch(()=>{if(!cancelled&&gizmoKey.current===key)setOverlay(null)});
      }
     }
     const timing=`Submit ${(f.stats.submitMs??0).toFixed(2)} ms · Readback ${(f.stats.readbackMs??0).toFixed(2)} ms · Native IPC round trip ${f.nativeRoundTripMs.toFixed(2)} ms · Canvas write ${writeMs.toFixed(2)} ms`;
     if(!displayedAngles.current||displayedAngles.current.yaw!==renderedCamera.yaw||displayedAngles.current.pitch!==renderedCamera.pitch){displayedAngles.current={yaw:renderedCamera.yaw,pitch:renderedCamera.pitch};setOrientation(basis(renderedCamera));}const first=!ready.current;ready.current=true;frames++;lastMs=performance.now()-now;
     const done=performance.now();if(done-lastStats>=500||first){latest.current.onStats(f.stats);lastStats=done;}
     if(done-windowStart>=500||first||state.current.paused){setReport({fps:done-windowStart>=500?Math.round(frames*1000/Math.max(1,done-windowStart)):0,width:f.width,height:f.height,ms:Math.round(lastMs),timing});windowStart=done;frames=0;}
    }catch(e){if(!cancelled){setFailed(true);state.current.failed=true;latest.current.onError(e);}}
    finally{pending.current=false;}
   }
   if(!cancelled){const delay=document.hidden?200:state.current.failed?100:state.current.paused&&!dirty.current?40:Math.max(1,Math.min(8,1000/state.current.cap-(performance.now()-lastFrame)));timer=window.setTimeout(()=>void loop(),delay);}
  };
  const resize=new ResizeObserver(()=>{dirty.current=true});if(holder.current)resize.observe(holder.current);
  const clear=clearInput;const visibility=()=>{clear();dirty.current=true;};
  window.addEventListener('blur',clear);document.addEventListener('visibilitychange',visibility);
  void loop();return()=>{cancelled=true;clearTimeout(timer);resize.disconnect();clear();window.removeEventListener('blur',clear);document.removeEventListener('visibilitychange',visibility);};
 },[props.connected]);
 useEffect(()=>{const el=holder.current;if(!el)return;const wheel=(e:WheelEvent)=>{if(!latest.current.connected)return;e.preventDefault();camera.current=zoom(camera.current,e.deltaY*(e.deltaMode===1?16:e.deltaMode===2?el.clientHeight:1),latest.current.view!=='perspective');dirty.current=true;};el.addEventListener('wheel',wheel,{passive:false});return()=>el.removeEventListener('wheel',wheel)},[]);
 function reset(){camera.current=axisCamera(initialCamera(),props.view);dirty.current=true;setFailed(false);}
 function keyDown(e:React.KeyboardEvent<HTMLDivElement>){
  if(e.code==='Escape'&&gizmo.current){e.stopPropagation();endGizmo(true);return;}
  if(e.ctrlKey||e.metaKey||e.altKey)return;
  if(e.code==='KeyF'&&props.focus){e.preventDefault();camera.current=focusCamera(camera.current,props.focus);dirty.current=true;return;}
  if(drag.current||!props.editing){
   if(movement.has(e.code)){e.preventDefault();keys.current.add(e.code)}
   else if(e.code==='KeyR'&&!props.editing){e.preventDefault();reset();}
   return;
  }
  const keyboard:Record<string,EditTool>={KeyQ:'select',KeyW:'translate',KeyE:'rotate',KeyR:'scale'};
  if(keyboard[e.code]&&!gizmo.current){e.preventDefault();props.editing.setTool(keyboard[e.code]);}
 } return <div className="live-workspace"><div className="live-controls"><div className="viewport-toolgroup"><button className={'tool '+(paused?'active':'')} title={paused?'Resume rendering':'Pause rendering'} aria-label={paused?'Resume rendering':'Pause rendering'} onClick={()=>{setPaused(v=>!v);dirty.current=true}} disabled={!props.connected}><svg viewBox="0 0 20 20" width="15" height="15" fill="currentColor">{paused?<path d="M6 3 17 10 6 17z"/>:<path d="M5 3h3v14H5zm7 0h3v14h-3z"/>}</svg></button><button className="tool" title="Reset camera" aria-label="Reset camera" onClick={reset}><svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="1.7"><path d="M3 4v7h7M3 11a9 9 0 1 1 2 7"/></svg></button><button className="tool" title="Focus selected object (F)" aria-label="Focus selected object" disabled={!props.focus} onClick={()=>{if(props.focus){camera.current=focusCamera(camera.current,props.focus);dirty.current=true;}}}><svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="1.7"><path d="M9 3H3v6m12-6h6v6M3 15v6h6m12-6v6h-6M12 8v8m-4-4h8"/></svg></button></div><label className="fps-select" title="Frame rate limit"><select aria-label="Frame rate limit" value={options.cap} onChange={e=>updateOptions({cap:Number(e.target.value)})}><option value={15}>15 FPS</option><option value={24}>24 FPS</option><option value={30}>30 FPS</option><option value={60}>60 FPS</option></select></label><div className="viewport-settings"><button className={'tool '+(settingsOpen?'active':'')} aria-label="Viewport settings" title="Viewport settings" aria-expanded={settingsOpen} onClick={()=>setSettingsOpen(v=>!v)}><svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="1.7"><path d="M4 6h16M4 12h16M4 18h16M8 3v6m8 0v6m-6 0v6"/></svg></button>{settingsOpen&&<div className="viewport-settings-pop" onKeyDown={e=>{if(e.key==='Escape'){e.stopPropagation();setSettingsOpen(false)}}}><strong>Viewport Settings</strong><label>Camera speed<select aria-label="Camera speed" value={options.speed} onChange={e=>updateOptions({speed:Number(e.target.value)})}>{[.25,.5,1,2,4].map(v=><option key={v} value={v}>{v}×</option>)}</select></label><label>Field of view <span>{options.fov}°</span><input aria-label="Field of view" type="range" min="25" max="100" value={options.fov} onChange={e=>updateOptions({fov:Number(e.target.value)})}/></label><label>Render scale<select aria-label="Render scale" value={options.quality} onChange={e=>updateOptions({quality:Number(e.target.value)})}>{[.5,.75,1].map(v=><option key={v} value={v}>{v*100}%</option>)}</select></label><label>Show scene grid<input aria-label="Show scene grid" type="checkbox" checked={options.showGrid} onChange={e=>updateOptions({showGrid:e.target.checked})}/></label><small>Render scale is limited by the native pixel budget. FOV applies to Perspective.</small><button className="tool" onClick={()=>setOptions({...DEFAULT_VIEWPORT})}>Reset viewport settings</button><button className="tool" onClick={()=>setSettingsOpen(false)}>Done</button></div>}</div>{props.toolbar}</div><div className="viewport live-viewport" ref={holder} tabIndex={0} aria-label="Native OpenGL viewport"
 onDragOver={e=>{if(props.onDropAsset&&e.dataTransfer.types.includes('application/x-stratum-primitive'))e.preventDefault()}}
 onDrop={e=>{const id=e.dataTransfer.getData('application/x-stratum-primitive'),at=pixel(e.clientX,e.clientY);
  if(id&&at&&frameView.current&&props.onDropAsset){e.preventDefault();props.onDropAsset(id,{pixel:at,view:frameView.current});}}}
 onContextMenu={e=>e.preventDefault()} onBlur={clearInput} onKeyDown={keyDown} onKeyUp={e=>keys.current.delete(e.code)} onPointerDown={e=>{setSettingsOpen(false);e.currentTarget.focus();const kind=isAxial(props.view)?(e.button===1||e.button===2||e.button===0&&e.altKey?'pan':null):e.button===2?'look':e.button===1?'pan':e.button===0&&e.altKey?'orbit':null;if(!kind&&e.button===0&&!e.altKey&&props.editing&&frameView.current){
 const at=pixel(e.clientX,e.clientY),edit=props.editing;
 const add=e.ctrlKey||e.shiftKey||e.metaKey,view=frameView.current;
 if(at)void (async()=>{
  if(edit.entity&&edit.brushMode&&edit.brushMode!=='object'){
   const index=await edit.call('brushPick',{id:edit.entity,mode:edit.brushMode,pixel:at,view});
   if(typeof index==='number'){edit.onBrushIndex(index);return;}
  }
  const id=await edit.call('pick',{pixel:at,view});
  edit.select(id as number,add);
 })().catch(props.onError);
}
if(!kind||drag.current||gizmo.current)return;e.preventDefault();e.currentTarget.setPointerCapture(e.pointerId);drag.current={id:e.pointerId,kind,x:e.clientX,y:e.clientY};}} onPointerMove={e=>{
 const g=gizmo.current;
 if(g?.id===e.pointerId&&!g.ending){const next=pixel(e.clientX,e.clientY);if(next){g.delta=[next[0]-g.start[0],next[1]-g.start[1]];g.dirty=true;pumpGizmo(g)}return;}
 const d=drag.current;if(!d||d.id!==e.pointerId)return;const dx=e.clientX-d.x,dy=e.clientY-d.y;d.x=e.clientX;d.y=e.clientY;camera.current=d.kind==='look'?look(camera.current,dx,dy):d.kind==='orbit'?orbit(camera.current,dx,dy):pan(camera.current,dx,dy,e.currentTarget.clientHeight,props.view!=='perspective',options.fov);dirty.current=true;}} onPointerUp={e=>{if(gizmo.current?.id===e.pointerId)endGizmo(false);if(drag.current?.id===e.pointerId){drag.current=null;keys.current.clear()}}} onPointerCancel={e=>{if(gizmo.current?.id===e.pointerId||drag.current?.id===e.pointerId)clearInput()}} onLostPointerCapture={e=>{if(gizmo.current?.id===e.pointerId&&!gizmo.current.ending||drag.current?.id===e.pointerId)clearInput()}}>
 <canvas ref={canvas} aria-label="Rendered native scene" style={{visibility:props.connected?'visible':'hidden'}}/>{(!props.connected||!report.width)&&<div className="live-empty">{props.connected?'Waiting for native frame…':'Native bridge offline'}</div>}
 {outline&&props.editing?.brushMode&&props.editing.brushMode!=='object'&&<svg className="brush-outline"
  viewBox={'0 0 '+outline.width+' '+outline.height} preserveAspectRatio="none" aria-label="Brush element selection">
  {outline.edges.map(([a,b],i)=><line key={i} x1={a[0]} y1={a[1]} x2={b[0]} y2={b[1]} stroke="#f0ac69" strokeOpacity=".65" strokeDasharray="5 3"/>)}
  {outline.selected.length===1&&<circle cx={outline.selected[0][0]} cy={outline.selected[0][1]} r="5" fill="#ffb65e" stroke="#fff"/>}
  {outline.selected.length>=2&&<polygon points={outline.selected.map(p=>p.join(',')).join(' ')}
   fill={outline.selected.length>2?'#ffa64f55':'none'} stroke="#ffc37c" strokeWidth="2"/>}
 </svg>}
 {overlay&&props.editing?.entity&&props.editing.tool!=='select'&&<svg className="gizmo-layer"
  viewBox={'0 0 '+overlay.width+' '+overlay.height} preserveAspectRatio="none" aria-label="Transform gizmo">
  {overlay.axes.map(axis=>{
   const color=['#e67465','#93c974','#6eaff2'][axis.axis],points=(axis.ring.length?axis.ring:[axis.from,axis.to]).map(p=>p.join(',')).join(' ');
   return <g key={axis.axis} onPointerDown={e=>startGizmo(e,axis.axis)}>
    <polyline points={points} stroke="transparent" strokeWidth={14} fill="none" className="gizmo-hit"/>
    <polyline points={points} stroke={activeAxis===axis.axis?'#fff':color} strokeWidth={2.3} fill="none" pointerEvents="none"/>
    {!axis.ring.length&&<><circle cx={axis.to[0]} cy={axis.to[1]} r={6} fill={color} className="gizmo-hit"/>
     <text x={axis.to[0]+7} y={axis.to[1]-6} fill={color} fontSize={11} pointerEvents="none">{'XYZ'[axis.axis]}</text></>}
   </g>;
  })}
 </svg>}
 <svg className="orientation" viewBox="0 0 74 74" aria-hidden="true">{(['X','Y','Z'] as const).map((axis,i)=>{const x=36+orientation.right[i]*24,y=36-orientation.up[i]*24,color=['#e67465','#93c974','#6eaff2'][i];return <g key={axis} stroke={color} fill={color}><line x1="36" y1="36" x2={x} y2={y} strokeWidth="2"/><circle cx={x} cy={y} r="2.3"/><text x={x+(x>=36?5:-5)} y={y+(y>=36?12:-5)} textAnchor="middle" stroke="none" fontSize="10">{axis}</text></g>})}<circle cx="36" cy="36" r="2" fill="#ddd"/></svg>
 {props.showStats!==false&&<div className="viewportnote" title={report.timing}><span className={props.connected&&!failed?'dot online':'dot'}/>{failed?'Frame error':!props.connected?'Offline':`${paused?'Paused':`${report.fps} FPS`} · ${report.width} × ${report.height} · ${report.ms} ms · Native GL`}</div>}</div></div>
}
