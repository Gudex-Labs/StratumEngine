'use strict';
const {Bridge}=require('../desktop/bridge.cjs');
const {FrameParser}=require('./diagnostic-frame-parser.cjs');

class DiagnosticBridge extends Bridge {
  createParser(consume){return new FrameParser(consume,(header,data)=>this.consumeFrame(header,data));}
  validateReply(pending){if(pending.method==='frame')throw new Error('Expected GPU test frame');}
  consumeFrame(header,data){
    if(this.closed)return;
    const {id,width,height,stats}=header;
    const p=this.pending.get(id);
    if(!p||p.method!=='frame'||p.params.width!==width||p.params.height!==height)throw new Error('Unexpected GPU test frame');
    this.pending.delete(id);clearTimeout(p.timer);
    p.resolve({width,height,stats,rgba:data,nativeRoundTripMs:performance.now()-p.begin});
  }
}
module.exports={Bridge:DiagnosticBridge};
