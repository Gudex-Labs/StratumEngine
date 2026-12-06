'use strict';
// Runs the packaged editor against the real asset service and GPU material preview.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const {setTimeout: delay} = require('node:timers/promises');
const {pathToFileURL} = require('node:url');
const {app, BrowserWindow, ipcMain} = require('electron');
const {Assets} = require('../desktop/assets.cjs');
const {Bridge} = require('../desktop/bridge.cjs');
const {MxEditorWindow} = require('../desktop/mx-editor.cjs');
const {TextureEditorWindow} = require('../desktop/texture-editor.cjs');
const {descriptor} = require('../desktop/hwnd-presentation.cjs');
const {createProject} = require('../desktop/projects.cjs');
const {directionalHdri} = require('./hdri-fixture.cjs');

const repo = path.resolve(__dirname, '../../..');
const vulkan = process.argv.includes('--vulkan');
const backend = vulkan ? 'Vulkan' : 'OpenGL';
const binary = path.join(repo, 'out/windows-msvc/bin/Release',
  vulkan ? 'StratumEditorBridgeVulkan.exe' : 'StratumEditorBridge.exe');
const build = process.env.STRATUM_MX_TEST_UI || path.join(repo, 'UI/Electron/dist');
const url = pathToFileURL(path.join(build, 'mx-editor.html')).href;
const textureUrl = pathToFileURL(path.join(build, 'texture-editor.html')).href;

function brickBitmap() {
  const side = 64;
  const bmp = Buffer.alloc(54 + side * side * 3);
  bmp.write('BM');bmp.writeUInt32LE(bmp.length, 2);bmp.writeUInt32LE(54, 10);
  bmp.writeUInt32LE(40, 14);bmp.writeInt32LE(side, 18);bmp.writeInt32LE(side, 22);
  bmp.writeUInt16LE(1, 26);bmp.writeUInt16LE(24, 28);
  for (let y = 0; y < side; y++) for (let x = 0; x < side; x++) {
    const at = 54 + (y * side + x) * 3;
    const mortar = y % 16 === 0 || (x + (Math.floor(y / 16) % 2) * 16) % 32 === 0;
    bmp.set(mortar ? [110, 120, 126] : [36, 62, 187], at);
  }
  return bmp;
}

async function until(check, message) {
  for (let i = 0; i < 160; i++) {
    const result = await check();
    if (result) return result;
    await delay(100);
  }
  throw Error(message);
}

async function run() {
  const temp = path.resolve(os.tmpdir());
  const directory = fs.mkdtempSync(path.join(temp, 'stratum-mx-editor-'));
  const project = createProject(directory, {name: 'MaterialX Editor QA', description: ''});
  const parent = new BrowserWindow({show: false, width: 1200, height: 800});
  const bridge = new Bridge(binary, [], {cwd: path.dirname(binary), env: {...process.env,
    STRATUM_HWND_PARENT: descriptor(parent, process.pid), ...(vulkan ? {STRATUM_VULKAN_VALIDATION: '1'} : {})}});
  bridge.on('log', value => process.stdout.write(value));
  const world = (command, args={}) => bridge.request('world', {command, args});
  const assets = new Assets(project, bridge, {action:world}, null, parent, null);
  class HiddenEditorWindow extends BrowserWindow {show() {}}
  const editor = new MxEditorWindow({BrowserWindow: HiddenEditorWindow, dialog: {
    showMessageBox: async () => ({response: 1}),
  }, url, parent, owner: () => assets});
  const textureEditor = new TextureEditorWindow({BrowserWindow: HiddenEditorWindow, dialog: {
    showMessageBox: async () => ({response: 1}),
  }, url:textureUrl, owner: () => assets});
  ipcMain.handle('stratum:mx-editor', (event, action, args) => editor.action(event, action, args));
  ipcMain.handle('stratum:texture-editor', (event, action, args) => textureEditor.action(event, action, args));
  try {
    const ready = await bridge.ready;
    assert.equal(ready.graphicsApi, backend);
    await assets.initialize();
    const fixture = path.join(repo, 'tests/fixtures/textures/Stage12-Albedo.png');
    const listing = await assets.native('importTexture', {folder: '', source: fixture, linear: true});
    const texture = listing.find(item => item.path === 'Stage12-Albedo.stratumtexture');
    assert.ok(texture?.id);
    const material = await assets.action('createMaterialX', {folder: ''});

    let pending = editor.open({id: material.id});
    pending.catch(() => {});
    await until(() => editor.active, 'MaterialX editor did not open');
    assert.equal(editor.window.getParentWindow(), null);
    const evaluate = (fn, ...args) => editor.window.webContents.executeJavaScript(`(${fn})(...${JSON.stringify(args)})`);
    const status = () => evaluate(() => document.querySelector('footer').innerText);
    const click = (name) => evaluate(label => {
      const el = [...document.querySelectorAll('button')].find(element => element.textContent.trim() === label);
      if (!el || el.disabled) throw Error('Missing or disabled button ' + label);
      el.click();
    }, name);
    const search = query => evaluate(value => {
      const input = document.querySelector('[aria-label="Search node library"]');
      Object.getOwnPropertyDescriptor(HTMLInputElement.prototype, 'value').set.call(input, value);
      input.dispatchEvent(new Event('input', {bubbles: true}));
    }, query);
    async function add(id, file) {
      await click('Add Node');
      await search(id);
      await until(() => evaluate(() => document.querySelectorAll('.mxg-results button').length === 1), 'Unexpected NodeDef search result for ' + id);
      await evaluate(() => document.querySelector('.mxg-results button').click());
      if (file) await evaluate(value => {
        const select = document.querySelector('[aria-label="Project texture"]');
        select.value = value;
        select.dispatchEvent(new Event('change', {bubbles: true}));
      }, file);
    }
    const press = label => evaluate(value => document.querySelector(`[aria-label="${value}"]`).click(), label);
    const link = async (from, to) => {
      await press(from);
      await press(to);
    };
    const pixels = () => evaluate(() => document.querySelector('.mx-preview img')?.src);
    const choose = (label, value) => evaluate((name, option) => {
      const select = document.querySelector(`select[aria-label="${name}"]`);
      select.value = option;
      select.dispatchEvent(new Event('change', {bubbles: true}));
    }, label, value);
    await until(pixels, 'Native preview did not render');
    await until(() => evaluate(() => !!document.querySelector('.mxg-node[data-category="standard_surface"]')), 'NodeDef catalog did not load');
    const beforeOrbit=await pixels();
    await evaluate(()=>{
      const viewport=document.querySelector('.mx-preview');
      viewport.setPointerCapture=()=>{};
      viewport.dispatchEvent(new PointerEvent('pointerdown',{pointerId:1,button:0,clientX:100,clientY:100,bubbles:true}));
      viewport.dispatchEvent(new PointerEvent('pointermove',{pointerId:1,buttons:1,clientX:195,clientY:117,bubbles:true}));
    });
    await until(async()=>await pixels()!==beforeOrbit,'Orbit preview did not render while the pointer was still held');
    await evaluate(()=>{
      const viewport=document.querySelector('.mx-preview');
      viewport.dispatchEvent(new PointerEvent('pointerup',{pointerId:1,button:0,clientX:195,clientY:117,bubbles:true}));
    });
    await click('Reset Camera');
    await until(async()=>await pixels()===beforeOrbit,'Studio orbit did not restore the original view');
    const baseline=beforeOrbit;

    await add('Image Texture', texture.id);
    await choose('image output mode','color4');
    await until(() => evaluate(() => !!document.querySelector('.mxg-texture')), 'Image node thumbnail did not load');
    const shortcut = (key, ctrlKey = false) => evaluate((value, control) => {
      document.querySelector('.mxg-canvas').dispatchEvent(new KeyboardEvent('keydown',
        {key: value, ctrlKey: control, bubbles: true, cancelable: true}));
    }, key, ctrlKey);
    await shortcut('c', true);
    await shortcut('v', true);
    assert.ok(await evaluate(() => !!document.querySelector('[aria-label="image_1"]')));
    await shortcut('Delete');
    assert.equal(await evaluate(() => !!document.querySelector('[aria-label="image_1"]')), false);
    await add('ND_convert_color4_color3');
    await add('ND_separate4_color4');
    await link('image output out', 'convert input in');
    await link('image output out', 'separate4 input in');
    await link('convert output out', 'surface input base_color');
    await link('separate4 output outg', 'surface input specular_roughness');
    assert.equal(await evaluate(() => document.querySelector('.mxg-in[data-mx-input="specular_roughness"]').dataset.connected), 'true');
    await link('image output out', 'surface input metalness');
    assert.match(await status(), /Connect a float output/);
    await click('Undo');
    assert.equal(await evaluate(() => document.querySelector('.mxg-in[data-mx-input="specular_roughness"]').dataset.connected), 'false');
    await click('Redo');
    await click('Comment Box');
    assert.equal(await evaluate(() => document.querySelector('[aria-label="Comment title"]').value), 'Comment');
    await click('Save & Preview');
    await until(async () => /document saved/.test(await status()), 'Graph did not save: ' + await status());
    const rendered = await pixels();
    assert.notEqual(rendered, baseline, 'Graph did not change GPU preview pixels');
    const saved = await assets.native('materialxRead', {id: material.id});
    assert.match(saved.originalXml, /nodedef="ND_separate4_color4"/);
    assert.match(saved.originalXml, /nodename="separate4" output="outg"/);
    assert.match(saved.originalXml, /xpos="-?\d+" ypos="-?\d+"/);
    assert.match(saved.originalXml, /<!--stratum-box /);

    await click('Surface');
    assert.equal(await evaluate(() => document.querySelector('[aria-label="Roughness texture"]').value), '__custom');
    await click('MaterialX XML');
    assert.equal(await evaluate(() => document.querySelector('[aria-label="MaterialX XML"]').value), saved.xml);
    editor.window.close();
    await pending;
    pending = editor.open({id: material.id});
    pending.catch(() => {});
    await until(() => editor.active, 'Saved material did not reopen');
    assert.equal(await until(pixels, 'Reopened preview did not render'), rendered);
    await until(() => evaluate(() => !!document.querySelector('[aria-label="separate4 output outg"]')), 'Packed output missing after reopen');
    assert.equal(await evaluate(() => document.querySelector('[aria-label="Comment title"]').value), 'Comment');
    if (process.env.STRATUM_MX_TEST_CAPTURE) {
      await click('Fit');
      await editor.window.webContents.capturePage();
      await delay(300);
      const bitmap = await editor.window.webContents.capturePage();
      fs.writeFileSync(process.env.STRATUM_MX_TEST_CAPTURE, bitmap.toPNG());
    }
    await click('Surface');
    await choose('Metallic texture', texture.id);
    await choose('Normal Map texture', texture.id);
    await evaluate(() => {
      const value = document.querySelector('[aria-label="Normal Strength"]');
      Object.getOwnPropertyDescriptor(HTMLInputElement.prototype, 'value').set.call(value, '0.65');
      value.dispatchEvent(new Event('input', {bubbles: true}));
    });
    await click('Save & Preview');
    await until(async () => /document saved/.test(await status()), 'Manual Surface edits did not save');
    const manual = await assets.native('materialxRead', {id: material.id});
    assert.match(manual.originalXml, /name="normal" type="vector3" nodename="stratum_normal_map"/);
    assert.match(manual.originalXml, /name="scale" type="float" value="0.65"/);
    assert.notEqual(await pixels(), rendered, 'Surface texture links did not alter the preview');
    editor.window.close();
    await pending;
    const file = path.join(directory, 'Brick Diffuse.bmp');
    fs.writeFileSync(file, brickBitmap());
    const brick = (await assets.native('importTexture',{folder:'',source:file}))
      .find(item => item.path === 'Brick Diffuse.stratumtexture');
    assert.equal(brick.texture.format, 1, 'Albedo imports as sRGB');
    const linked = await assets.action('createMaterialX',{folder:'',baseColorTexture:brick.id});
    const authored = await assets.native('materialxRead',{id:linked.id});
    assert.match(authored.xml, /name="base_color" type="color3" nodename="base_color_map"/);
    const wrong = authored.xml
      .replace('name="base_color" type="color3" nodename="base_color_map"', 'name="base" type="float" nodename="base_color_map"')
      .replace('name="base_color_map" type="color3"', 'name="base_color_map" type="float"');
    assert.notEqual(wrong, authored.xml);
    const raw = await assets.action('materialxSave',{id:linked.id,xml:wrong,expectedXml:authored.originalXml});
    pending=editor.open({id:linked.id});pending.catch(()=>{});
    await until(() => editor.active, 'Brick material did not open');
    const texPending=textureEditor.open({id:brick.id});texPending.catch(()=>{});
    await until(() => textureEditor.active, 'Texture editor did not open alongside MaterialX');
    assert.equal(textureEditor.window.getParentWindow(), null);
    assert.notEqual(textureEditor.window.id, editor.window.id);
    await until(() => textureEditor.window.webContents.executeJavaScript('!!document.querySelector(".asset-titlebar")'), 'Texture window is missing the custom title bar');
    textureEditor.window.close();await texPending;
    await until(pixels, 'Brick material did not render');
    await until(() => evaluate(() => !!document.querySelector('[aria-label="base_color_map input texcoord"]')), 'Brick graph did not load');
    await choose('Preview shading','color');
    await until(async () => /document saved/.test(await status()), 'Base Color view did not render');
    const sample = (data) => {
      const bmp=Buffer.from(data.split(',')[1],'base64');
      return require('./material-preview-qa.cjs').measurePreviewPixels(bmp,bmp.readInt32LE(18),.03).center;
    };
    const grey=sample(await pixels());
    assert.ok(Math.max(...grey)-Math.min(...grey)<=4, `Wrong link should leave the base color neutral: ${grey}`);
    await press('base_color_map input texcoord');
    await until(() => evaluate(() => document.body.innerText.includes('connected to Base Weight')), 'The image warning did not explain the wrong input');
    await click('Use as Base Color');
    await click('Refresh Preview');
    await until(async () => /Previewing unsaved changes/.test(await status()), 'Draft preview did not update');
    const red=sample(await pixels());
    assert.ok(red[0]>red[1]+55&&red[0]>red[2]+55, `Base Color should retain red brick pixels: ${red}`);
    const onDisk=await assets.native('materialxRead',{id:linked.id});
    assert.equal(onDisk.originalXml,raw.xml,'Preview must not publish an unsaved material');
    await click('Save & Preview');
    await until(async () => /document saved/.test(await status()), 'Repaired Brick material did not save');
    const repaired=await assets.native('materialxRead',{id:linked.id});
    assert.match(repaired.xml, /name="base_color" type="color3" nodename="base_color_map"/);
    assert.doesNotMatch(repaired.xml, /name="base" type="float" nodename="base_color_map"/);
    const colorFrame=await pixels();
    await choose('Preview shading','roughness');
    await until(async()=>await pixels()!==colorFrame&&/document saved/.test(await status()),'Roughness view did not update');
    const roughnessColor=sample(await pixels());
    assert.ok(roughnessColor.every(channel=>Math.abs(channel-196)<=3),
      `Roughness channel preview should show the authored 0.55 value: ${roughnessColor}`);
    const camera={yaw:-130,pitch:32,distance:350,panX:0,panY:0,lightYaw:-140,background:.03};
    const studio=sample((await bridge.request('materialThumbnail',{materialx:linked.id,primitive:'sphere',camera})).url);
    assert.ok(studio[0]>studio[1]+25&&studio[0]>studio[2]+25, `Studio view should retain brick color: ${studio}`);
    const preview=async(primitive,scene,xml,view=camera)=>bridge.request('materialThumbnail',{
      materialx:linked.id,primitive,camera:view,...(scene?{stage:true}:{}),...(xml?{xml}:{})});
    assert.notEqual((await preview('sphere',true)).url,(await preview('sphere',false)).url,
      'The preview stage must render behind the object');
    const neutral=path.join(directory,'Roughness.bmp');
    const greyPixels=brickBitmap();
    greyPixels.fill(128,54);
    fs.writeFileSync(neutral,greyPixels);
    const greyTexture=(await assets.native('importTexture',{folder:'',source:neutral})).find(item=>item.path==='Roughness.stratumtexture');
    assert.equal(greyTexture.texture.format,1);
    const materialXml=(inputs,nodes='')=>`<materialx version="1.39">${nodes}<standard_surface name="surface" type="surfaceshader">${inputs}</standard_surface>
      <surfacematerial name="material" type="material"><input name="surfaceshader" type="surfaceshader" nodename="surface"/></surfacematerial></materialx>`;
    const image=(name,type)=>`<image name="${name}" type="${type}"><input name="file" type="filename" value="${greyTexture.id}"/></image>`;
    const unlit='<input name="base" type="float" value="0"/><input name="emission" type="float" value="1"/><input name="specular" type="float" value="0"/>';
    const asColor=materialXml(unlit+'<input name="emission_color" type="color3" nodename="color"/>',image('color','color3'));
    const asData=materialXml(unlit+'<input name="emission_color" type="color3" nodename="adapt"/>',image('data','float')+
      '<convert name="adapt" type="color3" nodedef="ND_convert_float_color3"><input name="in" type="float" nodename="data"/></convert>');
    const srgb=sample((await preview('sphere',false,asColor)).url)[0];
    const data=sample((await preview('sphere',false,asData)).url)[0];
    assert.ok(Math.abs(srgb-128)<=3&&Math.abs(data-188)<=3,`Data map must preserve numeric 0.5 (sRGB ${srgb}, data ${data})`);
    const mixed=materialXml(unlit+'<input name="emission_color" type="color3" nodename="blend"/>',
      image('color','color3')+image('data','float')+
      '<convert name="adapt" type="color3" nodedef="ND_convert_float_color3"><input name="in" type="float" nodename="data"/></convert>'+
      '<mix name="blend" type="color3" nodedef="ND_mix_color3"><input name="bg" type="color3" nodename="color"/>'+
      '<input name="fg" type="color3" nodename="adapt"/><input name="mix" type="float" value="0.5"/></mix>');
    const shared=sample((await preview('sphere',false,mixed)).url)[0];
    assert.ok(Math.abs(shared-161)<=3,`The same asset needs separate color and data samplers in one shader: ${shared}`);
    const gloss=roughness=>materialXml('<input name="base_color" type="color3" value="0, 0, 0"/>'+
      `<input name="specular_roughness" type="float" value="${roughness}"/>`);
    const reflectionCamera={...camera,yaw:0,pitch:63,lightYaw:180};
    const smooth=sample((await preview('plane',false,gloss(.07),reflectionCamera)).url)[0];
    const rough=sample((await preview('plane',false,gloss(1),reflectionCamera)).url)[0];
    assert.ok(smooth>rough+20,`Roughness 1 must broaden the highlight (smooth ${smooth}, rough ${rough})`);
    const panorama=path.join(directory,'Studio-Preview.hdr');
    fs.writeFileSync(panorama,directionalHdri());
    await assert.rejects(assets.native('importTexture',{folder:'',source:neutral,hdri:true}),/2:1 latitude-longitude/);
    const sky=await assets.native('importTexture',{folder:'',source:panorama,hdri:true});
    assert.equal(sky.items.find(item=>item.id===sky.id).texture.format,3);
    const env={texture:sky.id,intensity:1,yaw:0,samples:16};
    const setup=settings=>bridge.request('environment',{...env,...settings});
    const off=await preview('sphere',false,gloss(.21));
    await assert.rejects(setup({samples:12}),/Invalid HDRI/);
    await setup({});
    const on=await preview('sphere',false,gloss(.21));
    assert.notEqual(on.url,off.url,'The imported HDRI must change the reflection');
    assert.equal(on.compiled,0,'Switching the environment must reuse the material program');
    await setup({yaw:180});
    const rotated=await preview('sphere',false,gloss(.21));
    assert.notEqual(rotated.url,on.url,'Rotating the panorama must move the highlights');
    await setup({intensity:0});
    const dark=sample((await preview('sphere',false,gloss(.21))).url);
    assert.ok(Math.max(...sample(rotated.url))>Math.max(...dark)+15,'Environment intensity must affect reflection brightness');
    await setup({yaw:180,samples:32});
    const quality=await preview('sphere',false,gloss(.21));
    assert.equal(quality.compiled,0,'Sampling quality must reuse the material program');
    assert.notEqual(quality.url,rotated.url,'Higher reflection quality must change the sample pattern');
    fs.writeFileSync(panorama,directionalHdri(true));
    await assets.native('reimportTexture',{id:sky.id,source:panorama});
    assert.notEqual((await preview('sphere',false,gloss(.21))).url,quality.url,'Reimport must refresh lighting under the same ID');
    await setup({texture:'',intensity:.6,samples:8});
    assert.equal((await preview('sphere',false,gloss(.21))).url,off.url,'Studio must restore the original lighting');
    await choose('Preview shading','lit');
    await until(async()=>/document saved/.test(await status()),'Lit preview did not settle');
    const beforeEnvironmentEvent=await pixels();
    await setup({intensity:0});
    editor.environmentChanged();
    await until(async()=>await pixels()!==beforeEnvironmentEvent,'An open MaterialX preview must refresh after applying environment settings');
    await setup({texture:'',intensity:.6,samples:8});
    await click('Parameters');await click('Add parameter');
    const parameterName='Brick roughness';
    await evaluate(value=>{
      const input=document.querySelector('[aria-label="Parameter name"]');
      input.value=value;
      input.dispatchEvent(new KeyboardEvent('keydown',{key:'Enter',bubbles:true,cancelable:true}));
    },parameterName);
    await until(()=>evaluate(()=>[...document.querySelectorAll('.mxg-node strong')].some(node=>node.textContent==='Brick roughness')),
      'Parameter rename did not reach the graph');
    await link('parameter output out','surface input specular_roughness');
    await link('parameter output out','surface input specular');
    await link('parameter output out','surface input metalness');
    await click('Surface');await click('Set Metallic to 0');await click('Graph');
    await click('Save & Preview');
    await until(async()=>/document saved/.test(await status()),'Shared parameter did not save');
    const parameter=await assets.native('materialxRead',{id:linked.id});
    assert.match(parameter.xml,/uiname="Brick roughness"/);
    assert.equal((parameter.xml.match(/nodename="parameter"/g)||[]).length,2,'Two inputs share one named parameter');
    await click('Surface');
    await choose('Blend Mode','masked');
    await choose('Opacity texture',brick.id);
    await press('Two Sided');
    await click('Save & Preview');
    await until(async()=>/document saved/.test(await status()),'The cutout settings did not save');
    const cutout=await assets.native('materialxRead',{id:linked.id});
    assert.match(cutout.xml,/stratumBlend="masked"/);
    assert.match(cutout.xml,/stratumTwoSided="true"/);
    assert.match(cutout.xml,/name="opacity" type="color3" nodename="stratum_opacity_data"/);
    const cutoutReport=await assets.native('materialxGenerate',{id:linked.id});
    assert.equal(cutoutReport.previewCompatibility.standardSurface,true);
    assert.equal(cutoutReport.renderState.cutoff,.5);
    assert.match(cutoutReport.openGL.fragment,/outAlpha < u_alphaThreshold/);
    await click('Graph');
    if(process.env.STRATUM_MX_TEST_CAPTURE){
      await click('Parameters');
      await choose('Preview shading','lit');
      await until(async()=>/document saved/.test(await status()),'Studio preview did not return');
      await click('Fit');
      await editor.window.webContents.capturePage();
      await delay(300);
      fs.writeFileSync(process.env.STRATUM_MX_TEST_CAPTURE,(await editor.window.webContents.capturePage()).toPNG());
    }
    await world('new',{id:require('node:crypto').randomUUID(),project:project.id,name:'Assignment QA'});
    const first=(await world('create',{name:'Cube',primitive:'cube'})).affected;
    const second=(await world('create',{name:'Sphere',primitive:'sphere'})).affected;
    const assigned=await assets.action('assign',{id:linked.id,entities:[first,second]});
    assert.ok(assigned.entities.every(entity=>entity.components.mesh.materialAsset===linked.id));
    const undone=await world('undo');
    assert.ok(undone.entities.every(entity=>!entity.components.mesh.materialAsset),'One undo restores both meshes');
    editor.window.close();await pending;
    console.log(`PASS ${backend} MaterialX orbit, stage, shared parameter and assignment. Color ${grey} → ${red}, data ${srgb} → ${data}, specular peak ${smooth} → ${rough}.`);
  } finally {
    if (editor.active) editor.window.destroy();
    if (textureEditor.active) textureEditor.window.destroy();
    ipcMain.removeHandler('stratum:mx-editor');
    ipcMain.removeHandler('stratum:texture-editor');
    await bridge.close();
    parent.destroy();
    assert.equal(path.dirname(directory), temp);
    fs.rmSync(directory, {recursive: true, force: true});
  }
}

app.whenReady().then(run).then(() => app.exit(0), error => {
  console.error(error);
  app.exit(1);
});
