export type Preferences={shaderWrap:boolean;autoScroll:boolean;showStats:boolean;showOutliner:boolean;showDetails:boolean;tileSize:number};
export const DEFAULT_PREFERENCES:Preferences={shaderWrap:false,autoScroll:true,showStats:true,showOutliner:true,showDetails:true,tileSize:100};
const KEY='stratum.preferences.e5';
export function normalizePreferences(raw:unknown):Preferences{
 const d=raw&&typeof raw==='object'?raw as Partial<Preferences>:{};
 const flag=(k:Exclude<keyof Preferences,'tileSize'>)=>typeof d[k]==='boolean'?d[k]!:DEFAULT_PREFERENCES[k];
 return {shaderWrap:flag('shaderWrap'),autoScroll:flag('autoScroll'),showStats:flag('showStats'),showOutliner:flag('showOutliner'),showDetails:flag('showDetails'),tileSize:typeof d.tileSize==='number'&&Number.isFinite(d.tileSize)?Math.max(75,Math.min(140,d.tileSize)):100};
}
export function loadPreferences():Preferences{try{return normalizePreferences(JSON.parse(localStorage.getItem(KEY)||'null'))}catch{return {...DEFAULT_PREFERENCES}}}
export function savePreferences(p:Preferences){try{localStorage.setItem(KEY,JSON.stringify(normalizePreferences(p)))}catch{/* storage may be disabled */}}
