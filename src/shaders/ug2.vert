attribute vec3 aPos; attribute vec2 aUV; attribute vec3 aNor; attribute vec4 aColor;
uniform mat4 uMVP; uniform mat4 uModel; varying vec2 vUV; varying vec3 vN; varying float vDepth;
varying vec3 vPos; varying vec4 vColor;
/* Retail IDI_CAR_FX vertex lighting (VS at resource 0x3604): object-space SH on N and on the
   reflected vector, per-range material min/range/power (0x5bd4a0), halved by c24. */
uniform vec4 uCarSH[10]; uniform vec4 uCarMat[7]; uniform vec4 uCarEye; uniform vec4 uCarView[3]; uniform float uCarModel;
varying vec4 vCarD0; varying vec4 vCarD1; varying vec3 vCarEnv;
vec4 carSH(vec3 n){return uCarSH[0]+uCarSH[1]*n.x*n.x+uCarSH[2]*n.y*n.y+uCarSH[3]*n.z*n.z+uCarSH[4]*n.x*n.y
  +uCarSH[5]*n.x*n.z+uCarSH[6]*n.y*n.z+uCarSH[7]*n.x+uCarSH[8]*n.y+uCarSH[9]*n.z;}
/* clip.w == view-space depth under a perspective projection, for world
   (P*V) and car (P*V*M) alike -- no view matrix or extra uniforms needed.
   NDC-drawn HUD quads have w==1, so fog leaves them alone. */
void main(){ vUV=aUV; vN=(uModel*vec4(aNor,0.0)).xyz;
  vPos=(uModel*vec4(aPos,1.0)).xyz; vColor=aColor;
  gl_Position=uMVP*vec4(aPos,1.0); vDepth=gl_Position.w;
  vCarD0=vec4(0.0); vCarD1=vec4(0.0); vCarEnv=vec3(0.0,0.0,1.0);
  if(uCarModel>0.5){ vec3 n=aNor; vec3 v=normalize(uCarEye.xyz-aPos); float f=max(dot(v,n),0.01);
    vCarD0=clamp(vec4(carSH(n).rgb,1.0)*(uCarMat[0]+uCarMat[1]*f)*0.5,0.0,1.0);
    vec3 r=2.0*f*n-v; vec4 s=carSH(r); float sp=uCarMat[6].x;
    vCarD1.rgb=s.rgb*pow(clamp(s.w,0.0,1.0),sp)*(uCarMat[2].rgb+uCarMat[3].rgb*pow(f,sp))*0.5;
    vCarD1.a=pow(f,uCarMat[6].y); vCarD1=clamp(vCarD1,0.0,1.0);
    vCarEnv=vec3(dot(uCarView[0].xyz,r),dot(uCarView[1].xyz,r),dot(uCarView[2].xyz,r)); } }
