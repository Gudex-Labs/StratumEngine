export function matchesCommand(label:string,query:string):boolean{
 const text=label.toLowerCase();return query.toLowerCase().trim().split(/\s+/).every(word=>text.includes(word));
}
export function stepCommand(index:number,count:number,delta:number):number{
 return count>0?((Math.min(Math.max(index,0),count-1)+delta)%count+count)%count:0;
}
