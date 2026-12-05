export type Field={name:string;label:string;type:string;value:string;map:boolean};
export const fields:Field[];
export type FieldState={value:string;connected:string;texture:string;strength:string;strengthConnected:boolean;custom:boolean};
export function readSurface(xml:string):Record<string,FieldState>;
export function editSurface(xml:string,key:string,op:'value'|'map'|'strength',value:string):string;
