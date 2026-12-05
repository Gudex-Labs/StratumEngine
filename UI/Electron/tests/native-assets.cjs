'use strict';
const {Bridge}=require('./diagnostic-bridge.cjs');
const {createProject}=require('../desktop/projects.cjs');
const assert=require('node:assert/strict');
const fs=require('node:fs');
const os=require('node:os');
const path=require('node:path');
const {legacyDescriptor}=require('./legacy-descriptor-fixture.cjs');
const {assertAlbedoFixture}=require('./texture-fixture.cjs');
const defaultSettings={mipmaps:1,filter:2,addressU:1,addressV:1,maxSize:8192,flipGreen:0,anisotropy:1};
function expectedTexture(width,height,format){let bytes=0,w=width,h=height,mipLevels=0;do{bytes+=w*h*(format===3?8:4);mipLevels++;if(w===1&&h===1)break;w=Math.max(1,w>>1);h=Math.max(1,h>>1)}while(true);return {width,height,format,gpuWidth:width,gpuHeight:height,mipLevels,estimatedBytes:bytes,settings:defaultSettings};}

async function run(){
 const exe=path.resolve(process.argv[2]);
 const root=fs.mkdtempSync(path.join(os.tmpdir(),'stratum-asset-qa-'));
 const project=createProject(root,{name:'Asset QA',description:''});
 const other=createProject(root,{name:'Isolated',description:''});
 const b=new Bridge(exe,[],{cwd:path.dirname(exe)});
 const asset=(command,args={})=>b.request('assets',{command,args});
 try{
  await b.ready;
  const bound=await asset('bind',{root:project.root,project:project.id});
  assert.ok(bound.some(item=>item.id==='engine:cube'));
  await assert.rejects(asset('bind',{root:other.root,project:other.id}),/another project/);
  await asset('mkdir',{name:'Props'});
  await asset('mkdir',{name:'Copies'});
  const list=await asset('primitive',{name:'Ball',folder:'Props',primitive:'sphere'});
  const id=list.find(item=>item.path==='Props/Ball.stratumprimitive').id;
  assert.ok(id);
  const moved=await asset('rename',{path:'Props/Ball.stratumprimitive',name:'Ball2.stratumprimitive'});
  assert.equal(moved.find(item=>item.path==='Props/Ball2.stratumprimitive').id,id);
  const movedAgain=await asset('move',{path:'Props/Ball2.stratumprimitive',folder:''});
  assert.equal(movedAgain.find(item=>item.path==='Ball2.stratumprimitive').id,id);
  const copied=await asset('copy',{path:'Ball2.stratumprimitive',folder:'Copies'});
  assert.notEqual(copied.find(item=>item.path==='Copies/Ball2.stratumprimitive').id,id);
  assert.equal((await asset('resolve',{id})).primitive,'sphere');
  await assert.rejects(asset('mkdir',{folder:'../Config',name:'Escaped'}),/Invalid asset path/);
  await assert.rejects(asset('mkdir',{folder:'',name:'COM1'}),/Reserved Windows asset name/);
  const link=path.join(project.root,'Content','Escape');
  fs.symlinkSync(path.join(other.root,'Content'),link,'junction');
  try{
   await assert.rejects(asset('mkdir',{folder:'Escape',name:'Escaped'}),/regular asset directory/);
   assert.ok(!(await asset('list')).some(item=>item.path==='Escape'));
  }finally{fs.rmdirSync(link);}
  const cube=await b.request('thumbnail',{primitive:'cube'});
  const sphere=await b.request('thumbnail',{primitive:'sphere'});
  assert.ok(cube.url.startsWith('data:image/bmp;base64,'));
  assert.notEqual(cube.url,sphere.url);
  const bmp=Buffer.from(cube.url.split(',')[1],'base64');
  assert.equal(bmp.toString('ascii',0,2),'BM');
  assert.equal(bmp.readUInt32LE(18),96);
  assert.ok(new Set(bmp.subarray(54)).size>8);
  const trashed=await asset('trash',{path:'Ball2.stratumprimitive'});
  assert.ok(trashed.some(item=>item.id===id&&item.missing));
  await assert.rejects(asset('resolve',{id}),/missing/);
  const large=path.join(project.root,'Content','Bulk');
  fs.mkdirSync(large);
  for(let i=0;i<1000;i++)fs.writeFileSync(path.join(large,'asset-'+i+'.txt'),'');
  const bulk=(await asset('list')).filter(item=>item.path.startsWith('Bulk/')&&!item.missing);
  assert.equal(bulk.length,1000);
  assert.equal(new Set(bulk.map(item=>item.id)).size,1000);
  const brush=(await asset('brush',{name:'Wedge',primitive:'wedge'})).find(item=>item.path==='Wedge.stratumbrush');
  assert.equal((await asset('resolve',{id:brush.id})).brush.primitive,'wedge');
  const props={preset:'brick',tint:[.25,.5,.75]};
  const mat=await legacyDescriptor(project,asset,'Props/Brick.stratummaterial',props,{create:true});
  assert.deepEqual(mat.material,props);
  assert.deepEqual((await asset('resolve',{id:mat.id})).material,props);
  await assert.rejects(asset('material',{name:'Brick',folder:'Props',material:props}));
  await assert.rejects(asset('material',{name:'Escaped',folder:'../Config',material:props}));
  await assert.rejects(asset('updateMaterial',{id:mat.id,material:{preset:'brick',tint:[1,2,0]}}),/retired/);
  assert.deepEqual((await asset('resolve',{id:mat.id})).material,props);
  const modified={preset:'steel',tint:[.75,.5,.25]};
  assert.equal((await legacyDescriptor(project,asset,mat.path,modified)).id,mat.id);
  const renamed=await asset('rename',{path:mat.path,name:'Metal.stratummaterial'});
  assert.equal(renamed.find(item=>item.path==='Props/Metal.stratummaterial').id,mat.id);
  assert.deepEqual((await asset('resolve',{id:mat.id})).material,modified);
  const world=(command,args={})=>b.request('world',{command,args});
  await world('new',{id:require('node:crypto').randomUUID(),project:project.id,name:'Material QA'});
  const idMesh=(await world('create',{name:'Material cube',primitive:'cube'})).affected;
  const initial=(await world('get')).entities.find(e=>e.id===idMesh).components.mesh;
  const {Assets}=require('../desktop/assets.cjs');
  const client=new Assets(project,b,{action:world},null,null,null);
  const frame=()=>b.request('frame',{width:480,height:270,mode:'lit',ortho:false,previewLighting:true,shadowSize:0,sky:false,aa:'off',camera:{eye:[-250,-250,180],target:[0,0,0],orthoHalfHeight:180},viewport:{up:[0,0,1],fov:51,showGrid:false}});
  const digest=f=>require('node:crypto').createHash('sha256').update(f.rgba).digest('hex');
  const firstFrame=await frame();assert.equal(firstFrame.stats.errors,0);
  const beforeHover=await world('get'),beforeExport=await world('export');
  assert.deepEqual(await world('materialPreview',{id:idMesh,preset:modified.preset,tint:[...modified.tint,1]}),{accepted:true,changed:true});
  const hoveredFrame=await frame();assert.notEqual(digest(hoveredFrame),digest(firstFrame),'Hover must change actual OpenGL pixels before drop');
  assert.deepEqual(await world('get'),beforeHover);assert.deepEqual(await world('export'),beforeExport);
  await world('materialPreview');assert.equal(digest(await frame()),digest(firstFrame),'Cancelled hover restores actual pixels');
  const assigned=await client.action('assign',{id:mat.id,entity:idMesh});
  assert.deepEqual(assigned.entities.find(e=>e.id===idMesh).components.mesh,{...initial,previewMaterial:'steel',tint:[.75,.5,.25,1],materialAsset:mat.id});
  const materialFrame=await frame();assert.equal(materialFrame.stats.errors,0);
  assert.notEqual(digest(materialFrame),digest(firstFrame),'Assigned asset must change actual pixels');
  assert.deepEqual((await world('undo')).entities.find(e=>e.id===idMesh).components.mesh,initial);
  assert.equal(digest(await frame()),digest(firstFrame));
  assert.equal((await world('redo')).entities.find(e=>e.id===idMesh).components.mesh.previewMaterial,'steel');
  const {scene:materialScene}=await world('export');
  const reloaded=await world('load',{project:project.id,scene:materialScene});
  assert.equal(reloaded.entities[0].components.mesh.previewMaterial,'steel');
  assert.equal(digest(await frame()),digest(materialFrame));
  const png=path.resolve(__dirname,'../../../tests/fixtures/textures/Stage12-Albedo.png');
  const jpg=path.resolve(__dirname,'../../../tests/fixtures/textures/Stage12-Albedo.jpg');
  const texture=(await asset('importTexture',{folder:'Props',source:png})).find(item=>item.path==='Props/Stage12-Albedo.stratumtexture');
  assert.ok(texture&&!texture.error&&texture.kind==='texture');
  assert.equal(texture.bytes,20+128*128*4);
  assert.deepEqual(texture.texture,expectedTexture(128,128,1));
  const original=fs.readFileSync(path.join(project.root,'Content',texture.path));
  assertAlbedoFixture(original,'PNG',4);
  assert.equal((await asset('textureThumbnail',{id:texture.id})).length,64*64*6);
  await assert.rejects(asset('importTexture',{folder:'Props',source:png}));
  assert.deepEqual(fs.readFileSync(path.join(project.root,'Content',texture.path)),original);
  const badImage=path.join(root,'Bad.png');fs.writeFileSync(badImage,'not a PNG');
  await assert.rejects(asset('importTexture',{folder:'Props',source:badImage}));
  assert.ok(!fs.existsSync(path.join(project.root,'Content','Props','Bad.stratumtexture')));
  const jpeg=(await asset('importTexture',{folder:'Copies',source:jpg})).find(item=>item.path==='Copies/Stage12-Albedo.stratumtexture');assert.ok(jpeg&&!jpeg.error);
  assertAlbedoFixture(fs.readFileSync(path.join(project.root,'Content',jpeg.path)),'JPEG',16);
  console.log('PASS PNG/JPEG decoded RGBA, bottom-up orientation and opaque alpha');
  // 3x2 TGA with straight alpha, top-down rows and distinct colors.
  const tga=Buffer.alloc(18+3*2*4);
  tga[2]=2;tga.writeUInt16LE(3,12);tga.writeUInt16LE(2,14);tga[16]=32;tga[17]=0x28;
  for(let i=0;i<6;i++)tga.set(i<3?[30,20,10,64]:[70,60,50,200],18+4*i);
  const tgaPath=path.join(root,'Data.tga');fs.writeFileSync(tgaPath,tga);
  const data=(await asset('importTexture',{folder:'Copies',source:tgaPath,linear:true})).find(item=>item.path==='Copies/Data.stratumtexture');
  assert.deepEqual(data.texture,expectedTexture(3,2,2));
  const dataPath=path.join(project.root,'Content',data.path),dataBytes=fs.readFileSync(dataPath);
  assert.deepEqual(Array.from(dataBytes.subarray(20,24)),[50,60,70,200]);
  assert.deepEqual(Array.from(dataBytes.subarray(32,36)),[10,20,30,64]);
  const edited={...defaultSettings,mipmaps:0,filter:0,addressU:2,addressV:0,flipGreen:1,anisotropy:4};
  const rawPreview=await asset('inspectTexture',{id:data.id,mip:0,channel:0});assert.deepEqual([rawPreview.width,rawPreview.height],[3,2]);assert.equal(rawPreview.rgba,dataBytes.subarray(20).toString('hex'));
  const alpha=await asset('inspectTexture',{id:data.id,mip:0,channel:4});assert.equal(alpha.rgba.slice(0,8),'c8c8c8ff');
  const unsaved=await asset('inspectTexture',{id:data.id,settings:edited,format:2,mip:0,channel:0});assert.equal(unsaved.rgba.slice(0,8),'32c346c8');assert.deepEqual(fs.readFileSync(dataPath),dataBytes,'Inspection must not modify original');
  const saved=(await asset('updateTextureSettings',{id:data.id,settings:edited,format:2})).find(x=>x.id===data.id);assert.deepEqual(saved.texture.settings,edited);assert.equal(saved.texture.mipLevels,1);assert.equal(saved.texture.estimatedBytes,24);
  const v3=fs.readFileSync(dataPath);assert.equal(v3.toString('ascii',0,8),'STRTEX03');assert.deepEqual(v3.subarray(48),dataBytes.subarray(20));
  await assert.rejects(asset('inspectTexture',{id:data.id,mip:1,channel:0}),/mip/i);
  await assert.rejects(asset('updateTextureSettings',{id:data.id,settings:{...edited,maxSize:3},format:2}),/settings/i);assert.deepEqual(fs.readFileSync(dataPath),v3);
  const same=(await asset('reimportTexture',{id:data.id,source:tgaPath})).find(x=>x.id===data.id);assert.deepEqual(same.texture.settings,edited);
  assert.equal((await asset('inspectTexture',{id:data.id,mip:0,channel:0})).rgba,unsaved.rgba);
  // Revert and reimport to v2 before exercising original fixture assertions.
  await asset('updateTextureSettings',{id:data.id,settings:defaultSettings,format:2});await asset('reimportTexture',{id:data.id,source:tgaPath});assert.deepEqual(fs.readFileSync(dataPath),dataBytes);
  console.log('PASS non-destructive Texture v3 settings, RGBA/Alpha preview, Flip Green, invalid settings and stable reimport');
  await assert.rejects(asset('reimportTexture',{id:data.id,source:badImage}));
  assert.deepEqual(fs.readFileSync(dataPath),dataBytes);
  const refreshed=(await asset('reimportTexture',{id:data.id,source:png})).find(item=>item.id===data.id);
  assert.equal(refreshed.path,data.path);assert.deepEqual(refreshed.texture,expectedTexture(128,128,2));

  const hdrPath=path.join(root,'Radiance.hdr');
  fs.writeFileSync(hdrPath,Buffer.concat([Buffer.from('#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 1 +X 2\n'),Buffer.from([128,0,0,130,0,128,0,130])]));
  const hdr=(await asset('importTexture',{folder:'Copies',source:hdrPath})).find(item=>item.path==='Copies/Radiance.stratumtexture');
  assert.deepEqual(hdr.texture,expectedTexture(2,1,3));
  const hdrBytes=fs.readFileSync(path.join(project.root,'Content',hdr.path));
  assert.ok(Math.abs(hdrBytes.readUInt16LE(20)-0x4000)<=4,'HDR components above one must survive import');

  const bitmap=Buffer.alloc(62);bitmap.write('BM');bitmap.writeUInt32LE(bitmap.length,2);
  bitmap.writeUInt32LE(54,10);bitmap.writeUInt32LE(40,14);bitmap.writeUInt32LE(2,18);bitmap.writeUInt32LE(1,22);
  bitmap.writeUInt16LE(1,26);bitmap.writeUInt16LE(24,28);bitmap.writeUInt32LE(8,34);bitmap.set([3,2,1,6,5,4],54);
  const bmpPath=path.join(root,'Bitmap.bmp');fs.writeFileSync(bmpPath,bitmap);
  const bmpAsset=(await asset('importTexture',{folder:'Copies',source:bmpPath})).find(item=>item.path==='Copies/Bitmap.stratumtexture');
  assert.deepEqual(Array.from(fs.readFileSync(path.join(project.root,'Content',bmpAsset.path)).subarray(20)),[1,2,3,255,4,5,6,255]);

  const compressed=Buffer.alloc(136);compressed.write('DDS ');compressed.writeUInt32LE(124,4);
  compressed.writeUInt32LE(0x81007,8);compressed.writeUInt32LE(4,12);compressed.writeUInt32LE(4,16);compressed.writeUInt32LE(8,20);
  compressed.writeUInt32LE(32,76);compressed.writeUInt32LE(4,80);compressed.write('DXT1',84);
  compressed.writeUInt32LE(0x1000,108);compressed.writeUInt16LE(0xf800,128);compressed.writeUInt16LE(0x07e0,130);
  const ddsPath=path.join(root,'Compressed.dds');fs.writeFileSync(ddsPath,compressed);
  const ddsAsset=(await asset('importTexture',{folder:'Copies',source:ddsPath})).find(item=>item.path==='Copies/Compressed.stratumtexture');
  assert.deepEqual(ddsAsset.texture,expectedTexture(4,4,1));
  const block=fs.readFileSync(path.join(project.root,'Content',ddsAsset.path)).subarray(20);
  for(let i=0;i<block.length;i+=4)assert.deepEqual(Array.from(block.subarray(i,i+4)),[255,0,0,255]);
  console.log('PASS DirectXTex rectangular Texture v2, straight alpha, linear data, stable-ID reimport and HDR values');
  console.log('PASS DirectXTex BMP and native decode of BC1-compressed DDS payload');

  // Native MaterialX documents, real upstream ShaderGen and stable registry IDs.
  const createdMX=await client.action('createMaterialX',{folder:'Props'});
  const mxAsset=createdMX.items.find(x=>x.id===createdMX.id);
  assert.equal(mxAsset.kind,'materialx');assert.equal(mxAsset.path,'Props/NewMaterial.mtlx');
  const secondMX=await asset('createMaterialX',{folder:'Props'});assert.notEqual(secondMX.id,createdMX.id);
  assert.equal(secondMX.items.find(x=>x.id===secondMX.id).path,'Props/NewMaterial_1.mtlx');
  await assert.rejects(asset('createMaterialX',{folder:'../Config'}),/Invalid asset path/);
  const catalog=await asset('materialxCatalog',{offset:0,count:16});assert.ok(catalog.total>100);assert.equal(catalog.items.length,16);
  const renamedMX=await asset('rename',{path:mxAsset.path,name:'StandardSurface.mtlx'});assert.equal(renamedMX.find(x=>x.id===mxAsset.id).path,'Props/StandardSurface.mtlx');
  await assert.rejects(asset('rename',{path:'Props/StandardSurface.mtlx',name:'StandardSurface.txt'}),/retain .mtlx/);
  const document=await asset('materialxRead',{id:mxAsset.id});assert.equal(document.nodeCount,2);assert.match(document.xml,/standard_surface/);
  const normalCopy=(await asset('copy',{path:data.path,folder:'Props'})).find(x=>x.path==='Props/Data.stratumtexture');
  assert.ok(normalCopy&&normalCopy.id!==data.id);
  const authored=`<materialx version="1.39">
   <image name="base_tex" type="color3"><input name="file" type="filename" value="${texture.id}"/></image>
   <image name="rough_tex" type="float"><input name="file" type="filename" value="${data.id}"/></image>
   <image name="normal_tex" type="vector3"><input name="file" type="filename" value="${normalCopy.id}"/></image>
   <normalmap name="normal_map" type="vector3"><input name="in" type="vector3" nodename="normal_tex"/><input name="scale" type="float" value="0.8"/></normalmap>
   <standard_surface name="surface" type="surfaceshader"><input name="base_color" type="color3" nodename="base_tex"/><input name="specular_roughness" type="float" nodename="rough_tex"/><input name="normal" type="vector3" nodename="normal_map"/></standard_surface>
   <surfacematerial name="material" type="material"><input name="surfaceshader" type="surfaceshader" nodename="surface"/></surfacematerial></materialx>`;
  const sceneBeforeMX=await world('export');
  const savedMX=await asset('materialxSave',{id:mxAsset.id,expectedXml:document.originalXml,xml:authored});assert.equal(savedMX.id,mxAsset.id);
  const reopenedMX=await asset('materialxRead',{id:mxAsset.id});assert.deepEqual(reopenedMX.textures,[texture.id,data.id,normalCopy.id].sort());
  const mxReport=await asset('materialxGenerate',{id:mxAsset.id});assert.equal(mxReport.execution,'not-executed');
  for(const backend of ['openGL','vulkan']){
   const report=mxReport[backend],ports=report.fragmentInterface.uniforms.flatMap(x=>x.ports);
   for(const [variable,id] of [['base_tex_file',texture.id],['rough_tex_file',data.id],['normal_tex_file',normalCopy.id]])assert.ok(ports.some(p=>p.variable===variable&&p.type==='filename'&&p.value===id));
   assert.match(report.fragment,/mx_normalmap/);
  }
  // Render upstream ShaderGen, not a descriptor. Solid maps isolate each independent input.
  function solidTga(name,rgb){
   const bytes=Buffer.alloc(18+4*4*4);bytes[2]=2;bytes.writeUInt16LE(4,12);bytes.writeUInt16LE(4,14);bytes[16]=32;bytes[17]=0x28;
   for(let i=18;i<bytes.length;i+=4)bytes.set([rgb[2],rgb[1],rgb[0],255],i);
   const file=path.join(root,name+'.tga');fs.writeFileSync(file,bytes);return file;
  }
  const mapNames=['MX-Color','MX-Roughness','MX-Normal'];
  const mapColors=[[220,30,10],[120,120,120],[128,128,255]];
  const mapIds=[];
  for(let i=0;i<mapNames.length;i++){
   const source=solidTga(mapNames[i],mapColors[i]);
   const imported=(await asset('importTexture',{folder:'Copies',source,linear:i!==0})).find(x=>x.path==='Copies/'+mapNames[i]+'.stratumtexture');
   assert.ok(imported&&!imported.error);mapIds.push(imported.id);
  }
  const renderDoc=await asset('materialxRead',{id:secondMX.id});
  const renderXml=authored.replace(texture.id,mapIds[0]).replace(data.id,mapIds[1]).replace(normalCopy.id,mapIds[2]).replace('<input name="normal" type="vector3" nodename="normal_map"/>','<input name="normal" type="vector3" nodename="normal_map"/><input name="metalness" type="float" value="0.7"/>');
  await asset('materialxSave',{id:secondMX.id,expectedXml:renderDoc.originalXml,xml:renderXml});
  const baselineScene=digest(await frame());
  async function mxPreview(primitive='sphere',camera){
   const out=await b.request('materialThumbnail',{primitive,materialx:secondMX.id,...(camera?{camera}:{})});
   assert.equal(out.execution,'materialx');assert.equal(out.backend,'OpenGL');assert.equal(out.width,192);assert.equal(out.height,192);
   const pixels=Buffer.from(out.url.split(',')[1],'base64');assert.equal(pixels.readUInt32LE(18),192);assert.equal(pixels.length,54+192*192*3);
   return {pixels,compiled:out.compiled};
  }
  function pixelDiff(a,b){let count=0;for(let i=54;i<a.length;i+=3)if(Math.max(Math.abs(a[i]-b[i]),Math.abs(a[i+1]-b[i+1]),Math.abs(a[i+2]-b[i+2]))>=3)count++;return count;}
  const firstMX=await mxPreview();assert.equal(firstMX.compiled,1);
  const center=54+3*(96*192+96);assert.ok(firstMX.pixels[center+2]>firstMX.pixels[center]+15,'Red albedo should dominate the center');
  const repeatMX=await mxPreview();assert.equal(repeatMX.compiled,0);assert.deepEqual(repeatMX.pixels,firstMX.pixels);
  let previous=firstMX.pixels;const changes=[];
  for(const [i,rgb,min] of [[0,[10,30,220],200],[1,[245,245,245],20],[2,[220,128,200],200]]){
   const source=solidTga(mapNames[i],rgb);await asset('reimportTexture',{id:mapIds[i],source});
   const next=await mxPreview();assert.equal(next.compiled,0,'Texture reimport must not relink program');
   const diff=pixelDiff(previous,next.pixels);assert.ok(diff>min,`MaterialX map ${i} changed only ${diff} pixels`);changes.push(diff);
   if(i===0)assert.ok(next.pixels[center]>next.pixels[center+2]+15,'Blue albedo should dominate the center');
   previous=next.pixels;
  }
  const mxCube=await mxPreview('cube'),mxPlane=await mxPreview('plane');assert.ok(pixelDiff(mxCube.pixels,mxPlane.pixels)>200);assert.equal(mxCube.compiled,0);assert.equal(mxPlane.compiled,0);
  const rotated=await mxPreview('cube',{yaw:-90,pitch:30,distance:350,panX:0,panY:0,lightYaw:-130,background:.03});assert.equal(rotated.compiled,0);assert.ok(pixelDiff(mxCube.pixels,rotated.pixels)>200);
  await assert.rejects(b.request('materialThumbnail',{primitive:'cube',materialx:secondMX.id,fragment:'void main(){}'}),/MaterialX asset ID/);
  await assert.rejects(b.request('materialThumbnail',{primitive:'cube',materialx:'invalid'}));
  assert.deepEqual((await mxPreview('cube')).pixels,mxCube.pixels,'Rejected calls must not corrupt active preview');
  assert.equal(digest(await frame()),baselineScene,'MaterialX preview must not mutate legacy scene rendering');
  assert.deepEqual(await world('export'),sceneBeforeMX);
  console.log('PASS native MaterialX OpenGL ShaderGen, independent map pixel changes, camera, cache, rejection and World isolation',changes);
  // No direct illumination on the +X face with a light pointing toward -X.
  // A diffuse-only, non-emissive surface must receive light from the HDR environment.
  const iblXml=`<materialx version="1.39"><standard_surface name="surface" type="surfaceshader"><input name="base_color" type="color3" value="0.6, 0.6, 0.6"/><input name="specular" type="float" value="0"/><input name="metalness" type="float" value="0"/></standard_surface><surfacematerial name="material" type="material"><input name="surfaceshader" type="surfaceshader" nodename="surface"/></surfacematerial></materialx>`;
  const previousIBLDoc=await asset('materialxRead',{id:secondMX.id});
  await asset('materialxSave',{id:secondMX.id,expectedXml:previousIBLDoc.originalXml,xml:iblXml});
  const ibl=await mxPreview('cube',{yaw:0,pitch:0,distance:350,panX:0,panY:0,lightYaw:180,background:0});
  const iblRGB=[ibl.pixels[center+2],ibl.pixels[center+1],ibl.pixels[center]];
  assert.ok(Math.min(...iblRGB)>25,`MaterialX indirect diffuse lighting missing: ${iblRGB}`);
  const metallicIBL=iblXml.replace('name="metalness" type="float" value="0"','name="metalness" type="float" value="1"').replace('name="specular" type="float" value="0"','name="specular" type="float" value="1"');
  const diffuseIBLDoc=await asset('materialxRead',{id:secondMX.id});
  await asset('materialxSave',{id:secondMX.id,expectedXml:diffuseIBLDoc.originalXml,xml:metallicIBL});
  const metalIBL=await mxPreview('cube',{yaw:0,pitch:0,distance:350,panX:0,panY:0,lightYaw:180,background:0});
  const metalRGB=[metalIBL.pixels[center+2],metalIBL.pixels[center+1],metalIBL.pixels[center]];
  assert.ok(Math.min(...metalRGB)>25&&pixelDiff(ibl.pixels,metalIBL.pixels)>100,`MaterialX metallic environment response missing: ${metalRGB}`);
  console.log('PASS MaterialX OpenGL HDR specular environment on face without direct light',metalRGB);
  const currentIBLDoc=await asset('materialxRead',{id:secondMX.id});
  await asset('materialxSave',{id:secondMX.id,expectedXml:currentIBLDoc.originalXml,xml:previousIBLDoc.originalXml});
  console.log('PASS MaterialX OpenGL HDR diffuse irradiance on face without direct light',iblRGB);

  const mxPath=path.join(project.root,'Content','Props','StandardSurface.mtlx');
  const mxBytes=fs.readFileSync(mxPath,'utf8');
  await assert.rejects(asset('materialxSave',{id:mxAsset.id,expectedXml:document.originalXml,xml:authored}),/changed on disk/);
  await assert.rejects(asset('materialxSave',{id:mxAsset.id,expectedXml:mxBytes,xml:authored.replace(texture.id,'../secret.png')}),/texture asset ID/);
  await assert.rejects(asset('materialxSave',{id:mxAsset.id,expectedXml:mxBytes,xml:authored.replace(texture.id,other.id+':1')}),/another project/);
  assert.equal(fs.readFileSync(mxPath,'utf8'),mxBytes);assert.deepEqual(await world('export'),sceneBeforeMX);
  const movedMX=await asset('move',{path:'Props/StandardSurface.mtlx',folder:'Copies'});assert.equal(movedMX.find(x=>x.id===mxAsset.id).path,'Copies/StandardSurface.mtlx');
  assert.equal((await asset('materialxRead',{id:mxAsset.id})).originalXml,mxBytes);
  console.log('PASS native MaterialX asset create/list/rename/move, XML round-trip, independent textures, ShaderGen and atomic rejection');

  // Native authoring endpoints from the retired compiler must not mutate resources.
  const legacyGraph={version:1,nodes:[{id:'out',type:'Output',x:0,y:0,value:null}],links:[]};
  for(const command of ['compileMaterialGraph','compileShaderGraph','importMaterialX','exportMaterialX'])
   await assert.rejects(asset(command,{graph:legacyGraph}),/Legacy graph authoring retired/);
  await assert.rejects(asset('material',{name:'Retired',graph:legacyGraph}),/Legacy graph authoring retired/);
  const legacyMaterialPath=path.join(project.root,'Content','Copies','Legacy.stratummaterial');
  const legacyMaterialBytes=JSON.stringify({format:'StratumMaterial',version:2,material:{preset:'none',tint:[1,1,1],texture:texture.id},graph:legacyGraph});
  fs.writeFileSync(legacyMaterialPath,legacyMaterialBytes);
  const legacyMaterial=(await asset('list')).find(x=>x.path==='Copies/Legacy.stratummaterial');
  assert.equal(legacyMaterial.legacyGraphRetired,true);
  assert.equal((await asset('resolve',{id:legacyMaterial.id})).legacyGraphRetired,true);
  await assert.rejects(asset('updateMaterial',{id:legacyMaterial.id,material:{preset:'none',tint:[0,0,0]}}),/retired/);
  assert.equal(fs.readFileSync(legacyMaterialPath,'utf8'),legacyMaterialBytes);
  console.log('PASS retired graph endpoints, read-only v2 compatibility and byte preservation');
  const importedMaterial=await legacyDescriptor(project,asset,'ImageMaterial.stratummaterial',{preset:'none',tint:[1,1,1],texture:texture.id},{create:true});
  const currentId=reloaded.entities[0].id;
  const stableMeshId=reloaded.entities[0].stableId;
  assert.ok(Number.isSafeInteger(stableMeshId)&&stableMeshId>0);
  // Same preset and tint as the textured material, so a procedural material
  // or tint change alone cannot satisfy the rendered-pixel assertion.
  const control=await legacyDescriptor(project,asset,'ImageControl.stratummaterial',{preset:'none',tint:[1,1,1]},{create:true});
  await client.action('assign',{id:control.id,entity:currentId});
  const beforeImported=await frame();assert.equal(beforeImported.stats.errors,0);
  await client.action('assign',{id:importedMaterial.id,entity:currentId});
  const withImported=await frame();assert.notEqual(digest(beforeImported),digest(withImported),'Imported image must change actual GPU pixels');
  assert.equal(withImported.stats.errors,0);
  await world('undo');assert.equal(digest(await frame()),digest(beforeImported));
  await world('redo');assert.equal(digest(await frame()),digest(withImported));
  // A second image has deliberately different content, not merely JPEG compression.
  // This catches the case where both IDs render the same diagnostic checkerboard.
  const cyanPath=path.resolve(__dirname,'../../../tests/fixtures/textures/Stage12-Cyan.png');
  const cyan=(await asset('importTexture',{folder:'Copies',source:cyanPath})).find(item=>item.path==='Copies/Stage12-Cyan.stratumtexture');
  assert.ok(cyan&&!cyan.error);
  const cyanBytes=fs.readFileSync(path.join(project.root,'Content',cyan.path));
  assert.equal(cyanBytes.length,20+256*256*4);assert.equal(cyanBytes.toString('ascii',0,8),'STRTEX02');
  for(let i=20;i<cyanBytes.length;i+=4)assert.ok(Math.abs(cyanBytes[i]-30)<=4&&Math.abs(cyanBytes[i+1]-200)<=4&&Math.abs(cyanBytes[i+2]-190)<=4&&cyanBytes[i+3]===255,'Cyan fixture RGBA mismatch');
  const cyanMaterial=await legacyDescriptor(project,asset,'CyanMaterial.stratummaterial',{preset:'none',tint:[1,1,1],texture:cyan.id},{create:true});
  await client.action('assign',{id:cyanMaterial.id,entity:currentId});
  const withCyan=await frame();assert.equal(withCyan.stats.errors,0);
  assert.notEqual(digest(withCyan),digest(withImported),'Two different imported albedos must produce different actual GPU pixels');
  assert.notEqual(digest(withCyan),digest(beforeImported),'Cyan albedo must differ from untextured control');
  fs.writeFileSync(path.join(project.root,'Content','Copies','Legacy.stratumtexture'),Buffer.concat([Buffer.from('STRTEX01'),cyanBytes.subarray(20)]));
  const legacy=(await asset('list')).find(item=>item.path==='Copies/Legacy.stratumtexture');
  assert.deepEqual(legacy.texture,expectedTexture(256,256,1));
  assert.equal(await asset('textureThumbnail',{id:legacy.id}),await asset('textureThumbnail',{id:cyan.id}));
  await world('undo');assert.equal(digest(await frame()),digest(withImported));
  const beforeReimportWorld=await world('get');
  const custom={...defaultSettings,maxSize:32,mipmaps:0,filter:0,addressU:2,addressV:0,flipGreen:1};
  const limited=(await asset('updateTextureSettings',{id:texture.id,settings:custom,format:2})).find(x=>x.id===texture.id);
  assert.deepEqual([limited.texture.gpuWidth,limited.texture.gpuHeight,limited.texture.mipLevels],[32,32,1]);
  const changedSettingsFrame=await frame();assert.equal(changedSettingsFrame.stats.errors,0);assert.notEqual(digest(changedSettingsFrame),digest(withImported),'Texture settings must change linked GPU pixels');
  await asset('updateTextureSettings',{id:texture.id,settings:defaultSettings,format:1});assert.equal(digest(await frame()),digest(withImported),'Restored texture settings must restore pixels');
  assert.deepEqual(await world('get'),beforeReimportWorld);
  console.log('PASS native OpenGL texture settings, resized data, linked pixels, restore and World isolation');
  await asset('reimportTexture',{id:texture.id,source:cyanPath});
  assert.equal(digest(await frame()),digest(withCyan),'Reimport must refresh the GPU resource used by an existing assignment');
  await asset('reimportTexture',{id:texture.id,source:png});
  assert.equal(digest(await frame()),digest(withImported));
  assert.deepEqual(await world('get'),beforeReimportWorld,'Reimport must preserve the World document and assignment');
  const textureScene=(await world('export')).scene;
  await asset('rename',{path:texture.path,name:'Renamed.stratumtexture'});
  assert.equal(digest(await frame()),digest(withImported),'Texture rename preserves stable ID');
  const reopened=await world('load',{project:project.id,scene:textureScene});
  // Loading a level advances the generation of all runtime entity handles.
  // Reacquire the same serialized entity by its stable ID, not array position.
  const reopenedMesh=reopened.entities.find(e=>e.stableId===stableMeshId);
  assert.ok(reopenedMesh,'The serialized mesh must survive level reload');
  const reopenedId=reopenedMesh.id;
  assert.notEqual(reopenedId,currentId,'Level reload must invalidate prior entity handles');
  assert.equal(reopenedMesh.components.mesh.texture,texture.id);assert.equal(digest(await frame()),digest(withImported));
  const deleted=await asset('trash',{path:'Props/Renamed.stratumtexture'});
  assert.ok(deleted.some(item=>item.id===texture.id&&item.missing));
  await assert.rejects(asset('resolve',{id:texture.id}),/missing/i);
  await assert.rejects(asset('textureThumbnail',{id:texture.id}),/missing/i);
  const fallback=await frame();assert.equal(fallback.stats.errors,0);
  assert.notEqual(digest(fallback),digest(withImported),'Missing resource must not crash or retain stale texture');
  assert.notEqual(digest(fallback),digest(withCyan),'Fallback must differ from second imported albedo');
  assert.notEqual(digest(fallback),digest(beforeImported),'Missing resource must show a diagnostic texture, not an untextured material');
  assert.equal(digest(await frame()),digest(fallback),'Missing fallback remains stable');
  const restorePath=path.join(root,'Renamed.png');fs.copyFileSync(png,restorePath);
  const restoredTexture=(await asset('importTexture',{folder:'Props',source:restorePath})).find(item=>item.path==='Props/Renamed.stratumtexture'&&!item.missing);
  assert.equal(restoredTexture.id,texture.id,'Restoring the same asset path preserves its tombstone ID');
  assert.equal(digest(await frame()),digest(withImported),'Restoring resource invalidates the negative texture cache');
  console.log('PASS PNG/JPEG import, native albedo pixels, texture ID, undo/redo, rename, reload and missing fallback');
  // Read-only legacy v2 material retains the saved descriptor and stable ID.
  await assert.rejects(client.action('assign',{id:legacyMaterial.id,entity:currentId}),/Unknown or stale entity handle/);
  await client.action('assign',{id:legacyMaterial.id,entity:reopenedId});
  assert.equal(digest(await frame()),digest(withImported));
  const linkedBefore=await world('get');
  await asset('rename',{path:legacyMaterial.path,name:'RenamedLegacy.stratummaterial'});
  assert.equal(digest(await frame()),digest(withImported));
  assert.deepEqual(await world('get'),linkedBefore);
  await client.action('assign',{id:importedMaterial.id,entity:reopenedId});
  const descriptorBefore=await world('get');
  assert.equal((await legacyDescriptor(project,asset,importedMaterial.path,{preset:'none',tint:[1,1,1],texture:cyan.id})).id,importedMaterial.id);
  assert.equal(digest(await frame()),digest(withCyan));
  assert.deepEqual(await world('get'),descriptorBefore);
  console.log('PASS saved descriptor refresh and read-only legacy link without scene edits');
  const preview=async (material,primitive='sphere',camera)=>{
   const result=await b.request('materialThumbnail',{primitive,material,...(camera?{camera}:{})});
   const {url}=require('./material-preview-contract.cjs').validateMaterialPreview(result);assert.equal(result.backend,'OpenGL');
   assert.ok(url.startsWith('data:image/bmp;base64,'));const bmp=Buffer.from(url.split(',')[1],'base64');
   assert.equal(bmp.toString('ascii',0,2),'BM');assert.equal(bmp.readUInt32LE(18),192);assert.equal(bmp.readUInt32LE(22),192);assert.equal(bmp.length,54+192*192*3);
   return require('node:crypto').createHash('sha256').update(bmp).digest('hex');
  };
  const worldBeforePreview=await world('get');
  const imported={preset:'none',tint:[1,1,1],texture:texture.id};
  const tinted={preset:'none',tint:[1,1,1],texture:cyan.id};
  await assert.rejects(b.request('materialThumbnail',{primitive:'cube',graph:legacyGraph}),/Legacy graph authoring retired/);
  const sampleA=await preview(imported),sampleB=await preview(tinted);assert.notEqual(sampleA,sampleB,'Material editor previews must sample actual different texture pixels');
  assert.notEqual(await preview(imported,'cube'),sampleA,'Native preview shape must alter image');
  assert.notEqual(await preview({preset:'none',tint:[1,0,0]}),await preview({preset:'none',tint:[0,0,1]}),'Native preview honors tint');
  const camera={yaw:-130,pitch:32,distance:350,panX:0,panY:0,lightYaw:-140,background:.03};
  const cameraA=await preview(imported,'cube',camera);
  assert.notEqual(await preview(imported,'cube',{...camera,yaw:30}),cameraA,'Orbit must change rendered native pixels');
  assert.notEqual(await preview(imported,'cube',{...camera,distance:650}),cameraA,'Zoom must change rendered native pixels');
  assert.notEqual(await preview(imported,'cube',{...camera,panX:50}),cameraA,'Pan must change rendered native pixels');
  assert.notEqual(await preview(imported,'cube',{...camera,background:.2}),cameraA,'Background must change rendered native pixels');
  await assert.rejects(preview(imported,'cube',{...camera,pitch:90}),/Render material view/);
  assert.deepEqual(await world('get'),worldBeforePreview);assert.equal(digest(await frame()),digest(withCyan),'Material preview must not change level');
  console.log('PASS native material preview texture, tint, shape and scene isolation');
  // Keep real Brush material link and UV isolation coverage using baseline descriptors.
  const brushMat=await legacyDescriptor(project,asset,'BrushDescriptor.stratummaterial',{preset:'none',tint:[0,0,1]},{create:true});
  assert.ok(brushMat&&!brushMat.error);
  await world('clear');
  const brushId=(await world('create',{name:'Descriptor brush',components:{brush:{primitive:'box',size:[180,180,180],segments:16,operation:'add'}}})).affected;
  await world('brushSurface',{id:brushId,face:1,surface:{preset:'none',tint:[0,0,1],repeat:[2,3],offset:[.2,.3],rotation:20,materialAsset:brushMat.id}});
  const brushBefore=await world('export');const brushBlue=await frame();
  assert.equal((await legacyDescriptor(project,asset,brushMat.path,{preset:'none',tint:[1,0,0]})).id,brushMat.id);
  const brushRed=await frame();assert.notEqual(digest(brushBlue),digest(brushRed));assert.deepEqual(await world('export'),brushBefore,'Asset edit must not change level or UVs');
  assert.equal(brushRed.stats.errors,0);
  console.log('PASS linked Brush baseline material updates and UV isolation');

  // MX.03c.1: actual Lit scene pixels, not the isolated Material Preview.
  // Each map is changed independently, then the saved .mtlx is updated and
  // the exact same World link is reused. No pixel checks count the checkerboard
  // diagnostic as a successful MaterialX draw.
  const rgbaDiff=(a,b)=>{const aa=Buffer.from(a.rgba,'base64'),bb=Buffer.from(b.rgba,'base64');assert.equal(aa.length,bb.length);let n=0;for(let i=0;i<aa.length;i+=4)if(Math.max(...[0,1,2].map(c=>Math.abs(aa[i+c]-bb[i+c])))>=3)n++;return n;};
  const dominant=(f,channel)=>{const px=Buffer.from(f.rgba,'base64');let n=0;for(let i=0;i<px.length;i+=4)if(px[i+channel]>40&&px[i+channel]>px[i+(channel===0?2:0)]+20&&px[i+channel]>px[i+1]+20)n++;return n;};
  for(let i=0;i<3;i++)await asset('reimportTexture',{id:mapIds[i],source:solidTga(mapNames[i],mapColors[i])});
  await world('clear');
  const mxSceneCube=(await world('create',{name:'MX Scene Cube',primitive:'cube'})).affected;
  const baseLocal=(await world('get')).entities.find(e=>e.id===mxSceneCube).components.mesh;
  const localPixels=await frame();
  const assignedMX=await client.action('assign',{id:secondMX.id,entity:mxSceneCube});
  assert.deepEqual(assignedMX.entities.find(e=>e.id===mxSceneCube).components.mesh,{...baseLocal,materialAsset:secondMX.id});
  const sceneLinked=await world('export');const redScene=await frame();
  assert.ok(dominant(redScene,0)>200,'MaterialX scene must actually render red, not diagnostic checkerboard');
  assert.equal(digest(await frame()),digest(redScene));
  let prevScene=redScene;const sceneChanges=[];
  for(const [i,rgb,min] of [[0,[10,30,220],200],[1,[245,245,245],20],[2,[220,128,200],200]]){
   await asset('reimportTexture',{id:mapIds[i],source:solidTga(mapNames[i],rgb)});
   const next=await frame(),diff=rgbaDiff(prevScene,next);assert.ok(diff>min,`MaterialX scene map ${i}: only ${diff} pixels changed`);
   if(i===0)assert.ok(dominant(next,2)>200,'MaterialX scene must actually render blue');
   assert.equal(next.stats.errors,0);sceneChanges.push(diff);prevScene=next;
   assert.deepEqual(await world('export'),sceneLinked,'Map reimport must not dirty World');
  }
  const linkedXml=(await asset('materialxRead',{id:secondMX.id})).originalXml;
  // A different native Standard Surface expression, not a copied descriptor.
  const changedXml=renderXml.replace('name="metalness" type="float" value="0.7"','name="metalness" type="float" value="0.0"');
  assert.notEqual(changedXml,renderXml);
  await asset('materialxSave',{id:secondMX.id,expectedXml:linkedXml,xml:changedXml});
  const savedPixels=await frame();assert.ok(rgbaDiff(prevScene,savedPixels)>100,'Saved graph must update linked scene');
  assert.deepEqual(await world('export'),sceneLinked);
  await world('undo');assert.equal(digest(await frame()),digest(localPixels),'Undo restores local descriptor');
  await world('redo');assert.equal(digest(await frame()),digest(savedPixels),'Redo restores current MaterialX');
  const mxExport=await world('export');await world('load',{project:project.id,scene:mxExport.scene});
  assert.equal(digest(await frame()),digest(savedPixels),'MaterialX link survives level reload');
  assert.equal((await world('get')).entities[0].components.mesh.materialAsset,secondMX.id);
  await world('clear');
  const mxBrush=(await world('create',{name:'MX Brush',components:{brush:{primitive:'box',size:[180,180,180],segments:16,operation:'add'}}})).affected;
  // Face 2 is visible from the test camera. Leave the other faces on their original materials.
  await world('brushSurface',{id:mxBrush,face:2,surface:{preset:'none',tint:[.5,.5,.5],repeat:[2,3],offset:[.2,.3],rotation:20,materialAsset:secondMX.id}});
  const mxBrushState=await world('export'),mxBrushBlue=await frame();assert.ok(dominant(mxBrushBlue,2)>200);
  await asset('reimportTexture',{id:mapIds[0],source:solidTga(mapNames[0],[220,30,10])});
  const mxBrushRed=await frame();assert.ok(dominant(mxBrushRed,0)>200&&rgbaDiff(mxBrushBlue,mxBrushRed)>200,'MaterialX Brush must sample the changed map');
  assert.equal(mxBrushRed.stats.errors,0);assert.deepEqual(await world('export'),mxBrushState,'Brush UVs and asset links must stay unchanged');
  console.log('PASS native MaterialX OpenGL World/Brush: independent maps, live save, undo/redo, level reload and UV isolation',sceneChanges,rgbaDiff(mxBrushBlue,mxBrushRed));

  const invalidFile=path.join(project.root,'Content','Broken.stratummaterial');
  fs.writeFileSync(invalidFile,'{"format":"StratumMaterial","version":2,"material":{}}');
  const invalidAsset=(await asset('list')).find(item=>item.path==='Broken.stratummaterial');
  assert.ok(invalidAsset.error);
  await assert.rejects(asset('updateMaterial',{id:invalidAsset.id,material:props}),/retired/);
  assert.equal(fs.readFileSync(invalidFile,'utf8'),'{"format":"StratumMaterial","version":2,"material":{}}');
  console.log('PASS retired authoring, legacy descriptor validation, stable ID, native world assignment and undo/redo');
  const bad=path.join(other.root,'Content','.stratum-assets.json');
  fs.writeFileSync(bad,'{"version":17}');
  const isolated=new Bridge(exe,[],{cwd:path.dirname(exe)});
  try{
   await isolated.ready;
   await assert.rejects(isolated.request('assets',{command:'bind',args:{root:other.root,project:other.id}}),/Unsupported or foreign asset registry/);
   assert.equal(fs.readFileSync(bad,'utf8'),'{"version":17}');
  }finally{await isolated.close();}
  const showcase=path.join(root,'MaterialShowcase');
  fs.cpSync(path.resolve(__dirname,'../../../examples/MaterialShowcase'),showcase,{recursive:true});
  const showcaseProject=JSON.parse(fs.readFileSync(path.join(showcase,'Material Showcase.stratum'),'utf8'));
  const showcaseScene=JSON.parse(fs.readFileSync(path.join(showcase,'Maps','Untitled.stratumscene'),'utf8'));
  const gallery=new Bridge(exe,[],{cwd:path.dirname(exe)});
  try{
   await gallery.request('assets',{command:'bind',args:{root:showcase,project:showcaseProject.id}});
   await gallery.request('world',{command:'load',args:{project:showcaseProject.id,scene:showcaseScene}});
   const pixels=await gallery.request('frame',{width:320,height:240,mode:'lit',ortho:false,
    camera:{eye:[-420,-540,305],target:[0,0,58],orthoHalfHeight:305},viewport:{up:[0,0,1],fov:51,showGrid:false}});
   assert.equal(pixels.stats.errors,0);assert.ok(new Set(pixels.rgba).size>96);
   console.log('PASS legacy Material Showcase loads in descriptor-only migration mode');
  }finally{await gallery.close();}
  console.log('PASS 1,000-file scan, reusable Brush descriptor and rejection of corrupt registry');
  console.log('PASS native asset identifiers, moves/copy/trash, project isolation, traversal/junction rejection and real GPU thumbnails');
 }finally{await b.close();fs.rmSync(root,{recursive:true,force:true});}
 assert.equal(b.child.exitCode,0);
}
run().catch(error=>{console.error(error);process.exitCode=1;});
