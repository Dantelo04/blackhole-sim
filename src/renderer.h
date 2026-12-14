#pragma once
#include "gfx.h"
#include "sim.h"
#include <glm/glm.hpp>

struct RenderSettings {
    // quality
    int quality = 2;             // 0 low, 1 medium, 2 high, 3 ultra
    bool autoQuality = true;     // adapt render scale to hold ~60 fps
    float renderScale = 1.0f;
    int maxSteps = 400;
    float stepScale = 0.06f;
    int skySize = 2048;

    // black hole & disk
    bool lensing = true;
    bool showDisk = true;
    float diskInner = 6.0f, diskOuter = 24.0f;
    float diskBrightness = 1.0f, diskDensity = 1.0f, diskTemp = 6500.f;
    float doppler = 1.0f, beamPow = 2.6f;
    int colorMode = 0;           // 0 cinematic, 1 physical
    float diskSpeed = 1.0f;

    // post
    float exposure = 1.0f;
    float bloom = 0.05f;
    float vignette = 0.55f;
    float grain = 1.0f;
    float skyBrightness = 0.7f;

    // particles
    float particleBrightness = 1.0f;
    float particleSize = 1.0f;
    bool secondaryImages = true;
    float lineWidth = 1.6f;

    void applyQuality(int q);
};

struct CameraState {
    glm::vec3 pos, right, up, fwd;
    float fovY = 1.0f;  // radians
    float aspect = 1.f;
    glm::mat4 viewProj;
};

class Renderer {
public:
    bool init(int skySize);
    void reloadShaders();
    void resize(int winW, int winH, float scale);
    void render(const CameraState& cam, const RenderSettings& s, const SceneGeometry& geo,
                float diskTime, float wallTime);
    float gpuMs() const { return gpuMs_; }
    int renderWidth() const { return scene_.w; }
    int renderHeight() const { return scene_.h; }
    void bakeSky(int size);

private:
    void updateRayTable(float camR);
    void drawGeometry(const CameraState& cam, const RenderSettings& s, const SceneGeometry& geo);
    void bloom(const RenderSettings& s);

    gfx::Program bhProg_, skyProg_, tableProg_, pointProg_, lineProg_, downProg_, upProg_, compProg_;
    gfx::RenderTarget scene_;
    std::vector<gfx::RenderTarget> bloomMips_;
    GLuint skyCube_ = 0;
    GLuint rayTable_ = 0;
    float tableCamR_ = -1.f;
    static constexpr int kTablePhi = 1024, kTableTheta = 2048;

    GLuint geoVAO_ = 0, pointVBO_ = 0, lineVBO_ = 0;
    size_t pointCap_ = 0, lineCap_ = 0;

    int winW_ = 1, winH_ = 1;
    float scale_ = 1.f;

    GLuint timer_[3] = {0, 0, 0};
    int frame_ = 0;
    float gpuMs_ = 0.f;
};
