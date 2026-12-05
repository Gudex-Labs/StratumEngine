// Accept decimal dots and commas without accepting an empty string as zero.
export function parseNumericDraft(raw:string):number|undefined{
 const text=raw.trim().replace(',','.');
 if(!/^[+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?$/.test(text))return undefined;
 const value=Number(text);return Number.isFinite(value)?value:undefined;
}
