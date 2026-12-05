'use strict';
const assert=require('node:assert/strict');

// World returns top-left render pixels. Desktop capture may have another
// physical resolution (DPI / thumbnail scaling); project onto that raster.
// Restrict the original orange criterion to each object's actual contour,
// rather than a guessed central rectangle or arbitrary orange HUD pixels.
function outlineMasks(outlines,ids,view,crop){
 const {width,height}=crop;
 assert.ok(Number.isSafeInteger(width)&&width>0&&Number.isSafeInteger(height)&&height>0);
 assert.ok(Number.isFinite(view.width)&&view.width>0&&Number.isFinite(view.height)&&view.height>0);
 assert.equal(outlines.limited,false,'World selection outline exceeded its geometry budget');
 const sx=width/view.width,sy=height/view.height;
 // The actual strokes are 1.3/1.7 DIP. Allow for rounding and sampling
 // during desktop capture; do not relax the color or minimum-count test.
 const radius=Math.max(3,3*sx,3*sy);
 const masks=ids.map(id=>{
  const item=outlines.outlines.find(o=>o.id===id);
  assert.ok(item?.edges?.length,`No projected selection outline for entity ${id}`);
  const mask=new Uint8Array(width*height);let count=0,top=0,bottom=0;
  for(const edge of item.edges){
   assert.ok(Array.isArray(edge)&&edge.length===2&&edge.every(p=>Array.isArray(p)&&p.length===2&&p.every(Number.isFinite)),`Invalid outline edge for ${id}`);
   const [[ax,ay],[bx,by]]=edge.map(([x,y])=>[x*sx,y*sy]);
   const dx=bx-ax,dy=by-ay,length2=dx*dx+dy*dy;
   if(length2<1e-8)continue;
   for(let y=Math.max(0,Math.floor(Math.min(ay,by)-radius));y<Math.min(height,Math.ceil(Math.max(ay,by)+radius));y++){
    for(let x=Math.max(0,Math.floor(Math.min(ax,bx)-radius));x<Math.min(width,Math.ceil(Math.max(ax,bx)+radius));x++){
     const px=x+.5-ax,py=y+.5-ay,t=Math.max(0,Math.min(1,(px*dx+py*dy)/length2));
     if((px-t*dx)**2+(py-t*dy)**2>radius*radius)continue;
     const i=y*width+x;if(mask[i])continue;mask[i]=1;count++;if(y<height/2)top++;else bottom++;
    }
   }
  }
  assert.ok(count>12&&((top===0)!==(bottom===0)),`Expected a visible contour for ${id} in one distinct viewport half`);
  return {id,mask,count,half:top?'top':'bottom'};
 });
 assert.equal(new Set(masks.map(m=>m.half)).size,ids.length,'Expected separate objects in both viewport halves');
 return masks;
}
function countOrange(image,masks){
 const {width,height}=image.crop;
 assert.equal(image.pixels.length,width*height*4,'Invalid BGRA capture');
 return masks.map(({mask})=>{
  assert.equal(mask.length,width*height,'Capture extent changed');let count=0;
  for(let i=0;i<mask.length;i++)if(mask[i]){
   const b=image.pixels[4*i],g=image.pixels[4*i+1],r=image.pixels[4*i+2];
   if(r>=220&&g>=110&&g<=215&&b<=125&&r-g>=30&&g-b>=35)count++;
  }
  return count;
 });
}
function hasBothOutlines(baseline,selected){
 return baseline.length===2&&selected.length===2&&selected.every((count,i)=>count>baseline[i]+12);
}
module.exports={outlineMasks,countOrange,hasBothOutlines};
