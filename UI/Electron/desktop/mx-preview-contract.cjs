'use strict';
const previewPrefix='data:image/bmp;base64,';
function validateMaterialPreview(result){
 const side=result?.backend==='Vulkan'?384:result?.backend==='OpenGL'?192:0;
 if(!side||result.width!==side||result.height!==side||typeof result.url!=='string'||!result.url.startsWith(previewPrefix))throw Error('Invalid native material preview');
 const encoded=result.url.slice(previewPrefix.length),size=54+side*side*3;
 if(encoded.length!==Math.ceil(size/3)*4)throw Error('Invalid native material preview size');
 const bytes=Buffer.from(encoded,'base64');
 if(bytes.length!==size||bytes.toString('base64')!==encoded||bytes.toString('ascii',0,2)!=='BM'||bytes.readUInt32LE(2)!==size||bytes.readUInt32LE(10)!==54||bytes.readUInt32LE(14)!==40||bytes.readInt32LE(18)!==side||bytes.readInt32LE(22)!==side||bytes.readUInt16LE(26)!==1||bytes.readUInt16LE(28)!==24||bytes.readUInt32LE(30)!==0)throw Error('Invalid native material preview BMP');
 if(result.execution!==undefined&&(!["descriptor","materialx"].includes(result.execution)))throw Error("Invalid native material preview execution");
 if(result.execution==='materialx'&&result.compiled!==0&&result.compiled!==1)throw Error("Invalid MaterialX compiled count");
 return {url:result.url,backend:result.backend,width:side,height:side,...(result.execution===undefined?{}:{execution:result.execution}),...(result.execution==='materialx'?{compiled:result.compiled}:{})};
}
module.exports={validateMaterialPreview};
