'use strict';
const {test}=require('node:test');const assert=require('node:assert/strict');
const ops=import('../src/material-graph-ops.mjs');
const node=(id,type,x,y,value=null)=>({id,type,x,y,value});
const graph=()=>({version:1,nodes:[node('out','Output',600,20),node('a','Constant',20,20,.5),node('b','Reroute',270,20),node('unused','Constant',20,300,.2)],links:[{from:'a',to:'b',pin:'Input'},{from:'b',to:'out',pin:'Base Color'}]});
test('material graph multi-selection, move, align and removal preserve original graph and output',async()=>{
 const {boxSelect,moveNodes,alignNodes,removeNodes}=await ops,g=graph(),before=structuredClone(g);
 assert.deepEqual(boxSelect(g.nodes,{x:0,y:0},{x:480,y:160}),['a','b']);
 const m=moveNodes(g,['a','b'],30,-10);assert.equal(m.nodes[1].x,50);assert.equal(m.nodes[2].y,10);assert.equal(m.nodes[0].x,600);
 const aligned=alignNodes(m,['a','b'],'x');assert.equal(aligned.nodes[1].x,aligned.nodes[2].x);
 const removed=removeNodes(g,['a','out']);assert.ok(removed.nodes.some(n=>n.id==='out'));assert.equal(removed.links.length,1);assert.deepEqual(g,before);
});
test('copy paste remaps only internal links, preserves comments and never duplicates output',async()=>{
 const {copyNodes,pasteNodes,commentBounds,boxSelect}=await ops,g=graph();const b=commentBounds(g.nodes.slice(1,3),{x:0,y:0});g.nodes.push(node('note','Comment',b.x,b.y,{text:'Group',width:b.width,height:b.height}));
 const c=copyNodes(g,['a','b','note','out']);assert.equal(c.nodes.length,3);assert.equal(c.links.length,1);let i=0;const p=pasteNodes(g,c,{x:1000,y:1000},()=>`new${++i}`);
 assert.deepEqual(p.ids,['new1','new2','new3']);assert.deepEqual(p.graph.links.at(-1),{from:'new1',to:'new2',pin:'Input'});assert.equal(p.graph.nodes.at(-1).value.text,'Group');assert.equal(p.graph.nodes.filter(n=>n.type==='Output').length,1);
 assert.ok(!boxSelect(g.nodes,{x:0,y:0},{x:100,y:100}).includes('note'));assert.equal(pasteNodes({...g,nodes:Array(32).fill(g.nodes[0])},c,{x:0,y:0},()=>`x${++i}`),null);
});
test('clean graph retains dependencies, reroutes, output and comments',async()=>{
 const {cleanGraph}=await ops,g=graph();g.nodes.push(node('note','Comment',0,0,{text:'Doc',width:100,height:100}));const cleaned=cleanGraph(g);assert.deepEqual(cleaned.nodes.map(n=>n.id),['out','a','b','note']);assert.deepEqual(cleaned.links,g.links);
});
test('preview queue is single-flight, coalesces pending requests and discards invalidated results',async()=>{
 const {latestRunner}=await ops,started=[],done=[],errors=[],resolvers=[];const flush=()=>new Promise(r=>setImmediate(r));
 const r=latestRunner(v=>{started.push(v);return new Promise(resolve=>resolvers.push(resolve));},v=>done.push(v),e=>errors.push(e));
 r.submit(1);r.submit(2);r.submit(3);assert.deepEqual(started,[1]);resolvers.shift()('one');await flush();assert.deepEqual(started,[1,3]);assert.deepEqual(done,['one']);
 r.invalidate();r.submit(4);resolvers.shift()('stale');await flush();assert.deepEqual(started,[1,3,4]);assert.deepEqual(done,['one']);r.close();resolvers.shift()('closed');await flush();assert.deepEqual(done,['one']);assert.deepEqual(errors,[]);
});
test('inserting a reroute splits one edge atomically without affecting other connections',async()=>{
 const {insertReroute}=await ops,g=graph(),l=g.links[1];const out=insertReroute(g,l,{x:490,y:60},'new');assert.equal(out.nodes.at(-1).type,'Reroute');assert.deepEqual(out.links,[g.links[0],{from:'b',to:'new',pin:'Input'},{from:'new',to:'out',pin:'Base Color'}]);assert.equal(g.links.length,2);assert.equal(insertReroute(g,{...l,from:'wrong'},{x:0,y:0},'new'),null);
});
