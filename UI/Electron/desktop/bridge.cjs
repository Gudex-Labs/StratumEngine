'use strict';
const {spawn}=require('node:child_process');
const {FrameParser}=require('./frame-parser.cjs');
const {EventEmitter}=require('node:events');
const PREFIX='STRATUM_RPC ';
class Bridge extends EventEmitter {
  constructor(exe,args=[],options={}){
    super();this.seq=0;this.pending=new Map();this.closed=false;this.parser=new FrameParser(line=>this.consumeLine(line),(header,data)=>this.consumeFrame(header,data));
    this.child=spawn(exe,args,{...options,windowsHide:true,shell:false,stdio:['pipe','pipe','pipe']});
    this.ready=new Promise((resolve,reject)=>{this.pending.set(0,{resolve,reject,timer:setTimeout(()=>this.fail(new Error('Native bridge startup timeout')),20000)});});
    this.ready.catch(()=>{});
    this.child.stdout.on('data',chunk=>{if(this.closed)return;try{this.parser.push(chunk)}catch(e){this.fail(e)}});
    this.child.stderr.setEncoding('utf8');this.child.stderr.on('data',s=>this.emit('log',s.slice(0,16000)));
    this.child.stdin.on('error',e=>this.fail(e));this.child.on('error',e=>this.fail(e));
    this.child.on('exit',(code,signal)=>this.fail(new Error(`Native bridge exited (${code??signal})`)));
  }
  consumeLine(line){
    if(this.closed)return;
    if(!line.startsWith(PREFIX)){if(line)this.emit('log',line);return;}
    const r=JSON.parse(line.slice(PREFIX.length));if(!Number.isSafeInteger(r.id)||typeof r.ok!=='boolean')throw new Error('Invalid RPC response');
    const p=this.pending.get(r.id);if(!p)return;
    if(r.ok&&p.method==='frame')throw new Error('Expected binary frame');
    this.pending.delete(r.id);clearTimeout(p.timer);r.ok?p.resolve(r.result):p.reject(new Error(String(r.error)));
  }
  consumeFrame(h,data){
    if(this.closed)return;
    const p=this.pending.get(h.id);
    if(!p||p.method!=='frame'||p.width!==h.width||p.height!==h.height)throw new Error('Unexpected native frame');
    this.pending.delete(h.id);clearTimeout(p.timer);
    p.resolve({width:h.width,height:h.height,stats:h.stats,rgba:data,nativeRoundTripMs:performance.now()-p.begin});
  }
  async request(method,params={}){
    await this.ready;if(this.closed)throw new Error('Native bridge offline');if(this.pending.size>=8)throw new Error('Native bridge busy');
    const id=++this.seq;return new Promise((resolve,reject)=>{const timer=setTimeout(()=>this.fail(new Error(`Native request timeout: ${method}`)),15000);this.pending.set(id,{resolve,reject,timer,method,begin:performance.now(),width:params.width,height:params.height});this.child.stdin.write(JSON.stringify({id,method,params})+'\n');});
  }
  fail(e){if(this.closed)return;this.closed=true;for(const p of this.pending.values()){clearTimeout(p.timer);p.reject(e);}this.pending.clear();this.child.stdin.destroy();if(this.child.exitCode===null&&!this.child.killed)this.child.kill();this.emit('offline',e.message);}
  async close(){if(this.closed)return;const child=this.child;const timer=setTimeout(()=>this.fail(new Error('Native shutdown timeout')),3000);try{await this.request('shutdown');child.stdin.end();if(child.exitCode===null&&!this.closed)await new Promise(resolve=>{child.once('exit',resolve);if(child.exitCode!==null||this.closed)resolve();});}catch{}finally{clearTimeout(timer);if(child.exitCode===null&&!child.killed)child.kill();}}
}
module.exports={Bridge};
