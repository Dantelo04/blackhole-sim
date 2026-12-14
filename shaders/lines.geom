#version 430 core
// Turns each lensed segment into a soft, screen-space-wide quad.
// Drops segments whose endpoints have no image or whose images jump across the sky
// (happens when a trail passes exactly behind the hole and its image flips sides).
layout(lines) in;
layout(triangle_strip, max_vertices = 4) out;

in VS_OUT { vec4 color; float valid; vec3 dir; } gs_in[];
out vec4 gColor;
out float gEdge;

uniform vec2 uViewport;
uniform float uLineWidth;

void main() {
    if (gs_in[0].valid < 0.5 || gs_in[1].valid < 0.5) return;
    if (dot(gs_in[0].dir, gs_in[1].dir) < 0.985) return;
    vec4 a = gl_in[0].gl_Position, b = gl_in[1].gl_Position;
    if (a.w <= 0.0 || b.w <= 0.0) return;
    vec2 sa = a.xy / a.w * uViewport * 0.5, sb = b.xy / b.w * uViewport * 0.5;
    vec2 d = sb - sa;
    float len = length(d);
    vec2 n = len > 1e-4 ? vec2(-d.y, d.x) / len : vec2(0.0, 1.0);
    vec2 off = n * uLineWidth / uViewport * 2.0;
    gColor = gs_in[0].color; gEdge = -1.0; gl_Position = vec4(a.xy + off * a.w, a.zw); EmitVertex();
    gColor = gs_in[0].color; gEdge =  1.0; gl_Position = vec4(a.xy - off * a.w, a.zw); EmitVertex();
    gColor = gs_in[1].color; gEdge = -1.0; gl_Position = vec4(b.xy + off * b.w, b.zw); EmitVertex();
    gColor = gs_in[1].color; gEdge =  1.0; gl_Position = vec4(b.xy - off * b.w, b.zw); EmitVertex();
    EndPrimitive();
}
