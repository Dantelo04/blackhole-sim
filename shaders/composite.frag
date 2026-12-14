#version 430 core
// HDR scene + bloom -> ACES tone mapping, vignette, film grain, gamma.
#include "common.glsl"
in vec2 vUV;
out vec4 fragColor;
uniform sampler2D uScene, uBloom;
uniform float uExposure, uBloomStrength, uVignette, uGrain, uTime;
uniform vec2 uResolution;

vec3 aces(vec3 x) {
    const float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

void main() {
    vec3 c = texture(uScene, vUV).rgb;
    vec3 bl = texture(uBloom, vUV).rgb;
    c = c + bl * uBloomStrength;
    c *= uExposure;
    c = aces(c);
    vec2 q = vUV - 0.5;
    q.x *= uResolution.x / uResolution.y;
    c *= mix(1.0, smoothstep(1.15, 0.25, length(q)), uVignette);
    c = pow(c, vec3(1.0 / 2.2));
    float n = hash13(vec3(gl_FragCoord.xy, fract(uTime) * 97.0)) - 0.5;
    c += n * uGrain / 255.0 * 4.0;
    fragColor = vec4(c, 1.0);
}
