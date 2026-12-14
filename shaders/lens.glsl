// Finds where a point P appears on screen once its light has been bent by the hole.
// Uses the table from raytable.comp: in the plane containing the camera, the hole and P,
// a ray launched at angle theta reaches polar angle phi at radius R(theta, phi).
// R grows monotonically with theta, so a bisection on theta finds the image.
uniform sampler2D uRayTable;
uniform ivec2 uTableSize;  // x = phi samples, y = theta samples
uniform vec3 uCamPos;
uniform float uLensing;

float tableR(float phi, float t) {
    vec2 uv = vec2((phi / TWO_PI) * float(uTableSize.x - 1) + 0.5,
                   t * float(uTableSize.y - 1) + 0.5) / vec2(uTableSize);
    return textureLod(uRayTable, uv, 0.0).r;
}

// secondary = image formed by light that went around the far side of the hole.
bool lensImage(vec3 P, bool secondary, out vec3 dir) {
    vec3 C = uCamPos;
    float rc = length(C);
    vec3 Ch = C / rc;
    float rp = length(P);
    dir = normalize(P - C);
    if (rp < 2.0) return false;

    if (uLensing < 0.5) {
        if (secondary) return false;
        // Straight-line mode: hidden if the segment C->P passes through the horizon sphere.
        vec3 d = P - C;
        float L = length(d);
        d /= L;
        float b = dot(C, d);
        float disc = b * b - (dot(C, C) - 4.0);
        if (disc > 0.0) {
            float t0 = -b - sqrt(disc);
            if (t0 > 0.0 && t0 < L) return false;
        }
        return true;
    }

    vec3 perp = P - dot(P, Ch) * Ch;
    float pl = length(perp);
    vec3 e = pl > 1e-6 ? perp / pl : normalize(cross(Ch, abs(Ch.y) < 0.9 ? vec3(0, 1, 0) : vec3(1, 0, 0)));
    float phi = acos(clamp(dot(P, Ch) / rp, -1.0, 1.0));
    float dphi = TWO_PI / float(uTableSize.x - 1);
    if (!secondary && phi < 2.0 * dphi) return true;  // practically on the camera axis: no bending
    if (secondary) { phi = TWO_PI - phi; e = -e; }

    float lo = 0.0, hi = 1.0;
    for (int i = 0; i < 18; ++i) {
        float mid = 0.5 * (lo + hi);
        if (tableR(phi, mid) < rp) lo = mid; else hi = mid;
    }
    float t = 0.5 * (lo + hi);
    float H1 = float(uTableSize.y - 1);
    float tl = floor(t * H1) / H1;
    float th = min(tl + 1.0 / H1, 1.0);
    float rl = tableR(phi, tl), rh = tableR(phi, th);
    // Reject if the bracket straddles the shadow edge (point hidden behind the hole).
    if (rl < 2.0 || rh < 2.0) return false;
    if (rl > rp * 1.02 || rh < rp * 0.98) return false;
    float theta = t * PI;
    dir = cos(theta) * (-Ch) + sin(theta) * e;
    return true;
}
