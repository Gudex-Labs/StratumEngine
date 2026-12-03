export type Layout={right:number;height:number;outliner:number;scale:number;bottom:'content'|'log'|'none';list:boolean};
export const DEFAULT_LAYOUT:Layout={right:35,height:27,outliner:32,scale:1,bottom:'content',list:false};
const KEY='stratum.workspace.e3';
const bounds={right:[27,48],height:[21,46],outliner:[22,53]} as const;
export function clampLayout(field:keyof typeof bounds,n:number):number{const [min,max]=bounds[field];return Number.isFinite(n)?Math.max(min,Math.min(max,n)):DEFAULT_LAYOUT[field]}
export function normalizeLayout(raw:unknown):Layout{const d=raw&&typeof raw==='object'?raw as Partial<Layout>:{};return {right:clampLayout('right',Number.isFinite(d.right)?d.right!:DEFAULT_LAYOUT.right),height:clampLayout('height',Number.isFinite(d.height)?d.height!:DEFAULT_LAYOUT.height),outliner:clampLayout('outliner',Number.isFinite(d.outliner)?d.outliner!:DEFAULT_LAYOUT.outliner),scale:[1,1.15,1.25,1.4].includes(d.scale??0)?d.scale!:1,bottom:d.bottom==='log'||d.bottom==='none'?d.bottom:'content',list:d.list===true};}
export function loadWorkspace():Layout{try{return normalizeLayout(JSON.parse(localStorage.getItem(KEY)||'null'))}catch{return {...DEFAULT_LAYOUT}}}
export function saveWorkspace(layout:Layout){try{localStorage.setItem(KEY,JSON.stringify(normalizeLayout(layout)))}catch{/* storage unavailable: workspace remains usable */}}
