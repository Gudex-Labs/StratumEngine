export const DISPLAY_GRID_STEPS=[1,5,10,25,50,100,250,500,1000,2500,5000] as const;
export const TRANSLATION_SNAP_STEPS=[1,5,10,25,50,100,250,500,1000] as const;
export const ROTATION_SNAP_STEPS=[1,5,10,15,30,45,90] as const;
export const SCALE_SNAP_STEPS=[1,5,10,25,50,100] as const;
export type GridSettings={displayStep:number;snapStep:number;rotationStep:number;scaleStep:number;snap:boolean};
export const DEFAULT_GRID:GridSettings={displayStep:1,snapStep:50,rotationStep:15,scaleStep:10,snap:false};
export function normalizeGrid(raw:unknown):GridSettings{
 const r=raw&&typeof raw==='object'?raw as Partial<GridSettings>:{};
 const allowed=(value:unknown,steps:readonly number[],fallback:number)=>typeof value==='number'&&steps.includes(value)?value:fallback;
 return {displayStep:allowed(r.displayStep,DISPLAY_GRID_STEPS,DEFAULT_GRID.displayStep),snapStep:allowed(r.snapStep,TRANSLATION_SNAP_STEPS,DEFAULT_GRID.snapStep),rotationStep:allowed(r.rotationStep,ROTATION_SNAP_STEPS,DEFAULT_GRID.rotationStep),scaleStep:allowed(r.scaleStep,SCALE_SNAP_STEPS,DEFAULT_GRID.scaleStep),snap:typeof r.snap==='boolean'?r.snap:false};
}
const key='stratum.grid.v1';
export function loadGridSettings():GridSettings{try{return normalizeGrid(JSON.parse(localStorage.getItem(key)||'null'))}catch{return {...DEFAULT_GRID}}}
export function saveGridSettings(value:GridSettings):void{try{localStorage.setItem(key,JSON.stringify(normalizeGrid(value)))}catch{/* optional preferences */}}
