#version 430 core
// Shared vertex stage for lensed particles (points) and trails (lines).
#include "common.glsl"
#include "lens.glsl"

layout(location = 0) in vec4 aPos;    // xyz, size
layout(location = 1) in vec4 aVel;    // beta xyz, brightness
layout(location = 2) in vec4 aColor;  // rgb, heat

uniform mat4 uViewProj;
uniform float uPxPerRad;     // pixels per radian at screen centre
uniform float uPointScale;
uniform float uBrightness;
uniform float uDoppler;
uniform float uSecondaryGain;
uniform int uIsPoints;

out VS_OUT {
    vec4 color;
    float valid;
    vec3 dir;
} vs;

void main() {
    bool secondary = gl_InstanceID == 1;
    vec3 dir;
    bool ok = lensImage(aPos.xyz, secondary, dir);

    // Doppler beaming + gravitational redshift.
    float r = max(length(aPos.xyz), 2.001);
    vec3 toCam = normalize(uCamPos - aPos.xyz);
    vec3 beta = aVel.xyz * uDoppler;
    float b2 = min(dot(beta, beta), 0.97);
    float D = sqrt(1.0 - b2) / (1.0 - dot(beta, toCam));
    float g = clamp(D * sqrt(1.0 - 2.0 / r), 0.05, 6.0);

    vec3 base = mix(aColor.rgb, vec3(0.75, 0.87, 1.0) * 1.4, clamp(aColor.a, 0.0, 1.0) * 0.8);
    vec3 shifted = base * vec3(pow(g, -0.3), pow(g, 0.5), pow(g, 1.6));
    float bright = aVel.w * uBrightness * min(g * g * g, 25.0) * (secondary ? uSecondaryGain : 1.0);

    float dist = max(length(aPos.xyz - uCamPos), 0.05);
    float size = aPos.w / dist * uPxPerRad * uPointScale;
    if (uIsPoints == 1 && size < 2.0) { bright *= max(size * size / 4.0, 0.08); size = 2.0; }
    gl_PointSize = min(size, 64.0);

    vs.color = vec4(shifted * bright, 1.0);
    vs.valid = ok ? 1.0 : 0.0;
    vs.dir = dir;
    gl_Position = uViewProj * vec4(uCamPos + dir, 1.0);
    if (!ok) gl_Position = vec4(4.0, 4.0, 4.0, 1.0);  // outside the clip volume
}
