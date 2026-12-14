#version 430 core
// Ray-marches null geodesics around a Schwarzschild black hole (G = c = M = 1).
// Photon paths obey  d2x/dl2 = -3 h^2 x / r^5  with h = |x cross v| conserved, which
// is the Cartesian form of the Binet equation  u'' + u = 3 u^2.
#include "common.glsl"

in vec2 vUV;
out vec4 fragColor;

uniform vec3  uCamPos, uCamRight, uCamUp, uCamFwd;
uniform float uTanHalfFov, uAspect;
uniform samplerCube uSky;
uniform float uSkyBrightness;

uniform int   uMaxSteps;
uniform float uStepScale;
uniform float uLensing;      // 1 = curved light, 0 = straight lines (comparison mode)

uniform int   uShowDisk;
uniform float uDiskInner, uDiskOuter;
uniform float uDiskBrightness, uDiskDensity, uDiskTemp;
uniform float uDoppler, uBeamPow;
uniform int   uColorMode;    // 0 cinematic, 1 physical (blackbody + true Doppler shift)
uniform float uDiskTime;

vec3 accel(vec3 p, float h2) {
    float r2 = dot(p, p);
    float r5 = r2 * r2 * sqrt(r2);
    return (-3.0 * h2 * uLensing) * p / r5;
}

void rk4(inout vec3 p, inout vec3 v, float h, float h2) {
    vec3 k1v = accel(p, h2);                          vec3 k1p = v;
    vec3 k2v = accel(p + 0.5 * h * k1p, h2);          vec3 k2p = v + 0.5 * h * k1v;
    vec3 k3v = accel(p + 0.5 * h * k2p, h2);          vec3 k3p = v + 0.5 * h * k2v;
    vec3 k4v = accel(p + h * k3p, h2);                vec3 k4p = v + h * k3v;
    p += (h / 6.0) * (k1p + 2.0 * k2p + 2.0 * k3p + k4p);
    v += (h / 6.0) * (k1v + 2.0 * k2v + 2.0 * k3v + k4v);
}

// ------------------------------------------------------------------ accretion disk
float diskPattern(float r, float ang, float seed) {
    vec3 q = vec3(r * 0.85, cos(ang) * 3.2, sin(ang) * 3.2) + seed;
    float n = fbm(q, 5);
    float lanes = fbm(vec3(r * 2.6, cos(ang) * 1.3, sin(ang) * 1.3) + seed * 1.7, 3);
    float rings = 0.5 + 0.5 * sin(r * 2.2 + lanes * 9.0);
    return mix(n, rings, 0.18);
}

// Keplerian differential rotation, cross-faded between two phases so the
// pattern never winds up into infinitely thin spirals.
float diskDensity(float r, float ang) {
    const float P = 70.0;
    float om = pow(r, -1.5);
    float t = uDiskTime;
    float c1 = floor(t / P), c2 = floor(t / P + 0.5);
    float p1 = t / P - c1, p2 = t / P + 0.5 - c2;
    float n1 = diskPattern(r, ang - om * p1 * P, c1 * 7.31);
    float n2 = diskPattern(r, ang - om * p2 * P, c2 * 7.31 + 3.7);
    float w = abs(2.0 * p1 - 1.0);
    float n = mix(n1, n2, w);
    return smoothstep(0.28, 0.78, n);
}

// Returns emitted radiance; `tau` receives the optical depth of the slab.
vec3 diskShade(vec3 hit, vec3 rayDir, out float tau) {
    tau = 0.0;
    float r = length(hit.xz);
    if (r > uDiskOuter || r < uDiskInner * 0.55) return vec3(0.0);

    // Thin-disk (Novikov-Thorne-like) flux profile, peak normalised to 1.
    float x = uDiskInner / max(r, uDiskInner);
    float F = x * x * x * (1.0 - sqrt(x)) / 0.05666;
    // Faint glow of gas spiralling in below the inner edge.
    float plunge = smoothstep(uDiskInner * 0.55, uDiskInner, r);
    F = max(F, 0.12) * plunge;
    float edge = (1.0 - smoothstep(uDiskOuter * 0.55, uDiskOuter, r)) * plunge;

    float ang = atan(hit.z, hit.x);
    float dens = diskDensity(r, ang);

    // Relativistic Doppler + gravitational shift. Gas orbits counter-clockwise seen from +y.
    vec3 vdir = normalize(vec3(-hit.z, 0.0, hit.x));
    float beta = clamp(uDoppler * sqrt(1.0 / max(r - 2.0, 0.5)), 0.0, 0.92);
    float gamma = inversesqrt(1.0 - beta * beta);
    float cosA = dot(vdir, -rayDir);  // photon travels back toward the camera
    float g = 1.0 / (gamma * (1.0 - beta * cosA)) * sqrt(max(1.0 - 2.0 / r, 0.05));
    g = mix(1.0, g, step(0.001, uDoppler));

    vec3 col;
    float T = pow(clamp(F, 0.0, 1.0), 0.25);
    if (uColorMode == 0) {
        float heat = sqrt(clamp(F, 0.0, 1.0)) * mix(1.0, g, 0.7) * (0.8 + 0.35 * dens);
        col = cinematicRamp(heat) * pow(F, 0.6) * pow(g, uBeamPow);
        col *= 1.6;
    } else {
        vec3 bb = blackbody(uDiskTemp * T * g);
        col = bb / max(max(bb.r, max(bb.g, bb.b)), 1e-3) * F * pow(g, 4.0) * 2.2;
    }
    col *= uDiskBrightness * (0.35 + 0.9 * dens);
    tau = uDiskDensity * (0.25 + 2.6 * dens) * edge;
    return col * edge;
}

void main() {
    vec2 ndc = vUV * 2.0 - 1.0;
    vec3 dir = normalize(uCamFwd + ndc.x * uTanHalfFov * uAspect * uCamRight + ndc.y * uTanHalfFov * uCamUp);

    vec3 p = uCamPos;
    vec3 v = dir;
    float h2 = dot(cross(p, v), cross(p, v));

    vec3 col = vec3(0.0);
    float trans = 1.0;
    bool captured = false;
    // Beyond this radius an outgoing ray only needs the small remaining weak-field bend,
    // which is applied analytically instead of marching on to infinity.
    float farR = max(40.0, uDiskOuter * 1.2);

    for (int i = 0; i < uMaxSteps; ++i) {
        float r = length(p);
        if (r < 2.0) { captured = true; break; }
        if (r > farR && dot(p, v) > 0.0) {
            vec3 vn = normalize(v);
            float b = sqrt(h2) / length(v);
            // Remaining deflection from r to infinity: integral of 3 b^3 / (b^2 + s^2)^(5/2) ds
            // from the current position s0 along the asymptotic straight line.
            float s0 = sqrt(max(r * r - b * b, 0.0));
            float rem = (2.0 - s0 * (2.0 * s0 * s0 + 3.0 * b * b) / (r * r * r)) / max(b, 1e-3);
            rem = max(rem, 0.0) * uLensing;
            vec3 inward = -p / r;
            vec3 tdir = inward - vn * dot(inward, vn);
            float tl = length(tdir);
            if (tl > 1e-6) v = vn * cos(rem) + (tdir / tl) * sin(rem);
            break;
        }

        // Step proportional to r: fine near the photon sphere, cheap far away.
        float h = uStepScale * r * clamp((r - 1.9) / 1.5, 0.15, 1.0);
        h = min(h, 0.5 + 0.12 * r);
        vec3 pPrev = p;
        rk4(p, v, h, h2);

        if (uShowDisk == 1 && pPrev.y * p.y < 0.0) {
            float t = pPrev.y / (pPrev.y - p.y);
            vec3 hit = mix(pPrev, p, t);
            float tau;
            vec3 e = diskShade(hit, normalize(v), tau);
            float a = 1.0 - exp(-tau);
            col += trans * e * a;
            trans *= 1.0 - a;
            if (trans < 0.01) break;
        }
    }
    if (length(p) < 2.0) captured = true;

    // Sample the sky outside of any branch so texture derivatives stay well-defined.
    vec3 sky = texture(uSky, normalize(v)).rgb * uSkyBrightness;
    if (!captured) col += trans * sky;
    fragColor = vec4(col, 1.0);
}
