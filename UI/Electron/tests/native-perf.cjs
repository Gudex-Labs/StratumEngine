'use strict';
const assert = require('node:assert/strict');
const {execFile} = require('node:child_process');
const {promisify} = require('node:util');
const path = require('node:path');
const {Bridge} = require('./diagnostic-bridge.cjs');

async function memory(pid) {
  const {stdout} = await promisify(execFile)('powershell.exe', [
    '-NoProfile', '-NonInteractive', '-Command',
    'Get-Process -Id ' + pid + ' | Select-Object WorkingSet64,PrivateMemorySize64 | ConvertTo-Json -Compress',
  ], {windowsHide:true});
  return JSON.parse(stdout);
}

function distribution(samples) {
  assert.ok(samples.length && samples.every(n => Number.isFinite(n) && n >= 0));
  const sorted = samples.slice().sort((a,b) => a-b);
  const q = p => sorted[Math.ceil(p * sorted.length) - 1];
  return {p50:q(.5),p95:q(.95),p99:q(.99)};
}

async function run() {
  const executable = path.resolve(process.argv[2]);
  const seconds = Number(process.argv[3] || 30);
  assert.ok(Number.isFinite(seconds) && seconds >= 1 && seconds <= 300);
  const bridge = new Bridge(executable, [], {cwd:path.dirname(executable)});
  try {
    const {gpu,gl} = await bridge.ready;
    const request = () => bridge.request('frame', {
      width:960, height:540, mode:'lit', ortho:false,
      camera:{eye:[-420,-540,305],target:[0,0,58],orthoHalfHeight:305},
      viewport:{up:[0,0,1],fov:51,showGrid:true},
    });
    for (let i=0;i<30;i++) await request();
    const initial = await memory(bridge.child.pid);
    const submit = [], readback = [], nativeRoundTrip = [];
    const start = performance.now();
    let last = 0;
    while (performance.now()-start < seconds * 1000) {
      const frame = await request();
      assert.equal(frame.rgba.length,960*540*4);
      assert.equal(frame.stats.errors,0);
      assert.equal(frame.stats.debugHigh,0);
      assert.ok(frame.stats.frames > last);
      last = frame.stats.frames;
      submit.push(frame.stats.submitMs);
      readback.push(frame.stats.readbackMs);
      nativeRoundTrip.push(frame.nativeRoundTripMs);
      assert.equal(bridge.pending.size,0);
    }
    const elapsedMs = performance.now()-start;
    const final = await memory(bridge.child.pid);
    console.log(JSON.stringify({gpu,gl,extent:[960,540],warmup:30,frames:submit.length,elapsedMs,
      sequentialFramesPerSecond:submit.length*1000/elapsedMs,
      ms:{submit:distribution(submit),readback:distribution(readback),nativeRoundTrip:distribution(nativeRoundTrip)},
      bridgeMemoryBytes:{initial,final}},null,2));
  } finally {
    await bridge.close();
  }
  assert.equal(bridge.child.exitCode,0);
}

run().catch(error => { console.error(error); process.exitCode = 1; });
