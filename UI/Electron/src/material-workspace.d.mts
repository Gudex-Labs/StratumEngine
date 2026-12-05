export interface MaterialWorkspace {showPreview:boolean;showDetails:boolean;showPalette:boolean;showStats:boolean;leftWidth:number;rightWidth:number;previewHeight:number;statsHeight:number}
export const defaults:Readonly<MaterialWorkspace>;
export function normalizeWorkspace(raw:unknown):MaterialWorkspace;
export function loadWorkspace(storage:Storage):MaterialWorkspace;
export function saveWorkspace(storage:Storage,layout:MaterialWorkspace):void;
