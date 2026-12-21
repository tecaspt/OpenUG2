#version 450
layout(location=0) in vec2 uv; layout(location=0) out vec4 oColor; layout(set=0,binding=1) uniform sampler2D uTex; layout(set=0,binding=4) uniform sampler2D uReflectionColor;
layout(set = 0, binding = 0, std140) uniform UG2Params {
    mat4 uMVP;
    mat4 uModel;
    mat4 uHeadShadowMVP[2];
    vec4 uWetLightPos[8];
    vec4 uWetLightColor[8];
    vec4 uHeadPos[2];
    vec4 uReflectionParams;
    vec4 uHeadShape;
    vec3 uColor;       float uVColor;
    vec3 uLight;       float uUseTex;
    vec3 uFogColor;    float uFogDensity;
    vec3 uCamPos;      float uUnlit;
    vec3 uEnvOrigin;   float uEnvReady;
    vec3 uEmissive;    float uAlpha;
    vec3 uHeadForward; float uSoft;
    vec3 uHeadRight;   float uSpec;
    vec3 uHeadUp;      float uDecal;
    float uAmbient, uDiffuse, uEnv, uUVCheck, uGloss, uFlipN;
    float uWetness, uWeatherTime, uRainIntensity, uPaintLights, uRoadReflection, uPaintMask;
    float uRimTint, uVista, uAlphaTest, uTextureAlpha, uEmissiveTex, uFresnel, uClearcoat;
    float uHeadGain, uHeadLow, uHeadShadow;
    /* Sampler-unit ints: kept here to preserve std140 offsets, never read. */
    int uTex_unit, uEnvCube_unit, uReflectionColor_unit, uReflectionDepth_unit;
    int uHeadShadowMap0_unit, uHeadShadowMap1_unit;
    vec4 uCarSH[10]; vec4 uCarMat[7]; vec4 uCarEye; vec4 uCarView[3]; float uCarModel; float uTrackFogStart; float uTrackFogFloor;
    float uPoolOn; int uHeadPool_unit; float uPoolPad;
    vec4 uPoolOrigin, uPoolFwd, uPoolRight, uPoolShape, uPoolColor;
} u;
vec4 gainCurve(vec4 x){vec4 s=(1.0-x/0.4)*(1.0/0.247999966-2.0);vec4 upper=step(0.4,x);return mix(x,x-s,upper)/mix(1.0+s,1.0-s,upper);}vec4 gainLookup(vec4 c){vec4 x=clamp(32.0*c-0.5,0.0,31.0);vec4 lo=floor(x);return mix(floor(255.0*gainCurve(lo/31.0)),floor(255.0*gainCurve(min(lo+1.0,31.0)/31.0)),x-lo)/255.0;}vec3 screenFilter(vec3 c){vec4 g=gainLookup(vec4(c,dot(c,vec3(0.3,0.59,0.11))));float blend=g.a;float a=floor(255.0*blend*(g.r+1.0-blend)+0.5)/255.0;c=floor(255.0*mix(g.rgb,c,blend)+0.5)/255.0;c=min(c+vec3(0.105)*(0.4*clamp(1.0-max(c.r,c.g)+c.b,0.0,1.0)),1.0);c=floor(255.0*c+0.5)/255.0;c.b=c.b/(1.0+(1.0-c.b)*(1.0/0.45-2.0));return 0.8*c+vec3(0.2*a);}void main(){if(u.uSoft==5.0){oColor=vec4(vec3(120.0,90.0,170.0)/255.0,1.0);return;}vec3 c=texture(uTex,uv).rgb;if(u.uSoft==6.0)c=screenFilter(c);if(u.uSoft==1.0){c=clamp(4.0*(c-vec3(129.0/510.0)),0.0,1.0);c*=dot(c,vec3(150.0/255.0));c*=c;}if(u.uSoft==2.0){vec2 d=u.uColor.xy;c=(texture(uTex,uv-d).rgb+texture(uTex,uv+d).rgb)/3.0+(texture(uTex,uv-3.0*d).rgb+texture(uTex,uv+3.0*d).rgb)/6.0;}if(u.uSoft==3.0){vec3 scene=texture(uReflectionColor,uv).rgb;c=max(c-(160.0/255.0)*scene,0.0);}if(u.uSoft==4.0)c*=80.0/255.0;oColor=vec4(c,1.0);}
