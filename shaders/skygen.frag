#version 430 core
// Bakes one face of the procedural sky cubemap: stars, a Milky-Way band with dust lanes,
// and faint coloured nebulae. Runs once at start-up, so it can afford to be expensive.
#include "common.glsl"

out vec4 fragColor;
uniform int uFace;
uniform float uFaceSize;

vec3 faceDir(int face, vec2 uv) {
    float sc = uv.x * 2.0 - 1.0, tc = uv.y * 2.0 - 1.0;
    if (face == 0) return vec3(1.0, -tc, -sc);
    if (face == 1) return vec3(-1.0, -tc, sc);
    if (face == 2) return vec3(sc, 1.0, tc);
    if (face == 3) return vec3(sc, -1.0, -tc);
    if (face == 4) return vec3(sc, -tc, 1.0);
    return vec3(-sc, -tc, -1.0);
}

// One layer of stars. Each grid cell that the sphere of radius `scale` passes through may hold
// one star; only stars inside that spherical shell count, so every pixel sees the same stars.
vec3 starLayer(vec3 d, float scale, float keep, int seed, float texelAng, float gain) {
    vec3 cell = floor(d * scale);
    float maxSize = 0.4 / scale;  // keep each star's glow inside the searched neighbourhood
    vec3 acc = vec3(0.0);
    for (int x = -1; x <= 1; ++x)
    for (int y = -1; y <= 1; ++y)
    for (int z = -1; z <= 1; ++z) {
        vec3 c = cell + vec3(x, y, z);
        vec3 h = hashCell(c, seed);
        if (h.x > keep) continue;
        vec3 sp = c + hashCell(c, seed + 31);
        float rr = length(sp);
        if (abs(rr - scale) > 0.5) continue;
        float ang2 = 2.0 * (1.0 - dot(d, sp / rr));       // ~ angle^2
        float I = min(0.016 / max(h.y, 1e-4), 18.0) * gain; // heavy-tailed brightness
        float size = min(texelAng * (0.6 + 0.3 * log2(1.0 + I * 4.0)), maxSize);
        float temp = mix(2800.0, 15000.0, pow(h.z, 1.8));
        vec3 col = blackbody(temp);
        col /= max(col.r, max(col.g, col.b));
        acc += col * I * exp(-ang2 / (size * size));
    }
    return acc;
}

void main() {
    vec2 uv = gl_FragCoord.xy / uFaceSize;
    vec3 d = normalize(faceDir(uFace, uv));
    float texelAng = 2.0 / uFaceSize;

    // --- Milky Way band, tilted so it arcs diagonally behind the hole.
    vec3 gN = normalize(vec3(0.35, 1.0, 0.55));
    vec3 gC = normalize(vec3(-0.9, 0.1, 0.45));  // galactic bulge direction
    gC = normalize(gC - dot(gC, gN) * gN);
    float lat = dot(d, gN);
    float band = exp(-lat * lat / 0.022);
    float bulge = exp(-(1.0 - dot(d, gC)) * 2.2);
    float clouds = fbm(d * 5.0 + 3.0, 6);
    float dust = fbm(d * 11.0 + 17.0, 5);
    float lanes = smoothstep(0.42, 0.72, dust) * exp(-lat * lat / 0.004);
    float mw = band * (0.35 + 0.9 * clouds) * (0.5 + 1.6 * bulge);
    mw *= 1.0 - 0.85 * lanes;
    vec3 mwCol = mix(vec3(0.42, 0.5, 0.85), vec3(1.0, 0.78, 0.55), clamp(bulge * 1.3 + clouds * 0.3, 0.0, 1.0));
    vec3 col = mwCol * mw * 0.11;

    // --- faint nebulae
    float neb = fbm(d * 2.2 + 40.0, 6);
    float neb2 = fbm(d * 3.1 - 13.0, 5);
    col += vec3(0.55, 0.12, 0.35) * pow(smoothstep(0.52, 0.85, neb), 2.0) * 0.06;
    col += vec3(0.08, 0.32, 0.45) * pow(smoothstep(0.55, 0.85, neb2), 2.0) * 0.05;

    // --- stars (denser in the galactic band)
    float dens = 0.25 + 0.75 * band;
    col += starLayer(d, 70.0, 0.6, 1, texelAng, 1.0);
    col += starLayer(d, 150.0, 0.35 * dens + 0.05, 7, texelAng, 0.6);
    col += starLayer(d, 320.0, 0.14 * dens + 0.01, 13, texelAng, 0.4);

    fragColor = vec4(col, 1.0);
}
