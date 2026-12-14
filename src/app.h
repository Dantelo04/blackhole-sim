#pragma once
#include "renderer.h"
#include "sim.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>
#include <string>

struct GLFWwindow;

// Smoothed orbit camera around a target point.
struct OrbitCamera {
    glm::vec3 target{0.f}, targetGoal{0.f};
    float yaw = 0.35f, pitch = 0.11f, dist = 30.f;
    float yawGoal = 0.35f, pitchGoal = 0.11f, distGoal = 30.f;
    float fovDeg = 60.f;

    void set(float y, float p, float d) { yawGoal = y; pitchGoal = p; distGoal = d; }
    void snap() { yaw = yawGoal; pitch = pitchGoal; dist = distGoal; target = targetGoal; }
    void update(float dt) {
        float k = 1.f - std::exp(-dt * 8.f);
        yaw += (yawGoal - yaw) * k;
        pitch += (pitchGoal - pitch) * k;
        dist += (distGoal - dist) * k;
        target += (targetGoal - target) * (1.f - std::exp(-dt * 4.f));
    }
    glm::vec3 position() const {
        glm::vec3 p = target + dist * glm::vec3(std::cos(pitch) * std::sin(yaw), std::sin(pitch),
                                                std::cos(pitch) * std::cos(yaw));
        float r = glm::length(p);
        const float rmin = 4.5f;  // never park the camera inside the photon region
        if (r < rmin) p = (r > 1e-3f ? p / r : glm::vec3(0, 0, 1)) * rmin;
        return p;
    }
    CameraState state(float aspect) const {
        CameraState c;
        c.pos = position();
        glm::vec3 look = target - c.pos;
        if (glm::length(look) < 1e-3f) look = -c.pos;
        c.fwd = glm::normalize(look);
        glm::vec3 worldUp(0, 1, 0);
        c.right = glm::normalize(glm::cross(c.fwd, worldUp));
        c.up = glm::cross(c.right, c.fwd);
        c.fovY = glm::radians(fovDeg);
        c.aspect = aspect;
        glm::mat4 view = glm::lookAt(c.pos, c.pos + c.fwd, c.up);
        glm::mat4 proj = glm::perspective(c.fovY, aspect, 0.01f, 100.f);
        c.viewProj = proj * view;
        return c;
    }
};

struct AppState {
    GLFWwindow* window = nullptr;
    Demo demo = Demo::FreeView;
    RenderSettings rs;
    OrbitCamera cam;
    SpaghettiDemo spaghetti;
    OrbitLab orbit;

    bool paused = false;
    float timeScale = 14.f;    // simulated M (= GM/c^3) per real second
    double simTime = 0.0;
    bool autoOrbit = true;
    float autoOrbitSpeed = 0.05f;
    bool follow = false;

    bool showUI = true;
    bool showHelp = false;
    bool fullscreen = false;
    int winX = 100, winY = 100, winW = 1600, winH = 900;

    bool requestScreenshot = false;
    bool requestReload = false;
    int requestSky = 0;

    float fps = 0.f, cpuMs = 0.f, gpuMs = 0.f;
    int renderW = 0, renderH = 0;
    std::string gpuName;
    std::string lastMessage;
    float messageTimer = 0.f;

    void setDemo(Demo d);
    void toggleFullscreen();
};
