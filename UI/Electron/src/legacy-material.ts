export const materialPresets=['none','concrete','brick','steel','asphalt','tile'] as const;
export type Material={preset:typeof materialPresets[number];tint:[number,number,number];texture?:string};
export const defaultMaterial:Material={preset:'none',tint:[.75,.78,.82]};
const hex=(n:number)=>Math.round(Math.min(1,Math.max(0,n))*255).toString(16).padStart(2,'0');
export const materialSwatch=(material:Material)=>'#'+material.tint.map(hex).join('');
