#version 450
layout(location=0) in vec3 aPos; layout(location=1) in vec2 aUV; layout(location=2) in vec3 aNor; layout(location=3) in vec4 aColor;
layout(location=0) out vec2 vUV; layout(location=1) out vec4 vColor; layout(location=2) out vec3 vNormal; layout(location=3) out vec3 vPos; layout(location=4) out vec4 vCarD0; layout(location=5) out vec4 vCarD1; layout(location=6) out vec3 vCarEnv;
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
vec4 carSH(vec3 n){return u.uCarSH[0]+u.uCarSH[1]*n.x*n.x+u.uCarSH[2]*n.y*n.y+u.uCarSH[3]*n.z*n.z+u.uCarSH[4]*n.x*n.y+u.uCarSH[5]*n.x*n.z+u.uCarSH[6]*n.y*n.z+u.uCarSH[7]*n.x+u.uCarSH[8]*n.y+u.uCarSH[9]*n.z;}void main(){vUV=aUV;vColor=aColor;vNormal=mat3(u.uModel)*aNor;vPos=(u.uModel*vec4(aPos,1.0)).xyz;gl_Position=u.uMVP*vec4(aPos,1.0);vCarD0=vec4(0.0);vCarD1=vec4(0.0);vCarEnv=vec3(0.0,0.0,1.0);if(u.uCarModel>0.5){vec3 n=aNor;vec3 v=normalize(u.uCarEye.xyz-aPos);float f=max(dot(v,n),0.01);vCarD0=vec4(carSH(n).rgb,1.0)*(u.uCarMat[0]+u.uCarMat[1]*f)*0.5;vec3 r=2.0*f*n-v;vec4 s=carSH(r);float sp=u.uCarMat[6].x;vCarD1.rgb=s.rgb*pow(clamp(s.w,0.0,1.0),sp)*(u.uCarMat[2].rgb+u.uCarMat[3].rgb*pow(f,sp))*0.5;vCarD1.a=pow(f,u.uCarMat[6].y);vCarEnv=vec3(dot(u.uCarView[0].xyz,r),dot(u.uCarView[1].xyz,r),dot(u.uCarView[2].xyz,r));vCarD0=clamp(vCarD0,0.0,1.0);vCarD1=clamp(vCarD1,0.0,1.0);}gl_Position.z=(gl_Position.z+gl_Position.w)*0.5;}
