// Interactive demos: tidal disruption ("spaghettification") and an orbit laboratory.
#pragma once
#include <glm/glm.hpp>
#include <string>
#include <vector>
#include <random>

// Vertex format shared by lensed points and lensed lines (see shaders/lens.glsl).
struct GPUVertex {
    glm::vec4 pos;    // xyz = world position (M units), w = point size (world units)
    glm::vec4 vel;    // xyz = velocity (for Doppler), w = brightness
    glm::vec4 color;  // rgb = color, a = heat (0..1, pushes towards blue-white)
};

struct LineStrip { int first = 0, count = 0; };

struct SceneGeometry {
    std::vector<GPUVertex> points;
    std::vector<GPUVertex> lineVerts;
    std::vector<LineStrip> strips;
    void clear() { points.clear(); lineVerts.clear(); strips.clear(); }
    void beginStrip() { strips.push_back({(int)lineVerts.size(), 0}); }
    void addLineVertex(const glm::vec3& p, const glm::vec3& c, float brightness) {
        lineVerts.push_back({glm::vec4(p, 0.f), glm::vec4(0, 0, 0, brightness), glm::vec4(c, 0.f)});
        strips.back().count++;
    }
    // Circle in the plane spanned by (a, b) of radius r.
    void addCircle(float r, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, float br,
                   int segments = 160);
};

enum class Demo { FreeView = 0, Spaghetti = 1, OrbitLab = 2 };

// ============================================================ Spaghettification
struct SpaghettiParams {
    int object = 0;            // 0 star, 1 rocky planet, 2 astronaut (rod)
    int count = 24000;
    float radius = 1.4f;       // object radius (M)
    float tidalRadius = 13.f;  // distance at which tides overcome self-gravity
    float periapsis = 7.f;     // closest approach (below 4 = direct plunge)
    float startDistance = 40.f;
    float inclination = 18.f;  // degrees, orbital plane vs accretion disk
    float brightness = 1.f;
    bool showPath = true;
    bool showTidalRadius = true;
};

class SpaghettiDemo {
public:
    SpaghettiParams p;
    void reset();
    void applyPreset(int i);
    static const char* presetName(int i);
    static int presetCount();
    void update(double dt);
    void buildGeometry(SceneGeometry& g) const;

    glm::vec3 focusPoint() const { return focus_; }
    int alive() const { return alive_; }
    int bound() const { return bound_; }
    int swallowed() const { return swallowed_; }
    float comDistance() const { return comDist_; }
    double time() const { return time_; }

private:
    struct Particle {
        glm::vec3 x, v;
        float unbindR;   // object centre must come closer than this to release the particle
        float heat;
        bool bound, alive;
    };
    std::vector<Particle> parts_;
    std::vector<glm::vec3> path_;
    glm::vec3 boundCom_{0}, focus_{0};
    int alive_ = 0, bound_ = 0, swallowed_ = 0;
    float comDist_ = 0;
    double time_ = 0;
    std::mt19937 rng_{1234};
};

// ============================================================ Orbit lab
struct OrbitLabParams {
    float r0 = 12.f;           // launch radius
    float speed = 1.0f;        // in units of the local circular-orbit speed
    float angle = 0.f;         // launch angle: 0 = tangential, +90 = radially outward
    float inclination = 0.f;   // tilt of the orbital plane (degrees)
    float azimuth = 0.f;       // launch position around the hole (degrees)
    int trailLength = 2500;
    bool showRings = true;
};

struct OrbitBody {
    glm::dvec3 x, v;
    glm::vec3 color;
    std::vector<glm::vec3> trail;
    double tau = 0, coordTime = 0, sinceTrail = 0;
    bool alive = true, escaped = false;
    std::string name;
};

class OrbitLab {
public:
    OrbitLabParams p;
    std::vector<OrbitBody> bodies;
    int selected = -1;

    void launch(const std::string& name = "");
    void applyPreset(int i);
    static const char* presetName(int i);
    static int presetCount();
    void clear() { bodies.clear(); selected = -1; }
    void update(double dt);
    void buildGeometry(SceneGeometry& g) const;

private:
    int colorIndex_ = 0;
    std::mt19937 rng_{99};
};
