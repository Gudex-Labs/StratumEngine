'use strict';
const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path');const {setTimeout:delay}=require('node:timers/promises');
async function productionQA(win,getBridge,output,expectedApi){
 const steps=[];const record=(label,detail)=>steps.push({label,detail});
 const js=code=>win.webContents.executeJavaScript(code,true);
 const wait=async(label,fn)=>{const deadline=Date.now()+30000;let last;while(Date.now()<deadline){try{last=await fn();if(last)return last;}catch(e){last=String(e);}await delay(150);}throw new Error(`${label}: timeout (${JSON.stringify(last)})`);};
 const status=async()=>{const b=getBridge();if(!b||b.closed)return null;return b.request('hwndStatus');};
 const presented=async(label,predicate)=>wait(label,async()=>{const s=await status();return s?.stats?.presented>0&&s.camera?.presented===s.stats.presented&&predicate(s)?s:null;});
 const select=async(label,value)=>js(`(()=>{const e=document.querySelector('select[aria-label="${label}"]');if(!e||e.disabled)throw Error('select unavailable');e.value=${JSON.stringify(value)};e.dispatchEvent(new Event('change',{bubbles:true}));return true})()`);
 const click=async(selector)=>js(`(()=>{const e=document.querySelector(${JSON.stringify(selector)});if(!e||e.disabled)throw Error('button unavailable');e.click();return true})()`);
 const domReady=()=>js(`document.documentElement.classList.contains('hwnd-editor')&&!!document.querySelector('.entity-name')&&!document.querySelector('.live-empty')`);
 try{
  await wait('production React project ready',domReady);let s=await presented('initial frame',s=>s.stats.graphicsApi===expectedApi);record('project and backend',{api:s.stats.graphicsApi,version:s.stats.version});
  assert.ok(await js(`document.querySelector('.pm-project-label')?.textContent.includes('ViewportValidation')`));
  for(const mode of ['unlit','wireframe','normals','depth','lit']){await select('Shading',mode);s=await presented(mode,s=>s.stats.mode===mode);assert.equal(s.stats.errors,0);assert.equal(s.stats.framebufferReadBytes,0);record('shading '+mode,s.stats.presented);}
  await js(`(()=>{const e=[...document.querySelectorAll('.entity-name')].find(e=>e.textContent==='QA mirrored cube');if(!e)throw Error('fixture entity missing');e.click();return true})()`);
  await wait('Outliner selected',()=>js(`!![...document.querySelectorAll('.entity-name')].find(e=>e.textContent==='QA mirrored cube'&&e.getAttribute('aria-pressed')==='true')`));
  await click('[aria-label="translate (W)"]');await presented('native gizmo',s=>s.stats.overlayTriangles>0);record('selection and translate tool',true);
  await click('[aria-label="Game View (G)"]');await presented('game view',s=>s.stats.overlayTriangles===0);assert.ok(await js(`!!document.querySelector('.entity-name[aria-pressed="true"]')`));
  await click('[aria-label="Game View (G)"]');await presented('restored overlays',s=>s.stats.overlayTriangles>0);record('game view preserves selection',true);
  for(const projection of ['top','front','right','perspective']){await select('Projection',projection);await presented('projection '+projection,s=>s.camera.projection===projection);record('projection '+projection,true);}
  for(const [w,h] of [[1280,720],[1440,900],[1920,1080]]){const {screen}=require('electron');const area=screen.getDisplayMatching(win.getBounds()).workArea;if(w>area.width||h>area.height){record('resize '+w+'x'+h,'SKIP work area');continue;}win.setSize(w,h);win.center();await delay(300);await presented('resize '+w,s=>s.stats.width>0&&s.stats.height>0);assert.ok(await domReady());record('resize '+w+'x'+h,win.getSize());}
  await select('Shading','normals');await presented('before reload',s=>s.stats.mode==='normals');win.webContents.reload();await wait('reloaded production UI',domReady);await presented('saved shading after reconnect',s=>s.stats.mode==='normals');assert.equal(await js(`document.querySelector('select[aria-label="Shading"]').value`),'normals');record('shading survives actual UI reload',true);
  await select('Shading','lit');await presented('restore lit',s=>s.stats.mode==='lit');
  const targetApi=expectedApi==='OpenGL'?'Vulkan':'OpenGL',previousBridge=getBridge();
  await js(`(()=>{setTimeout(()=>{void window.stratum.graphics('apply',${JSON.stringify(targetApi)}).catch(e=>console.error('QA graphics switch:',e));},0);return true})()`);
  await wait('native bridge replaced',async()=>{const b=getBridge();return b&&b!==previousBridge&&!b.closed;});
  await wait('UI ready after API restart',domReady);
  await presented('frame after graphics restart',s=>s.stats.graphicsApi===targetApi&&s.stats.mode==='lit');
  assert.ok(previousBridge.closed,'previous native bridge must stop');
  record('graphics API restart with live viewport polling',{from:expectedApi,to:targetApi});
  fs.writeFileSync(output,JSON.stringify({result:'PASS',steps},null,2));
 }catch(e){fs.writeFileSync(output,JSON.stringify({result:'FAIL',steps,error:e.stack},null,2));throw e;}
}
module.exports={productionQA};
