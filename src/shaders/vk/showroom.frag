#version 450
layout(location=0) in vec2 vUV; layout(location=1) in vec4 vColor; layout(location=2) in vec3 vNormal; layout(location=3) in vec3 vPos; layout(location=4) in vec4 vCarD0; layout(location=5) in vec4 vCarD1; layout(location=6) in vec3 vCarEnv; layout(location=0) out vec4 oColor;
layout(set=0,binding=1) uniform sampler2D uTex; layout(set=0,binding=6) uniform samplerCube uEnvCube;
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
void main(){if(u.uSoft>1.5){vec4 t=texture(uTex,vUV);oColor=vec4(t.rgb*u.uColor,t.a*u.uAlpha);return;}if(u.uCarModel>0.5){vec4 t=u.uUseTex>0.5?texture(uTex,vUV):vec4(1.0);if(u.uAlphaTest>0.5&&t.a<0.2)discard;vec3 base=u.uDecal>0.5?mix(u.uColor,t.rgb,t.a):t.rgb*u.uColor;float ta=(u.uDecal>0.5||u.uUseTex<0.5)?u.uAlpha:t.a;vec4 d=2.0*vec4(base,ta)*vCarD0;vec3 env=u.uEnvReady>0.5?texture(uEnvCube,vCarEnv).rgb:vec3(0.0);vec3 highlight=2.0*env*(u.uCarMat[4].rgb+u.uCarMat[5].rgb*vCarD1.a)+vCarD1.rgb;vec3 rgb=2.0*highlight*d.a+d.rgb;oColor=vec4(rgb,u.uTextureAlpha>0.5?d.a:1.0);return;}if(u.uSoft>0.5){float d=length((vUV-vec2(0.5))*2.0);oColor=vec4(0.0,0.0,0.0,u.uAlpha*(1.0-smoothstep(0.15,1.0,d)));return;}vec4 t=u.uUseTex>0.5?texture(uTex,vUV):vec4(1.0);if(u.uAlphaTest>0.5&&t.a<0.2)discard;vec3 n=normalize(vNormal);float diffuse=0.25+0.75*abs(dot(n,normalize(vec3(-0.4,-0.5,1.0))));vec3 light=u.uVColor>0.5?(u.uVColor>1.5?vColor.rgb:max(vColor.rgb*2.0,vec3(0.25))):vec3(diffuse);vec3 base=u.uDecal>0.5?mix(u.uColor,t.rgb,t.a):(u.uVista>0.5&&u.uUseTex>0.5?t.rgb:t.rgb*u.uColor);vec3 halfdir=normalize(normalize(vec3(-0.4,-0.5,1.0))+normalize(u.uCamPos-vPos));float shine=pow(max(dot(n,halfdir),0.0),48.0)*u.uSpec;float paintMask=u.uPaintMask>0.5?t.a:1.0;vec3 lit=base*light+vec3(shine*paintMask);if(u.uEnvReady>0.5&&u.uEnv>0.0){vec3 v=normalize(u.uCamPos-vPos);vec3 r=reflect(-v,n);vec3 env=texture(uEnvCube,vec3(r.x,-r.y,r.z)).rgb;float fres=0.4+0.6*pow(1.0-abs(dot(n,v)),3.0);lit=mix(lit,env,clamp(u.uEnv*fres*paintMask,0.0,0.9));}lit+=u.uEmissive*(0.55+0.45*abs(dot(n,normalize(u.uCamPos-vPos))));float a=u.uFresnel>0.5?u.uAlpha:(u.uTextureAlpha>0.5?(u.uVColor>1.5?t.a*vColor.a:t.a):1.0);oColor=vec4(lit,a);}
