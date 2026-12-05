layout(std140,set=0,binding=1) uniform Lighting {
    mat4 vp; mat4 inverseVp; mat4 lightVp[3]; vec4 params[3];
    vec4 eyeShadow; vec4 forwardSky; vec4 sunGrid; vec4 gridOptions; vec4 gridDisplay;
} light;
