#version 450
layout(location=0) in vec2 aPos;
layout(location=1) in vec2 aLocal;
layout(location=2) in vec4 aShape;
layout(location=3) in vec2 aMode;
layout(location=4) in vec4 aColor;
layout(set=0,binding=0,std140) uniform Params { mat4 proj; vec2 pixelCenter; float px; } p;
layout(location=0) out vec2 vL;
layout(location=1) out vec4 vS;
layout(location=2) out vec2 vM;
layout(location=3) out vec4 vC;
void main() {
    gl_Position = p.proj * vec4(aPos, 0.0, 1.0);
    vL = aLocal; vS = aShape; vM = aMode; vC = aColor;
    if (aMode.x > 7.5) {
        gl_Position.xy += p.pixelCenter;
        vC.rgb = floor((aColor.rgb * 255.0 + 0.5) * 0.5) / 255.0;
    }
}
