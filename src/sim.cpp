#include "sim.h"
#include "physics.h"

#include <algorithm>
#include <cmath>

static constexpr float kPi = 3.14159265358979f;

void SceneGeometry::addCircle(float r, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c,
                              float br, int segments) {
    beginStrip();
    for (int i = 0; i <= segments; ++i) {
        float t = 2.f * kPi * float(i) / float(segments);
        addLineVertex(r * (std::cos(t) * a + std::sin(t) * b), c, br);
    }
}

// Rotation about the x axis (tilts the orbital plane against the disk plane y = 0).
template <class V>
static V tiltX(const V& v, double deg) {
    using T = typename V::value_type;
    T a = T(deg * 3.141592653589793 / 180.0), c = std::cos(a), s = std::sin(a);
    return V(v.x, c * v.y - s * v.z, s * v.y + c * v.z);
}

// Proper velocity -> ordinary velocity (|beta| < 1) for Doppler shading.
static glm::vec3 toBeta(const glm::vec3& u) { return u / std::sqrt(1.f + glm::dot(u, u)); }

// ===================================================================== Spaghettification
static const char* kSpaghettiPresets[] = {
    "Star: full disruption",
    "Star: partial (grazing) disruption",
    "Star: swallowed whole",
    "Rocky planet: deep pass",
    "Astronaut: straight plunge",
};
int SpaghettiDemo::presetCount() { return 5; }
const char* SpaghettiDemo::presetName(int i) { return kSpaghettiPresets[i]; }

void SpaghettiDemo::applyPreset(int i) {
    SpaghettiParams d;  // defaults
    d.count = p.count;
    d.brightness = p.brightness;
    d.showPath = p.showPath;
    d.showTidalRadius = p.showTidalRadius;
    switch (i) {
        case 0: d.object = 0; d.radius = 1.4f; d.tidalRadius = 13.f; d.periapsis = 7.f; break;
        case 1: d.object = 0; d.radius = 1.4f; d.tidalRadius = 10.f; d.periapsis = 9.5f; break;
        case 2: d.object = 0; d.radius = 1.2f; d.tidalRadius = 5.f;  d.periapsis = 3.0f; break;
        case 3: d.object = 1; d.radius = 0.8f; d.tidalRadius = 7.f;  d.periapsis = 4.6f; break;
        case 4: d.object = 2; d.radius = 1.0f; d.tidalRadius = 14.f; d.periapsis = 2.6f;
                d.startDistance = 30.f; d.inclination = 10.f; break;
    }
    p = d;
    reset();
}

void SpaghettiDemo::reset() {
    parts_.clear();
    path_.clear();
    time_ = 0;
    swallowed_ = 0;

    // --- centre-of-mass orbit: parabolic (E = 1) with the requested periapsis.
    const double rp = std::max(2.05, (double)p.periapsis);
    const double r0 = std::max((double)p.startDistance, rp + 5.0);
    double L, nu0;
    if (rp >= 4.0) {
        L = phys::parabolicL(rp);
        nu0 = -std::acos(std::clamp(2.0 * rp / r0 - 1.0, -1.0, 1.0));  // Newtonian true anomaly
    } else {
        L = 4.0 * (rp - 2.0) / 2.0;  // below the marginally-bound limit: plunge
        nu0 = -0.9;
    }
    double vt = L / r0;
    double vr = -std::sqrt(std::max(1.0 - (1.0 - 2.0 / r0) * (1.0 + L * L / (r0 * r0)), 0.0));
    glm::dvec3 rhat(std::cos(nu0), 0, std::sin(nu0)), that(-std::sin(nu0), 0, std::cos(nu0));
    glm::dvec3 X = tiltX(r0 * rhat, p.inclination);
    glm::dvec3 V = tiltX(vr * rhat + vt * that, p.inclination);

    // Predicted path of the centre of mass (pure geodesic).
    {
        glm::dvec3 x = X, v = V;
        path_.push_back(glm::vec3(x));
        for (int i = 0; i < 3000; ++i) {
            if (!phys::advance(x, v, 1.0)) break;
            path_.push_back(glm::vec3(x));
            if (glm::length(x) > r0 * 1.6) break;
        }
    }

    // --- particles: self-gravity of a uniform sphere is harmonic, a = -k d, with
    //     k chosen so tides (2 M d / r^3) win exactly at the tidal radius.
    const float k = 2.f / (p.tidalRadius * p.tidalRadius * p.tidalRadius);
    const float sk = std::sqrt(k);
    std::uniform_real_distribution<float> U(-1.f, 1.f), U01(0.f, 1.f);
    glm::vec3 Xf(X), Vf(V);
    glm::vec3 radial = glm::normalize(Xf);
    parts_.resize(std::max(100, p.count));
    for (auto& q : parts_) {
        glm::vec3 d;
        if (p.object == 2) {
            // Astronaut: a slender rod pointing at the hole.
            float along = U(rng_) * p.radius;
            glm::vec3 side(U(rng_), U(rng_), U(rng_));
            side -= radial * glm::dot(side, radial);
            d = radial * along + side * 0.06f * p.radius;
        } else {
            do { d = {U(rng_), U(rng_), U(rng_)}; } while (glm::dot(d, d) > 1.f);
            d *= p.radius;
        }
        float dl = glm::length(d);
        // Circular motion inside the harmonic potential keeps the sphere in equilibrium.
        glm::vec3 rnd(U(rng_), U(rng_), U(rng_));
        glm::vec3 perp = glm::cross(d, rnd);
        float pl = glm::length(perp);
        glm::vec3 vin = (p.object == 2 || pl < 1e-6f) ? glm::vec3(0) : perp / pl * sk * dl;
        q.x = Xf + d;
        q.v = Vf + vin;
        float frac = dl / p.radius;
        // Outer layers are stripped first.
        q.unbindR = p.tidalRadius * (0.8f + 0.4f * frac) * (0.95f + 0.1f * U01(rng_));
        q.heat = 0;
        q.bound = true;
        q.alive = true;
    }
    boundCom_ = Xf;
    focus_ = Xf;
    alive_ = bound_ = (int)parts_.size();
    comDist_ = glm::length(Xf);
}

void SpaghettiDemo::update(double dtd) {
    if (parts_.empty()) reset();
    const float dt = (float)dtd;
    if (dt <= 0) return;
    time_ += dtd;
    const float k = 2.f / (p.tidalRadius * p.tidalRadius * p.tidalRadius);
    const glm::vec3 com = boundCom_;
    const float comR = glm::length(com);
    const int n = (int)parts_.size();
    const float rt = p.tidalRadius;

#pragma omp parallel for schedule(dynamic, 256)
    for (int i = 0; i < n; ++i) {
        Particle& q = parts_[i];
        if (!q.alive) continue;
        if (q.bound && comR < q.unbindR) q.bound = false;
        bool ok;
        if (q.bound) {
            auto self = [&](const glm::vec3& x, const glm::vec3&) { return -k * (x - com); };
            ok = phys::advance(q.x, q.v, dt, self, 0.02f, 200);
        } else {
            ok = phys::advance(q.x, q.v, dt, [](const glm::vec3&, const glm::vec3&) { return glm::vec3(0); },
                               0.02f, 200);
        }
        if (!ok) { q.alive = false; continue; }
        // Tidal compression/shear heats the debris as it dives in.
        float r = glm::length(q.x);
        float hot = q.bound ? 0.f : std::clamp((rt * 0.9f - r) / (rt * 0.9f - 2.5f), 0.f, 1.f);
        q.heat = std::max(q.heat * std::pow(0.995f, dt), hot);
    }

    glm::vec3 sum(0), sumAll(0);
    int nb = 0, na = 0;
    for (const auto& q : parts_) {
        if (!q.alive) continue;
        ++na;
        sumAll += q.x;
        if (q.bound) { sum += q.x; ++nb; }
    }
    swallowed_ = (int)parts_.size() - na;
    alive_ = na;
    bound_ = nb;
    if (nb > 0) boundCom_ = sum / float(nb);
    glm::vec3 target = nb > 0 ? boundCom_ : (na > 0 ? sumAll / float(na) : glm::vec3(0));
    focus_ = target;
    comDist_ = glm::length(nb > 0 ? boundCom_ : target);
}

void SpaghettiDemo::buildGeometry(SceneGeometry& g) const {
    glm::vec3 base;
    float size;
    switch (p.object) {
        case 1: base = {1.0f, 0.55f, 0.35f}; size = 0.09f; break;   // molten rock
        case 2: base = {0.85f, 0.9f, 1.0f};  size = 0.07f; break;   // suit-white
        default: base = {1.0f, 0.78f, 0.5f}; size = 0.12f; break;   // sun-like star
    }
    float norm = p.brightness * std::sqrt(24000.f / float(std::max<size_t>(parts_.size(), 1))) * 0.55f;
    g.points.reserve(g.points.size() + parts_.size());
    for (const auto& q : parts_) {
        if (!q.alive) continue;
        float b = norm * (1.f + 3.f * q.heat);
        g.points.push_back({glm::vec4(q.x, size), glm::vec4(toBeta(q.v), b), glm::vec4(base, q.heat)});
    }
    if (p.showPath && path_.size() > 1) {
        g.beginStrip();
        for (const auto& x : path_) g.addLineVertex(x, {0.35f, 0.6f, 1.0f}, 0.35f);
    }
    if (p.showTidalRadius && !path_.empty()) {
        // Ring at the tidal radius, in the object's orbital plane.
        glm::vec3 a = tiltX(glm::vec3(1, 0, 0), p.inclination);
        glm::vec3 b = tiltX(glm::vec3(0, 0, 1), p.inclination);
        g.addCircle(p.tidalRadius, a, b, {1.0f, 0.35f, 0.3f}, 0.35f);
    }
}

// ===================================================================== Orbit lab
static const char* kOrbitPresets[] = {
    "Circular orbit (r = 10)",
    "ISCO orbit (r = 6)",
    "Precessing rosette",
    "Zoom-whirl",
    "Unstable circle (r = 5)",
    "Plunge",
    "Escape",
    "Swarm (24 orbits)",
};
int OrbitLab::presetCount() { return 8; }
const char* OrbitLab::presetName(int i) { return kOrbitPresets[i]; }

static const glm::vec3 kPalette[] = {
    {0.35f, 0.75f, 1.0f}, {1.0f, 0.45f, 0.35f}, {0.45f, 1.0f, 0.55f}, {1.0f, 0.85f, 0.3f},
    {0.85f, 0.45f, 1.0f}, {0.3f, 1.0f, 0.95f},  {1.0f, 0.6f, 0.85f},  {0.95f, 0.95f, 0.95f},
};

void OrbitLab::launch(const std::string& name) {
    OrbitBody b;
    double r0 = std::max(2.2, (double)p.r0);
    double az = p.azimuth * 3.141592653589793 / 180.0;
    double ang = p.angle * 3.141592653589793 / 180.0;
    glm::dvec3 rhat(std::cos(az), 0, std::sin(az)), that(-std::sin(az), 0, std::cos(az));
    double vc = r0 > 3.0 ? phys::circularSpeed(r0) : 1.0 / std::sqrt(r0);
    double s = vc * p.speed;
    b.x = tiltX(r0 * rhat, p.inclination);
    b.v = tiltX(s * (std::cos(ang) * that + std::sin(ang) * rhat), p.inclination);
    b.color = kPalette[colorIndex_++ % 8];
    b.name = name.empty() ? ("Body " + std::to_string(bodies.size() + 1)) : name;
    b.trail.push_back(glm::vec3(b.x));
    bodies.push_back(std::move(b));
    selected = (int)bodies.size() - 1;
}

void OrbitLab::applyPreset(int i) {
    OrbitLabParams keep = p;
    auto set = [&](float r0, float speed, float angle = 0.f, float incl = 0.f) {
        p.r0 = r0; p.speed = speed; p.angle = angle; p.inclination = incl;
    };
    switch (i) {
        case 0: set(10.f, 1.f); break;
        case 1: set(6.f, 1.f); break;
        case 2: set(20.f, 0.82f, 0.f, 12.f); break;
        case 3: set(20.f, 0.7635f, 0.f, -8.f); break;
        case 4: set(5.f, 1.f, 0.f, 5.f); break;
        case 5: set(15.f, 0.5f, -10.f, 20.f); break;
        case 6: set(10.f, 1.45f, 10.f, -15.f); break;
        case 7: {
            std::uniform_real_distribution<float> U(0.f, 1.f);
            for (int k = 0; k < 24; ++k) {
                p.r0 = 7.f + 18.f * U(rng_);
                p.speed = 0.75f + 0.3f * U(rng_);
                p.angle = -15.f + 30.f * U(rng_);
                p.inclination = -60.f + 120.f * U(rng_);
                p.azimuth = 360.f * U(rng_);
                launch();
            }
            p = keep;
            return;
        }
    }
    launch(presetName(i));
    float az = p.azimuth;
    p = keep;
    p.azimuth = az;
}

void OrbitLab::update(double dt) {
    if (dt <= 0) return;
    const size_t maxTrail = (size_t)std::max(10, p.trailLength);
    for (auto& b : bodies) {
        if (!b.alive || b.escaped) continue;
        // Sub-step so that trails stay smooth even at high time-warp.
        int sub = std::max(1, (int)std::ceil(dt / 0.25));
        double h = dt / sub;
        for (int s = 0; s < sub; ++s) {
            auto o = phys::orbitOf(b.x, b.v);
            if (!phys::advance(b.x, b.v, h, [](const glm::dvec3&, const glm::dvec3&) { return glm::dvec3(0); },
                               0.01, 2000)) {
                b.alive = false;
                break;
            }
            b.tau += h;
            b.coordTime += h * o.E / std::max(1e-4, 1.0 - 2.0 / o.r);  // dt/dtau = E / (1 - 2/r)
            b.sinceTrail += h;
            float minGap = 0.15f * std::sqrt((float)o.r);
            if (glm::distance(glm::vec3(b.x), b.trail.back()) > minGap || b.sinceTrail > 2.0) {
                b.trail.push_back(glm::vec3(b.x));
                b.sinceTrail = 0;
                if (b.trail.size() > maxTrail) b.trail.erase(b.trail.begin(), b.trail.begin() + (b.trail.size() - maxTrail));
            }
        }
        if (glm::length(b.x) > 400.0) b.escaped = true;
    }
}

void OrbitLab::buildGeometry(SceneGeometry& g) const {
    for (size_t i = 0; i < bodies.size(); ++i) {
        const auto& b = bodies[i];
        bool sel = (int)i == selected;
        if (b.trail.size() > 1) {
            g.beginStrip();
            size_t n = b.trail.size();
            for (size_t k = 0; k < n; ++k) {
                float age = float(k) / float(n - 1);  // 0 = oldest
                g.addLineVertex(b.trail[k], b.color, (sel ? 1.2f : 0.8f) * (0.08f + 0.92f * age * age));
            }
            if (b.alive && !b.escaped) g.addLineVertex(glm::vec3(b.x), b.color, sel ? 1.2f : 0.8f);
        }
        if (b.alive && !b.escaped) {
            glm::vec3 beta = toBeta(glm::vec3(b.v));
            g.points.push_back({glm::vec4(glm::vec3(b.x), sel ? 0.6f : 0.45f), glm::vec4(beta, 8.0f),
                                glm::vec4(b.color, 0.f)});
        }
    }
    if (p.showRings) {
        glm::vec3 X(1, 0, 0), Z(0, 0, 1);
        g.addCircle(3.f, X, Z, {1.0f, 0.55f, 0.2f}, 0.6f);   // photon sphere
        g.addCircle(6.f, X, Z, {0.3f, 0.8f, 1.0f}, 0.45f);   // ISCO
    }
}
