export function latestRunner<T,R>(work:(v:T)=>Promise<R>,onResult:(v:R)=>void,onError:(e:unknown)=>void):{submit:(v:T)=>void;invalidate:()=>void;close:()=>void};
