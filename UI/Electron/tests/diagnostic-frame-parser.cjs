'use strict';
// Offscreen GPU tests: newline-delimited JSON/logs, then exact RGBA length after frame header.
class FrameParser {
  constructor(onLine,onFrame){this.onLine=onLine;this.onFrame=onFrame;this.parts=[];this.length=0;this.frame=null;}
  push(chunk){
    if(!Buffer.isBuffer(chunk))throw new Error('Expected binary stdout');
    let pos=0;
    while(pos<chunk.length){
      if(this.frame){
        const f=this.frame,n=Math.min(chunk.length-pos,f.data.length-f.offset);
        chunk.copy(f.data,f.offset,pos,pos+n);f.offset+=n;pos+=n;
        if(f.offset===f.data.length){this.frame=null;this.onFrame(f.header,f.data);}
        continue;
      }
      const newline=chunk.indexOf(10,pos),end=newline<0?chunk.length:newline;
      const part=chunk.subarray(pos,end);this.length+=part.length;
      if(this.length>3_000_000)throw new Error('Native response too large');
      this.parts.push(part);pos=end;
      if(newline<0)break;
      ++pos;
      const line=Buffer.concat(this.parts,this.length).toString('utf8').replace(/\r$/,'');
      this.parts=[];this.length=0;
      if(line.startsWith('STRATUM_FRAME ')){
        if(line.length>16384)throw new Error('Frame header too large');
        const h=JSON.parse(line.slice(14));const {id,width,height,stats}=h;
        if(!Number.isSafeInteger(id)||id<=0||!Number.isInteger(width)||!Number.isInteger(height)||width<16||height<16||width>1280||height>960||width*height>518400||!stats||typeof stats!=='object')throw new Error('Invalid native frame header');
        this.frame={header:h,data:Buffer.allocUnsafe(width*height*4),offset:0};
      }else this.onLine(line);
    }
  }
}
module.exports={FrameParser};
