#version 430 core
// 13-tap downsample (Jimenez, "Next Generation Post Processing in Call of Duty").
in vec2 vUV;
out vec4 fragColor;
uniform sampler2D uSrc;
uniform vec2 uTexel;  // 1 / source size
uniform int uFirst;

vec3 karis(vec3 c) { return c / (1.0 + dot(c, vec3(0.2126, 0.7152, 0.0722)) * 0.25); }

void main() {
    vec2 t = uTexel;
    vec3 a = texture(uSrc, vUV + t * vec2(-2, 2)).rgb, b = texture(uSrc, vUV + t * vec2(0, 2)).rgb;
    vec3 c = texture(uSrc, vUV + t * vec2(2, 2)).rgb,  d = texture(uSrc, vUV + t * vec2(-2, 0)).rgb;
    vec3 e = texture(uSrc, vUV).rgb,                    f = texture(uSrc, vUV + t * vec2(2, 0)).rgb;
    vec3 g = texture(uSrc, vUV + t * vec2(-2, -2)).rgb, h = texture(uSrc, vUV + t * vec2(0, -2)).rgb;
    vec3 i = texture(uSrc, vUV + t * vec2(2, -2)).rgb;
    vec3 j = texture(uSrc, vUV + t * vec2(-1, 1)).rgb,  k = texture(uSrc, vUV + t * vec2(1, 1)).rgb;
    vec3 l = texture(uSrc, vUV + t * vec2(-1, -1)).rgb, m = texture(uSrc, vUV + t * vec2(1, -1)).rgb;
    vec3 res;
    if (uFirst == 1) {  // Karis average on the first pass kills fireflies from bright stars
        res = karis((j + k + l + m) * 0.25) * 0.5 + karis((a + b + d + e) * 0.25) * 0.125 +
              karis((b + c + e + f) * 0.25) * 0.125 + karis((d + e + g + h) * 0.25) * 0.125 +
              karis((e + f + h + i) * 0.25) * 0.125;
    } else {
        res = e * 0.125 + (a + c + g + i) * 0.03125 + (b + d + f + h) * 0.0625 + (j + k + l + m) * 0.125;
    }
    fragColor = vec4(max(res, 0.0), 1.0);
}
