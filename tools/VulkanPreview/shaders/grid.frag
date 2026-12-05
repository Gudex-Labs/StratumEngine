#version 450
#extension GL_GOOGLE_include_directive : require
#include "lighting.glsl"
layout(location=0) in vec2 vUv;
layout(location=0) out vec4 outColor;
#define uPlane int(light.gridOptions.x)
#define uStep light.gridOptions.z
#define uOrtho int(light.gridOptions.y)
#define uRenderScale light.gridDisplay.x
#define uVP light.vp
vec4 nearPoint(){return light.inverseVp*vec4(vUv*2-1,0,1);}
vec4 farPoint(){return light.inverseVp*vec4(vUv*2-1,1,1);}
float windowDepth(vec4 clip){return clip.z/clip.w;}
// BEGIN SHARED GRID POLICY (identical for GL and Vulkan)
// Integrate the projected line over a render pixel. At half resolution a
// one-output-pixel line contributes half coverage rather than becoming twice as thick.
vec2 lineCoverage(vec2 distancePx, float widthPx) {
    return clamp(min(distancePx + 0.5, vec2(widthPx * 0.5)) -
                 max(distancePx - 0.5, vec2(-widthPx * 0.5)), 0.0, 1.0);
}
float gridLine(vec2 world, vec2 footprint, float cell, float widthPx) {
    vec2 q = world / cell;
    vec2 distancePx = abs(fract(q + 0.5) - 0.5) * cell / footprint;
    // Suppress individually undersampled directions before they form moire.
    vec2 coverage = lineCoverage(distancePx, widthPx) * smoothstep(vec2(2.0), vec2(6.0), cell / footprint);
    return max(coverage.x, coverage.y);
}
float gridLevel(vec2 uv, vec2 footprint, float cell, float scale) {
    float minor = gridLine(uv, footprint, cell, scale) * 0.22;
    float major = gridLine(uv, footprint, cell * 10.0, scale * 1.25) * 0.43;
    return max(minor, major);
}
vec3 gridLod(float footprint) {
    float ratio = max(1.0, footprint * 24.0 / uStep);
    float decade = pow(10.0, floor(log(ratio) / log(10.0)));
    float q = ratio / decade;
    vec2 level = q < 2.0 ? vec2(1,2) : q < 5.0 ? vec2(2,5) : vec2(5,10);
    float blend = smoothstep(0.0, 1.0, log(q / level.x) / log(level.y / level.x));
    return vec3(max(vec2(1.0), uStep * decade * level), blend);
}
void main() {
    vec4 nearH = nearPoint();
    vec4 farH = farPoint();
    vec3 a = nearH.xyz / nearH.w;
    vec3 b = farH.xyz / farH.w;
    vec3 d = b - a;
    int normal = uPlane == 0 ? 2 : (uPlane == 1 ? 1 : 0);
    float denom = d[normal];
    float safeDenom = abs(denom) < 1e-5 ? (denom < 0.0 ? -1e-5 : 1e-5) : denom;
    float t = -a[normal] / safeDenom;
    // Clamp even invalid neighboring ray intersections BEFORE derivatives.
    // All derivative operations precede any discard or divergent branch.
    vec3 world = a + clamp(t, -1.0, 2.0) * d;
    vec2 uv = uPlane == 0 ? world.xy : (uPlane == 1 ? world.xz : world.yz);
    vec2 dx = dFdx(uv), dy = dFdy(uv);
    vec2 footprint = max(vec2(length(vec2(dx.x,dy.x)),length(vec2(dx.y,dy.y))), vec2(1e-5));
    float scale = clamp(uRenderScale, 0.001, 1.0);
    vec3 lod = gridLod(max(footprint.x, footprint.y) * scale);
    float strength = mix(gridLevel(uv,footprint,lod.x,scale),gridLevel(uv,footprint,lod.y,scale),lod.z);
    vec3 color = vec3(0.34,0.36,0.39);
    vec2 axes = lineCoverage(abs(uv)/footprint, scale*1.4);
    vec3 firstAxis = uPlane==2 ? vec3(.10,.40,.12) : vec3(.55,.10,.08);
    vec3 secondAxis = uPlane==0 ? vec3(.10,.40,.12) : vec3(.10,.25,.55);
    color = mix(color,firstAxis,clamp(axes.y / min(1.0,scale*1.4),0.0,1.0));
    color = mix(color,secondAxis,clamp(axes.x / min(1.0,scale*1.4),0.0,1.0));
    strength = max(strength, max(axes.x,axes.y)*0.60);
    // Fade grazing directions independently of the far-plane fade. Ortho
    // retains its full distance range, but also avoids an edge-on plane.
    float incidence = abs(denom) / max(length(d),1e-5);
    float fade = smoothstep(0.005,0.035,incidence) * (uOrtho!=0 ? 1.0 : 1.0-smoothstep(0.55,0.98,t));
    if(any(isnan(world)) || any(isinf(world)) || abs(denom)<1e-5 || t<0.0 || t>1.0 || strength*fade<0.002) discard;
    vec4 clip = uVP * vec4(world,1.0);
    if(clip.w<=0.0) discard;
    float depth = windowDepth(clip);
    if(isnan(depth) || isinf(depth) || depth<0.0 || depth>=1.0) discard;
    // Retain established positive bias: coplanar opaque floors win.
    gl_FragDepth = min(1.0, depth+0.000001);
    outColor = vec4(color,strength*fade);
}
// END SHARED GRID POLICY
