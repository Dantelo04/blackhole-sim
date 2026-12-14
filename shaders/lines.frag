#version 430 core
in vec4 gColor;
in float gEdge;
out vec4 fragColor;
void main() {
    float a = 1.0 - gEdge * gEdge;
    fragColor = vec4(gColor.rgb * a * a, 0.0);
}
