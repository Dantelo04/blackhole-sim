// Schwarzschild geodesics in geometric units (G = c = M = 1).
//   Event horizon r = 2, photon sphere r = 3, ISCO r = 6.
//
// Massive test particles follow (proper time tau, v = dx/dtau):
//   d2x/dtau2 = -x / r^3 * (1 + 3 L^2 / r^2),   L = |x cross v|
// which is the Cartesian form of the exact relativistic orbit equation
//   u'' + u = M/L^2 + 3 M u^2   (u = 1/r).
// It reproduces perihelion precession, the ISCO and capture inside r = 2.
#pragma once
#include <glm/glm.hpp>
#include <cmath>
#include <algorithm>

namespace phys {

constexpr double kHorizon = 2.0;
constexpr double kPhotonSphere = 3.0;
constexpr double kISCO = 6.0;

template <class V>
inline V gravity(const V& x, const V& v) {
    using T = typename V::value_type;
    T r2 = glm::dot(x, x);
    T r = std::sqrt(r2);
    V Lv = glm::cross(x, v);
    T L2 = glm::dot(Lv, Lv);
    return -x / (r2 * r) * (T(1) + T(3) * L2 / r2);
}

// One RK4 step of size h. `extra(x, v)` returns additional (non-gravitational) acceleration.
template <class V, class F>
inline void rk4(V& x, V& v, typename V::value_type h, F&& extra) {
    using T = typename V::value_type;
    auto acc = [&](const V& p, const V& q) { return gravity(p, q) + extra(p, q); };
    V k1x = v,                      k1v = acc(x, v);
    V k2x = v + T(0.5) * h * k1v,   k2v = acc(x + T(0.5) * h * k1x, k2x);
    V k3x = v + T(0.5) * h * k2v,   k3v = acc(x + T(0.5) * h * k2x, k3x);
    V k4x = v + h * k3v,            k4v = acc(x + h * k3x, k4x);
    x += h / T(6) * (k1x + T(2) * k2x + T(2) * k3x + k4x);
    v += h / T(6) * (k1v + T(2) * k2v + T(2) * k3v + k4v);
}

// Advance by dt with adaptive sub-steps (step ~ small fraction of the local orbital period).
// Returns false if the particle crossed the horizon.
template <class V, class F>
inline bool advance(V& x, V& v, typename V::value_type dt, F&& extra,
                    typename V::value_type accuracy = 0.015, int maxSub = 400) {
    using T = typename V::value_type;
    T left = dt;
    for (int i = 0; i < maxSub && left > T(0); ++i) {
        T r = glm::length(x);
        if (r < T(kHorizon)) return false;
        T h = std::min(left, accuracy * r * std::sqrt(r) * std::max(T(0.25), (r - T(2)) / r));
        rk4(x, v, h, extra);
        left -= h;
    }
    return glm::length(x) >= T(kHorizon);
}

template <class V>
inline bool advance(V& x, V& v, typename V::value_type dt) {
    return advance(x, v, dt, [](const V&, const V&) { return V(0); });
}

// Conserved quantities for a free-falling particle.
struct Orbit {
    double r, vr, L, E;   // E = specific energy (E < 1: bound)
};
inline Orbit orbitOf(const glm::dvec3& x, const glm::dvec3& v) {
    Orbit o;
    o.r = glm::length(x);
    o.vr = glm::dot(x, v) / o.r;
    o.L = glm::length(glm::cross(x, v));
    double E2 = o.vr * o.vr + (1.0 - 2.0 / o.r) * (1.0 + o.L * o.L / (o.r * o.r));
    o.E = std::sqrt(std::max(E2, 0.0));
    return o;
}

// Effective potential sqrt((1-2/r)(1+L^2/r^2)): a particle with energy E can reach r where V <= E.
inline double effectivePotential(double r, double L) {
    return std::sqrt(std::max((1.0 - 2.0 / r) * (1.0 + L * L / (r * r)), 0.0));
}

// Local speed of a circular orbit, measured as |dx/dtau| tangential (unstable for r < 6).
inline double circularSpeed(double r) { return r > 3.0 ? std::sqrt(1.0 / (r - 3.0)) : 0.0; }

// Angular momentum of a parabolic (E = 1) orbit with periapsis rp (rp >= 4).
inline double parabolicL(double rp) { return std::sqrt(2.0 * rp * rp / (rp - 2.0)); }

}  // namespace phys
