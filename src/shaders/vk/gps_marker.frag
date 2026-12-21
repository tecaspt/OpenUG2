#version 450
layout(location=0) in vec2 vUV; layout(location=1) in vec4 vColor; layout(location=0) out vec4 oColor;
layout(set=0,binding=1) uniform sampler2D uTex;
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
void main(){vec4 t=texture(uTex,vUV);oColor=vec4(clamp(2.0*t.rgb*vColor.rgb*u.uColor,0.0,1.0),t.a*vColor.a);}
