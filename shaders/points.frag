#version 430 core
in VS_OUT { vec4 color; float valid; vec3 dir; } fs;
out vec4 fragColor;
void main() {
    vec2 c = gl_PointCoord * 2.0 - 1.0;
    float d2 = dot(c, c);
    if (d2 > 1.0) discard;
    float a = exp(-d2 * 4.0) * (1.0 - d2);
    fragColor = vec4(fs.color.rgb * a, 0.0);
}
