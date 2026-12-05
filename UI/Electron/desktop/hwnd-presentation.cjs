'use strict';
function descriptor(win,pid){
  const buffer=win.getNativeWindowHandle();
  if(!Buffer.isBuffer(buffer)||buffer.length!==8||!Number.isSafeInteger(pid)||pid<1||pid>0xffffffff)
    throw new Error('Invalid Windows x64 surface descriptor');
  const hwnd=buffer.readBigUInt64LE(0);
  if(!hwnd)throw new Error('BrowserWindow returned a null HWND');
  return hwnd.toString(16).padStart(16,'0')+':'+pid;
}

function surface(rect,zoom,size,visible,generation){
  if(!rect||!Number.isSafeInteger(generation)||generation<1||
     typeof rect.visible!=='boolean'||!Number.isFinite(zoom)||zoom<=0||zoom>5)
    throw new Error('Invalid native surface rectangle');
  const clamp=(x,b)=>Math.max(0,Math.min(x,b));
  const bounds=r=>{
    const edges=['left','top','right','bottom'].map(key=>r?.[key]);
    if(!edges.every(v=>typeof v==='number'&&Number.isFinite(v)&&Math.abs(v)<=8192))
      throw new Error('Invalid native surface rectangle');
    const [left,top,right,bottom]=edges.map((v,i)=>clamp(v*zoom,size[i%2]));
    return {left,top,right,bottom};
  };
  const {left,top,right,bottom}=bounds(rect);
  const result={left,top,right,bottom,generation,visible:visible&&rect.visible&&right>left&&bottom>top};
  if(rect.occlusions!==undefined){
    if(!Array.isArray(rect.occlusions)||rect.occlusions.length>16)throw new Error('Invalid viewport occlusions');
    result.occlusions=rect.occlusions.map(bounds);
  }
  return result;
}

function editorSettings(input){
  const {projection,selection,tool,space,snap,rotationStep,scaleStep,gameView,brushMode,brushIndex,speed,showStats,focus,reset,focusRequest,modal,popup,fov}=input??{};
  const counter=v=>Number.isSafeInteger(v)&&v>=0&&v<=0xffffffff;
  if(!['perspective','ortho','top','bottom','front','back','left','right'].includes(projection)||
     !Array.isArray(selection)||selection.length>4096||!selection.every(id=>Number.isSafeInteger(id)&&id>0)||
     !['select','translate','rotate','scale'].includes(tool)||!['world','local'].includes(space)||
     !Number.isFinite(snap)||snap<0||snap>1000||(rotationStep!==undefined&&![1,5,10,15,30,45,90].includes(rotationStep))||(scaleStep!==undefined&&![1,5,10,25,50,100].includes(scaleStep))||!['object','face','edge','vertex'].includes(brushMode)||
     !counter(brushIndex)||brushIndex>8191||![.25,.5,1,2,4].includes(speed)||
     (gameView!==undefined&&typeof gameView!=='boolean')||![showStats,modal,popup].every(v=>typeof v==='boolean')||!counter(reset)||!counter(focusRequest)||
     !Number.isFinite(fov)||fov<25||fov>100||
     !(focus===null||Array.isArray(focus)&&focus.length===3&&focus.every(v=>Number.isFinite(v)&&Math.abs(v)<=80000)))
    throw new Error('Invalid native editor viewport settings');
  return {projection,selection,tool,space,snap,...(rotationStep===undefined?{}:{rotationStep}),...(scaleStep===undefined?{}:{scaleStep}),...(gameView===undefined?{}:{gameView}),brushMode,brushIndex,speed,showStats,focus,reset,focusRequest,modal,popup,fov};
}

module.exports={descriptor,surface,editorSettings};
