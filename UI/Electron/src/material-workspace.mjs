const key='stratum.material.workspace.v1';
export const defaults=Object.freeze({showPreview:true,showDetails:true,showPalette:true,showStats:true,leftWidth:300,rightWidth:230,previewHeight:325,statsHeight:125});
export function normalizeWorkspace(raw){
 const r=raw&&typeof raw==='object'?raw:{};const out={...defaults};
 for(const k of ['showPreview','showDetails','showPalette','showStats'])if(typeof r[k]==='boolean')out[k]=r[k];
 for(const [k,min,max] of [['leftWidth',220,420],['rightWidth',170,380],['previewHeight',210,600],['statsHeight',80,350]])if(Number.isFinite(r[k]))out[k]=Math.max(min,Math.min(max,r[k]));
 return out;
}
export function loadWorkspace(storage){try{return normalizeWorkspace(JSON.parse(storage.getItem(key)||'null'))}catch{return {...defaults}}}
export function saveWorkspace(storage,layout){try{storage.setItem(key,JSON.stringify(normalizeWorkspace(layout)))}catch{}}
