'use strict';

// A small 2:1 panorama with red and blue opposite one another in world space.
function directionalHdri(reverse=false){
  const w=64,h=32;
  const header=Buffer.from('#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y '+h+' +X '+w+'\n');
  const rows=Array.from({length:h},(_,y)=>{
    const row=Buffer.alloc(4+4*(w+1));
    row.set([2,2,0,w]);
    for(let c=0;c<4;c++){
      const offset=4+c*(w+1);
      row[offset]=w;
      for(let x=0;x<w;x++){
        const red=(x>=w/4&&x<3*w/4)!==reverse;
        row[offset+1+x]=[red?220:12,24,red?12:220,y<h/3?130:129][c];
      }
    }
    return row;
  });
  return Buffer.concat([header,...rows]);
}
module.exports={directionalHdri};
