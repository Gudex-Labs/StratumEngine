export type Vec3=[number,number,number];
export type Camera={target:Vec3;yaw:number;pitch:number;distance:number;orthoHalfHeight:number};
const clamp=(x:number,a:number,b:number)=>Math.max(a,Math.min(b,x));
const add=(a:Vec3,b:Vec3):Vec3=>[a[0]+b[0],a[1]+b[1],a[2]+b[2]];
const mul=(a:Vec3,k:number):Vec3=>[a[0]*k,a[1]*k,a[2]*k];
export const initialCamera=():Camera=>({target:[0,0,58],yaw:Math.atan2(-540,-420),pitch:Math.atan2(247,Math.hypot(420,540)),distance:Math.hypot(420,540,247),orthoHalfHeight:305});
export function basis(c:Camera){
 const {yaw:y,pitch:p}=c;
 const outward:Vec3=[Math.cos(p)*Math.cos(y),Math.cos(p)*Math.sin(y),Math.sin(p)];
 const right:Vec3=[-Math.sin(y),Math.cos(y),0];
 const up:Vec3=[-Math.sin(p)*Math.cos(y),-Math.sin(p)*Math.sin(y),Math.cos(p)];
 return {outward,right,up};
}
export function cameraPacket(c:Camera){return {eye:add(c.target,mul(basis(c).outward,c.distance)),target:c.target,orthoHalfHeight:c.orthoHalfHeight};}
export function orbit(c:Camera,dx:number,dy:number):Camera{return {...c,yaw:(c.yaw-dx*.007)%(Math.PI*2),pitch:clamp(c.pitch+dy*.007,-1.48,1.48)};}
// Free look rotates about the eye, not the distant orbit target.
export function look(c:Camera,dx:number,dy:number):Camera{
 const eye=cameraPacket(c).eye;
 const next=orbit(c,dx,dy);
 const target=add(eye,mul(basis(next).outward,-c.distance));
 // Reject movement outside the bridge's supported world envelope.
 return target.every(v=>Math.abs(v)<=80000)?{...next,target}:c;
}
export function focusCamera(c:Camera,target:Vec3):Camera{
 return target.every(v=>Number.isFinite(v)&&Math.abs(v)<=80000)?{...c,target:[...target]}:c;
}
export function move(c:Camera,delta:Vec3):Camera{return {...c,target:add(c.target,delta).map(x=>clamp(x,-80000,80000)) as Vec3};}
export function pan(c:Camera,dx:number,dy:number,height:number,ortho:boolean,fov=51):Camera{
 const b=basis(c),k=2*(ortho?c.orthoHalfHeight:c.distance*Math.tan(fov*Math.PI/360))/Math.max(1,height);
 return move(c,add(mul(b.right,-dx*k),mul(b.up,dy*k)));
}
export function zoom(c:Camera,delta:number,ortho:boolean):Camera{
 const k=Math.exp(clamp(delta,-1000,1000)*.0015);
 return ortho?{...c,orthoHalfHeight:clamp(c.orthoHalfHeight*k,5,5000)}:{...c,distance:clamp(c.distance*k,20,6000)};
}
export function fly(c:Camera,keys:ReadonlySet<string>,dt:number,speed=1):Camera{
 const b=basis(c),v:Vec3=[0,0,1];
 const sign=(a:string,z:string)=>Number(keys.has(a))-Number(keys.has(z));
 const d=add(add(mul(b.outward,-sign('KeyW','KeyS')),mul(b.right,sign('KeyD','KeyA'))),mul(v,sign('KeyE','KeyQ')));
 const len=Math.hypot(...d);return len?move(c,mul(d,Math.min(.1,Math.max(0,dt))*(keys.has('ShiftLeft')||keys.has('ShiftRight')?1000:300)*speed/len)):c;
}
export function frameSize(w:number,h:number,ratio:number):[number,number]|null{
 if(!Number.isFinite(w)||!Number.isFinite(h)||!Number.isFinite(ratio)||w<16||h<16||ratio<=0)return null;
 const a=w*ratio,b=h*ratio,k=Math.min(1,1280/a,960/b,Math.sqrt(518400/(a*b)));
 const x=Math.floor(a*k),y=Math.floor(b*k);return x>=16&&y>=16?[x,y]:null;
}

export const VIEW_NAMES=['perspective','ortho','top','bottom','front','back','left','right'] as const;
export type View=typeof VIEW_NAMES[number];
export const isAxial=(v:View)=>v!=='perspective'&&v!=='ortho';
// Right-handed, +X forward, +Y left, +Z up. Top/bottom screen up is +X.
export function axisCamera(c:Camera,v:View):Camera{
 const angles:Partial<Record<View,[number,number]>>={top:[Math.PI,Math.PI/2],bottom:[0,-Math.PI/2],front:[Math.PI,0],back:[0,0],left:[Math.PI/2,0],right:[-Math.PI/2,0]};
 const a=angles[v];return a?{...c,yaw:a[0],pitch:a[1]}:c;
}
export function axialFly(c:Camera,keys:ReadonlySet<string>,dt:number,speed=1):Camera{
 const b=basis(c),x=Number(keys.has('KeyD'))-Number(keys.has('KeyA')),y=Number(keys.has('KeyW'))-Number(keys.has('KeyS'));
 const len=Math.hypot(x,y);return len?move(c,mul(add(mul(b.right,x),mul(b.up,y)),Math.min(.1,Math.max(0,dt))*300*speed*(keys.has('ShiftLeft')||keys.has('ShiftRight')?3.333333333:1)/len)):c;
}
export type AntiAliasing='off'|'fxaa'|'msaa2'|'msaa4';
export type ViewportSettings={fov:number;speed:number;quality:number;showGrid:boolean;cap:number;aa:AntiAliasing;exposure:number;previewLighting:boolean;shadowSize:number;sky:boolean};
export const DEFAULT_VIEWPORT:ViewportSettings={fov:51,speed:1,quality:1,showGrid:true,cap:24,aa:"fxaa",exposure:0,previewLighting:true,shadowSize:1024,sky:true};
export function normalizeViewport(raw:unknown):ViewportSettings{
 const r=raw&&typeof raw==='object'?raw as Partial<ViewportSettings>:{};
 const allowed=(value:unknown,values:number[],fallback:number)=>typeof value==='number'&&values.includes(value)?value:fallback;
 return {fov:typeof r.fov==='number'&&Number.isFinite(r.fov)?clamp(r.fov,25,100):51,speed:allowed(r.speed,[.25,.5,1,2,4],1),quality:allowed(r.quality,[.5,.75,1],1),showGrid:typeof r.showGrid==='boolean'?r.showGrid:true,cap:allowed(r.cap,[0,15,24,30,60],24),aa:r.aa&&["off","fxaa","msaa2","msaa4"].includes(r.aa)?r.aa:"fxaa",exposure:typeof r.exposure==="number"&&Number.isFinite(r.exposure)?clamp(r.exposure,-4,4):0,previewLighting:typeof r.previewLighting==="boolean"?r.previewLighting:true,shadowSize:allowed(r.shadowSize,[0,1024,2048],1024),sky:typeof r.sky==="boolean"?r.sky:true};
}
export function loadViewport():ViewportSettings{try{return normalizeViewport(JSON.parse(localStorage.getItem('stratum.viewport.p6')||'null'))}catch{return {...DEFAULT_VIEWPORT}}}
export function saveViewport(s:ViewportSettings){try{localStorage.setItem('stratum.viewport.p6',JSON.stringify(normalizeViewport(s)))}catch{}}

export function scaledFrameSize(w:number,h:number,dpr:number,quality:number):[number,number]|null{
 const base=frameSize(w,h,dpr);if(!base)return null;
 const q=[.5,.75,1].includes(quality)?quality:1;const x=Math.floor(base[0]*q),y=Math.floor(base[1]*q);return x>=16&&y>=16?[x,y]:null;
}
