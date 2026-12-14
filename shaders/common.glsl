// Shared helpers: constants, hashing, noise, color ramps.
const float PI = 3.14159265358979;
const float TWO_PI = 6.28318530717959;

float hash11(float p) {
    p = fract(p * 0.1031);
    p *= p + 33.33;
    p *= p + p;
    return fract(p);
}
float hash13(vec3 p3) {
    p3 = fract(p3 * 0.1031);
    p3 += dot(p3, p3.zyx + 31.32);
    return fract((p3.x + p3.y) * p3.z);
}
vec3 hash33(vec3 p3) {
    p3 = fract(p3 * vec3(0.1031, 0.1030, 0.0973));
    p3 += dot(p3, p3.yxz + 33.33);
    return fract((p3.xxy + p3.yxx) * p3.zyx);
}

// High quality integer hash (pcg3d, Jarzynski & Olano 2020) for lattice cells.
uvec3 pcg3d(uvec3 v) {
    v = v * 1664525u + 1013904223u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    v ^= v >> 16u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    return v;
}
vec3 hashCell(vec3 cell, int seed) {
    uvec3 u = uvec3(ivec3(cell) + ivec3(seed * 7919, seed * 104729, seed * 1299709));
    return vec3(pcg3d(u)) * (1.0 / 4294967295.0);
}

// Smooth 3D value noise in [0,1].
float vnoise(vec3 p) {
    vec3 i = floor(p);
    vec3 f = fract(p);
    vec3 u = f * f * (3.0 - 2.0 * f);
    float n000 = hash13(i + vec3(0, 0, 0)), n100 = hash13(i + vec3(1, 0, 0));
    float n010 = hash13(i + vec3(0, 1, 0)), n110 = hash13(i + vec3(1, 1, 0));
    float n001 = hash13(i + vec3(0, 0, 1)), n101 = hash13(i + vec3(1, 0, 1));
    float n011 = hash13(i + vec3(0, 1, 1)), n111 = hash13(i + vec3(1, 1, 1));
    return mix(mix(mix(n000, n100, u.x), mix(n010, n110, u.x), u.y),
               mix(mix(n001, n101, u.x), mix(n011, n111, u.x), u.y), u.z);
}

float fbm(vec3 p, int octaves) {
    float a = 0.5, s = 0.0, norm = 0.0;
    for (int i = 0; i < octaves; ++i) {
        s += a * vnoise(p);
        norm += a;
        p = p * 2.03 + vec3(1.7, 9.2, 3.1);
        a *= 0.5;
    }
    return s / norm;
}

// Approximate blackbody color (linear RGB, max component ~1) for temperature in Kelvin.
vec3 blackbody(float T) {
    float t = clamp(T, 1000.0, 40000.0) / 100.0;
    vec3 c;
    c.r = t <= 66.0 ? 1.0 : clamp(1.29293618 * pow(t - 60.0, -0.1332047592), 0.0, 1.0);
    c.g = t <= 66.0 ? clamp(0.39008158 * log(t) - 0.63184144, 0.0, 1.0)
                    : clamp(1.12989086 * pow(t - 60.0, -0.0755148492), 0.0, 1.0);
    c.b = t >= 66.0 ? 1.0 : (t <= 19.0 ? 0.0 : clamp(0.54320679 * log(t - 10.0) - 1.19625409, 0.0, 1.0));
    return pow(c, vec3(2.2));
}

// Film-like "hot gas" ramp used by the cinematic look: deep red -> orange -> gold -> white -> ice blue.
vec3 cinematicRamp(float h) {
    h = max(h, 0.0);
    vec3 c0 = vec3(0.30, 0.02, 0.00);
    vec3 c1 = vec3(1.00, 0.28, 0.04);
    vec3 c2 = vec3(1.00, 0.62, 0.24);
    vec3 c3 = vec3(1.00, 0.90, 0.72);
    vec3 c4 = vec3(0.80, 0.90, 1.00);
    if (h < 0.35) return mix(c0, c1, h / 0.35);
    if (h < 0.65) return mix(c1, c2, (h - 0.35) / 0.30);
    if (h < 1.00) return mix(c2, c3, (h - 0.65) / 0.35);
    return mix(c3, c4, clamp((h - 1.0) / 0.8, 0.0, 1.0));
}
