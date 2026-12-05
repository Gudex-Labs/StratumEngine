'use strict';
const assert=require('node:assert/strict');

// A top-view, axis-aligned cube in the controlled QA scene has a rectangular
// silhouette. The inner half avoids edges, filtering and desktop scaling.
// Use native World geometry, not a guessed center of the screenshot.
function graphProbeRegions(outlines,ids,view,crop){
  assert.equal(outlines.limited,false,'Graph probe geometry exceeded its budget');
  const {width,height}=crop;
  assert.ok(Number.isSafeInteger(width)&&width>0&&Number.isSafeInteger(height)&&height>0);
  assert.ok(Number.isFinite(view.width)&&view.width>0&&Number.isFinite(view.height)&&view.height>0);
  const sx=width/view.width,sy=height/view.height;
  const regions=ids.map(id=>{
    const edges=outlines.outlines.find(o=>o.id===id)?.edges;
    assert.ok(edges?.length,`Missing projected graph probe ${id}`);
    const points=edges.flat();
    assert.ok(points.every(p=>Array.isArray(p)&&p.length===2&&p.every(Number.isFinite)),`Invalid projected graph probe ${id}`);
    const x=points.map(p=>p[0]*sx),y=points.map(p=>p[1]*sy);
    const l=Math.min(...x),r=Math.max(...x),t=Math.min(...y),b=Math.max(...y);
    assert.ok(l>=0&&t>=0&&r<=width&&b<=height&&r-l>=16&&b-t>=16,`Graph probe ${id} not fully visible or too small`);
    const box={left:Math.ceil(l+(r-l)*.25),right:Math.floor(r-(r-l)*.25),top:Math.ceil(t+(b-t)*.25),bottom:Math.floor(b-(b-t)*.25)};
    assert.ok((box.right-box.left)*(box.bottom-box.top)>=64,'Graph probe inner region too small');
    return {id,...box};
  });
  for(let i=0;i<regions.length;i++)for(let j=0;j<i;j++){
    const a=regions[i],b=regions[j];
    assert.ok(a.right<=b.left||b.right<=a.left||a.bottom<=b.top||b.bottom<=a.top,'Graph probe regions overlap');
  }
  return regions;
}
function measureGraphProbe(image,regions){
  const {width,height}=image.crop;
  assert.equal(image.pixels.length,width*height*4,'Invalid desktop BGRA capture');
  return regions.map(({id,left,right,top,bottom})=>{
    assert.ok([left,right,top,bottom].every(Number.isInteger)&&left>=0&&top>=0&&right<=width&&bottom<=height&&right>left&&bottom>top,'Graph probe outside desktop capture');
    let total=0,red=0,blue=0,neutral=0;const channels=[[],[],[]];
    for(let y=top;y<bottom;y++)for(let x=left;x<right;x++){
      const i=(y*width+x)*4,b=image.pixels[i],g=image.pixels[i+1],r=image.pixels[i+2];
      total++;channels[0].push(r);channels[1].push(g);channels[2].push(b);
      // Unlit, exposure 0, no AA: primary colors should be strongly saturated.
      if(r>=200&&g<=45&&b<=45)red++;
      if(b>=200&&g<=45&&r<=45)blue++;
      if(Math.min(r,g,b)>=140&&Math.max(r,g,b)-Math.min(r,g,b)<=40)neutral++;
    }
    const rgb=channels.map(c=>c.sort((a,b)=>a-b)[Math.floor(c.length/2)]);
    return {id,total,rgb,red:red/total,blue:blue/total,neutral:neutral/total};
  });
}
// Require the intended color across the target interior, and both untouched
// reference cubes to remain neutral and match their actual baseline pixels.
// A flat primary-color desktop, a wrong object, or unrelated HUD cannot pass.
function matchesGraphProbe(samples,color,baseline){
  assert.ok(['neutral','red','blue'].includes(color));
  if(samples.length!==3||samples[0][color]<.9||samples.slice(1).some(s=>s.neutral<.9))return false;
  return !baseline||samples.slice(1).every((s,i)=>s.id===baseline[i+1].id&&s.rgb.every((v,c)=>Math.abs(v-baseline[i+1].rgb[c])<=5));
}
module.exports={graphProbeRegions,measureGraphProbe,matchesGraphProbe};
