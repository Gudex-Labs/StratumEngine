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
const {descriptor} = require('../desktop/hwnd-presentation.cjs');
const {createProject} = require('../desktop/projects.cjs');

const repo = path.resolve(__dirname, '../../..');
const vulkan = process.argv.includes('--vulkan');
const backend = vulkan ? 'Vulkan' : 'OpenGL';
const binary = path.join(repo, 'out/windows-msvc/bin/Release',
  vulkan ? 'StratumEditorBridgeVulkan.exe' : 'StratumEditorBridge.exe');
const build = process.env.STRATUM_MX_TEST_UI || path.join(repo, 'UI/Electron/dist');
const url = pathToFileURL(path.join(build, 'mx-editor.html')).href;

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
  const assets = new Assets(project, bridge, null, null, parent, null);
  class HiddenEditorWindow extends BrowserWindow {show() {}}
  const editor = new MxEditorWindow({BrowserWindow: HiddenEditorWindow, dialog: {
    showMessageBox: async () => ({response: 1}),
  }, url, parent, owner: () => assets});
  ipcMain.handle('stratum:mx-editor', (event, action, args) => editor.action(event, action, args));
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
    const baseline = await until(pixels, 'Native preview did not render');
    await until(() => evaluate(() => !!document.querySelector('.mxg-node[data-category="standard_surface"]')), 'NodeDef catalog did not load');

    await add('ND_image_color4', texture.id);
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
    console.log(`PASS ${backend} MaterialX authoring: packed channels, undo/redo, comment, texture thumbnail, reopen and manual Surface controls`);
  } finally {
    if (editor.active) editor.window.destroy();
    ipcMain.removeHandler('stratum:mx-editor');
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
