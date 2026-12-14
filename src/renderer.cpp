#include "renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

void RenderSettings::applyQuality(int q) {
    quality = q;
    switch (q) {
        case 0: renderScale = 0.6f; maxSteps = 220; stepScale = 0.10f; break;
        case 1: renderScale = 0.8f; maxSteps = 300; stepScale = 0.08f; break;
        case 2: renderScale = 1.0f; maxSteps = 400; stepScale = 0.06f; break;
        default: renderScale = 1.0f; maxSteps = 700; stepScale = 0.035f; break;
    }
}

static bool loadAll(gfx::Program& bh, gfx::Program& sky, gfx::Program& table, gfx::Program& pts,
                    gfx::Program& lines, gfx::Program& down, gfx::Program& up, gfx::Program& comp) {
    bool ok = true;
    ok &= bh.loadGraphics("fullscreen.vert", "blackhole.frag");
    ok &= sky.loadGraphics("fullscreen.vert", "skygen.frag");
    ok &= table.loadCompute("raytable.comp");
    ok &= pts.loadGraphics("lensed.vert", "points.frag");
    ok &= lines.loadGraphics("lensed.vert", "lines.frag", "lines.geom");
    ok &= down.loadGraphics("fullscreen.vert", "bloom_down.frag");
    ok &= up.loadGraphics("fullscreen.vert", "bloom_up.frag");
    ok &= comp.loadGraphics("fullscreen.vert", "composite.frag");
    return ok;
}

bool Renderer::init(int skySize) {
    if (!loadAll(bhProg_, skyProg_, tableProg_, pointProg_, lineProg_, downProg_, upProg_, compProg_))
        return false;

    // Ray-deflection table (phi x theta).
    glGenTextures(1, &rayTable_);
    glBindTexture(GL_TEXTURE_2D, rayTable_);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_R32F, kTablePhi, kTableTheta);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    // Vertex buffers for particles / trails.
    glGenVertexArrays(1, &geoVAO_);
    glGenBuffers(1, &pointVBO_);
    glGenBuffers(1, &lineVBO_);

    glGenQueries(3, timer_);
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
    bakeSky(skySize);
    return true;
}

void Renderer::reloadShaders() {
    if (loadAll(bhProg_, skyProg_, tableProg_, pointProg_, lineProg_, downProg_, upProg_, compProg_))
        std::printf("[renderer] shaders reloaded\n");
    tableCamR_ = -1.f;
}

void Renderer::bakeSky(int size) {
    if (skyCube_) glDeleteTextures(1, &skyCube_);
    glGenTextures(1, &skyCube_);
    glBindTexture(GL_TEXTURE_CUBE_MAP, skyCube_);
    int levels = 1 + (int)std::floor(std::log2((float)size));
    glTexStorage2D(GL_TEXTURE_CUBE_MAP, levels, GL_RGBA16F, size, size);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);

    GLuint fbo;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, size, size);
    glDisable(GL_BLEND);
    skyProg_.use();
    skyProg_.set("uFaceSize", (float)size);
    for (int f = 0; f < 6; ++f) {
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + f, skyCube_, 0);
        skyProg_.set("uFace", f);
        gfx::drawFullscreen();
        glFinish();  // keep each face short so slow GPUs/drivers never hit a watchdog
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fbo);
    glBindTexture(GL_TEXTURE_CUBE_MAP, skyCube_);
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
    if (const char* dump = std::getenv("BH_DUMP_SKY")) {  // debug: raw RGB float dump of face +Z
        std::vector<float> px(size_t(size) * size * 3);
        glGetTexImage(GL_TEXTURE_CUBE_MAP_POSITIVE_Z, 0, GL_RGB, GL_FLOAT, px.data());
        if (FILE* f = std::fopen(dump, "wb")) { std::fwrite(px.data(), 4, px.size(), f); std::fclose(f); }
    }
}

void Renderer::resize(int winW, int winH, float scale) {
    winW = std::max(winW, 1);
    winH = std::max(winH, 1);
    if (winW == winW_ && winH == winH_ && std::abs(scale - scale_) < 1e-3f && scene_.fbo) return;
    winW_ = winW; winH_ = winH; scale_ = scale;
    int w = std::max(16, (int)(winW * scale)), h = std::max(16, (int)(winH * scale));
    scene_.create(w, h, GL_RGBA16F);
    for (auto& m : bloomMips_) m.destroy();
    bloomMips_.clear();
    int bw = w, bh = h;
    for (int i = 0; i < 6; ++i) {
        bw = std::max(1, bw / 2);
        bh = std::max(1, bh / 2);
        gfx::RenderTarget rt;
        rt.create(bw, bh, GL_R11F_G11F_B10F);
        bloomMips_.push_back(rt);
        if (bw <= 4 || bh <= 4) break;
    }
}

void Renderer::updateRayTable(float camR) {
    if (std::abs(camR - tableCamR_) < 1e-4f * camR) return;
    tableCamR_ = camR;
    tableProg_.use();
    tableProg_.set("uCamR", camR);
    glUniform2i(tableProg_.loc("uSize"), kTablePhi, kTableTheta);
    glBindImageTexture(0, rayTable_, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_R32F);
    glDispatchCompute((kTableTheta + 63) / 64, 1, 1);
    glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT);
}

template <class T>
static void upload(GLuint vbo, size_t& cap, const std::vector<T>& data) {
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    size_t bytes = data.size() * sizeof(T);
    if (bytes > cap) {
        cap = std::max(bytes, cap * 2);
        glBufferData(GL_ARRAY_BUFFER, cap, nullptr, GL_STREAM_DRAW);
    }
    if (bytes) glBufferSubData(GL_ARRAY_BUFFER, 0, bytes, data.data());
}

static void bindVertexLayout() {
    for (int i = 0; i < 3; ++i) {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, 4, GL_FLOAT, GL_FALSE, sizeof(GPUVertex), (void*)(sizeof(glm::vec4) * i));
    }
}

static void setLensUniforms(gfx::Program& p, const CameraState& cam, const RenderSettings& s,
                            float pxPerRad, GLuint table, int tw, int th) {
    p.use();
    p.set("uViewProj", cam.viewProj);
    p.set("uCamPos", cam.pos);
    p.set("uLensing", s.lensing ? 1.f : 0.f);
    p.set("uPxPerRad", pxPerRad);
    p.set("uPointScale", s.particleSize);
    p.set("uBrightness", s.particleBrightness);
    p.set("uDoppler", s.doppler);
    p.set("uSecondaryGain", 0.35f);
    glUniform2i(p.loc("uTableSize"), tw, th);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, table);
    p.set("uRayTable", 1);
}

void Renderer::drawGeometry(const CameraState& cam, const RenderSettings& s, const SceneGeometry& geo) {
    if (geo.points.empty() && geo.lineVerts.empty()) return;
    float pxPerRad = scene_.h / (2.f * std::tan(cam.fovY * 0.5f));
    int instances = s.secondaryImages && s.lensing ? 2 : 1;
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glBindVertexArray(geoVAO_);

    if (!geo.lineVerts.empty()) {
        upload(lineVBO_, lineCap_, geo.lineVerts);
        bindVertexLayout();
        setLensUniforms(lineProg_, cam, s, pxPerRad, rayTable_, kTablePhi, kTableTheta);
        lineProg_.set("uViewport", glm::vec2(scene_.w, scene_.h));
        lineProg_.set("uLineWidth", s.lineWidth * scene_.h / 1080.f + 0.5f);
        lineProg_.set("uBrightness", 1.0f);
        lineProg_.set("uIsPoints", 0);
        for (const auto& st : geo.strips)
            if (st.count > 1) glDrawArraysInstanced(GL_LINE_STRIP, st.first, st.count, instances);
    }
    if (!geo.points.empty()) {
        upload(pointVBO_, pointCap_, geo.points);
        bindVertexLayout();
        setLensUniforms(pointProg_, cam, s, pxPerRad, rayTable_, kTablePhi, kTableTheta);
        pointProg_.set("uIsPoints", 1);
        glEnable(GL_PROGRAM_POINT_SIZE);
        glDrawArraysInstanced(GL_POINTS, 0, (GLsizei)geo.points.size(), instances);
    }
    glBindVertexArray(0);
    glDisable(GL_BLEND);
}

void Renderer::bloom(const RenderSettings& s) {
    glDisable(GL_BLEND);
    downProg_.use();
    downProg_.set("uSrc", 0);
    glActiveTexture(GL_TEXTURE0);
    for (size_t i = 0; i < bloomMips_.size(); ++i) {
        const auto& dst = bloomMips_[i];
        GLuint src = i == 0 ? scene_.tex : bloomMips_[i - 1].tex;
        int sw = i == 0 ? scene_.w : bloomMips_[i - 1].w, sh = i == 0 ? scene_.h : bloomMips_[i - 1].h;
        glBindFramebuffer(GL_FRAMEBUFFER, dst.fbo);
        glViewport(0, 0, dst.w, dst.h);
        glBindTexture(GL_TEXTURE_2D, src);
        downProg_.set("uTexel", glm::vec2(1.f / sw, 1.f / sh));
        downProg_.set("uFirst", i == 0 ? 1 : 0);
        gfx::drawFullscreen();
    }
    upProg_.use();
    upProg_.set("uSrc", 0);
    upProg_.set("uRadius", 1.0f);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    for (int i = (int)bloomMips_.size() - 1; i > 0; --i) {
        const auto& src = bloomMips_[i];
        const auto& dst = bloomMips_[i - 1];
        glBindFramebuffer(GL_FRAMEBUFFER, dst.fbo);
        glViewport(0, 0, dst.w, dst.h);
        glBindTexture(GL_TEXTURE_2D, src.tex);
        upProg_.set("uTexel", glm::vec2(1.f / src.w, 1.f / src.h));
        gfx::drawFullscreen();
    }
    glDisable(GL_BLEND);
}

void Renderer::render(const CameraState& cam, const RenderSettings& s, const SceneGeometry& geo,
                      float diskTime, float wallTime) {
    // GPU timing (read the query from two frames ago to avoid stalls).
    int qi = frame_ % 3;
    if (frame_ >= 3) {
        GLint avail = 0;
        glGetQueryObjectiv(timer_[qi], GL_QUERY_RESULT_AVAILABLE, &avail);
        if (avail) {
            GLuint64 ns = 0;
            glGetQueryObjectui64v(timer_[qi], GL_QUERY_RESULT, &ns);
            gpuMs_ = gpuMs_ * 0.9f + 0.1f * (float)(ns / 1.0e6);
        }
    }
    glBeginQuery(GL_TIME_ELAPSED, timer_[qi]);

    updateRayTable(glm::length(cam.pos));

    // 1) Black hole, disk and lensed sky.
    glBindFramebuffer(GL_FRAMEBUFFER, scene_.fbo);
    glViewport(0, 0, scene_.w, scene_.h);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    bhProg_.use();
    bhProg_.set("uCamPos", cam.pos);
    bhProg_.set("uCamRight", cam.right);
    bhProg_.set("uCamUp", cam.up);
    bhProg_.set("uCamFwd", cam.fwd);
    bhProg_.set("uTanHalfFov", std::tan(cam.fovY * 0.5f));
    bhProg_.set("uAspect", cam.aspect);
    bhProg_.set("uSkyBrightness", s.skyBrightness);
    bhProg_.set("uMaxSteps", s.maxSteps);
    bhProg_.set("uStepScale", s.stepScale);
    bhProg_.set("uLensing", s.lensing ? 1.f : 0.f);
    bhProg_.set("uShowDisk", s.showDisk ? 1 : 0);
    bhProg_.set("uDiskInner", s.diskInner);
    bhProg_.set("uDiskOuter", std::max(s.diskOuter, s.diskInner + 1.f));
    bhProg_.set("uDiskBrightness", s.diskBrightness);
    bhProg_.set("uDiskDensity", s.diskDensity);
    bhProg_.set("uDiskTemp", s.diskTemp);
    bhProg_.set("uDoppler", s.doppler);
    bhProg_.set("uBeamPow", s.beamPow);
    bhProg_.set("uColorMode", s.colorMode);
    bhProg_.set("uDiskTime", diskTime);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, skyCube_);
    bhProg_.set("uSky", 0);
    gfx::drawFullscreen();

    // 2) Lensed particles and trails, added on top in HDR.
    drawGeometry(cam, s, geo);

    // 3) Bloom + tone mapping to the window.
    bloom(s);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, winW_, winH_);
    compProg_.use();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, scene_.tex);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, bloomMips_.empty() ? scene_.tex : bloomMips_[0].tex);
    compProg_.set("uScene", 0);
    compProg_.set("uBloom", 1);
    compProg_.set("uExposure", s.exposure);
    compProg_.set("uBloomStrength", s.bloom * 10.f / float(std::max<size_t>(bloomMips_.size(), 1)));
    compProg_.set("uVignette", s.vignette);
    compProg_.set("uGrain", s.grain);
    compProg_.set("uTime", wallTime);
    compProg_.set("uResolution", glm::vec2(winW_, winH_));
    gfx::drawFullscreen();
    glActiveTexture(GL_TEXTURE0);

    glEndQuery(GL_TIME_ELAPSED);
    ++frame_;
}
