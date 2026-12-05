import type {ViewportSettings} from './camera';
export const VIEW_MODES=['lit','unlit','wireframe','normals','depth'] as const;
export type ViewMode=typeof VIEW_MODES[number];
export const MODE_LABELS:Record<ViewMode,string>={lit:'Lit',unlit:'Unlit',wireframe:'Wireframe',normals:'World Normals',depth:'Depth'};
export function normalizeMode(value:unknown):ViewMode{return VIEW_MODES.includes(value as ViewMode)?value as ViewMode:'lit';}
export function loadMode():ViewMode{try{return normalizeMode(localStorage.getItem('stratum.viewport.mode.v1'));}catch{return 'lit';}}
export function saveMode(mode:ViewMode){try{localStorage.setItem('stratum.viewport.mode.v1',normalizeMode(mode));}catch{}}
export const QUALITY_PROFILES={low:{quality:.75,shadowSize:1024,aa:'off'},medium:{quality:1,shadowSize:2048,aa:'fxaa'},high:{quality:1,shadowSize:2048,aa:'msaa4'}} satisfies Record<string,Partial<ViewportSettings>>;
export function displayGrid(showGrid:boolean,gameView:boolean){return showGrid&&!gameView;}
