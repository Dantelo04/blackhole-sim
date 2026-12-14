// Black Hole Simulator - a real-time, ray-traced Schwarzschild black hole.
// Controls: left-drag orbit, right-drag pan, wheel zoom, H hide UI, F1 help.
#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include "app.h"
#include "gfx.h"
#include "renderer.h"
#include "ui.h"

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <string>
#include <vector>

#ifdef _WIN32
// Ask laptop drivers (NVIDIA Optimus / AMD switchable) to run us on the discrete GPU.
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 0x00000001;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

static AppState* g_app = nullptr;

// ------------------------------------------------------------------ AppState helpers
void AppState::setDemo(Demo d) {
    demo = d;
    follow = false;
    cam.targetGoal = glm::vec3(0);
    switch (d) {
        case Demo::FreeView:
            cam.set(cam.yawGoal, 0.11f, 30.f);
            rs.diskBrightness = 1.0f;
            break;
        case Demo::Spaghetti:
            spaghetti.reset();
            cam.set(-0.6f, 0.45f, 48.f);
            autoOrbit = false;
            rs.diskBrightness = 0.3f;  // let the debris stand out
            break;
        case Demo::OrbitLab:
            if (orbit.bodies.empty()) orbit.applyPreset(2);
            cam.set(cam.yawGoal, 0.55f, 46.f);
            rs.diskBrightness = 0.25f;
            break;
    }
}

void AppState::toggleFullscreen() {
    GLFWmonitor* mon = glfwGetPrimaryMonitor();
    if (!fullscreen) {
        glfwGetWindowPos(window, &winX, &winY);
        glfwGetWindowSize(window, &winW, &winH);
        const GLFWvidmode* m = glfwGetVideoMode(mon);
        glfwSetWindowMonitor(window, mon, 0, 0, m->width, m->height, m->refreshRate);
    } else {
        glfwSetWindowMonitor(window, nullptr, winX, winY, winW, winH, 0);
    }
    fullscreen = !fullscreen;
    glfwSwapInterval(1);
}

// ------------------------------------------------------------------ screenshots
static bool writeBMP(const std::string& path, int w, int h, const std::vector<unsigned char>& rgb) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    int rowBytes = (w * 3 + 3) & ~3;
    unsigned int dataSize = rowBytes * h, fileSize = 54 + dataSize;
    unsigned char hdr[54] = {'B', 'M'};
    auto put32 = [&](int off, unsigned int v) { for (int i = 0; i < 4; ++i) hdr[off + i] = (v >> (8 * i)) & 0xFF; };
    put32(2, fileSize); put32(10, 54); put32(14, 40); put32(18, w); put32(22, h);
    hdr[26] = 1; hdr[28] = 24; put32(34, dataSize);
    std::fwrite(hdr, 1, 54, f);
    std::vector<unsigned char> row(rowBytes, 0);
    for (int y = 0; y < h; ++y) {  // BMP rows are bottom-up, same as glReadPixels
        for (int x = 0; x < w; ++x) {
            row[x * 3 + 0] = rgb[(y * w + x) * 3 + 2];
            row[x * 3 + 1] = rgb[(y * w + x) * 3 + 1];
            row[x * 3 + 2] = rgb[(y * w + x) * 3 + 0];
        }
        std::fwrite(row.data(), 1, rowBytes, f);
    }
    std::fclose(f);
    return true;
}

static std::string saveScreenshot(int w, int h, const std::string& forced = "") {
    std::vector<unsigned char> px(size_t(w) * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    std::string path = forced;
    if (path.empty()) {
        std::filesystem::create_directories("screenshots");
        char name[64];
        std::time_t t = std::time(nullptr);
        std::strftime(name, sizeof(name), "screenshots/blackhole_%Y%m%d_%H%M%S.bmp", std::localtime(&t));
        path = name;
    }
    return writeBMP(path, w, h, px) ? path : std::string();
}

// ------------------------------------------------------------------ input
static bool g_dragRotate = false, g_dragPan = false;
static double g_lastX = 0, g_lastY = 0;

static void onMouseButton(GLFWwindow* w, int button, int action, int mods) {
    ImGui_ImplGlfw_MouseButtonCallback(w, button, action, mods);
    if (action == GLFW_PRESS && ImGui::GetIO().WantCaptureMouse) return;
    glfwGetCursorPos(w, &g_lastX, &g_lastY);
    if (button == GLFW_MOUSE_BUTTON_LEFT) g_dragRotate = action == GLFW_PRESS;
    if (button == GLFW_MOUSE_BUTTON_RIGHT || button == GLFW_MOUSE_BUTTON_MIDDLE) g_dragPan = action == GLFW_PRESS;
}

static void onCursor(GLFWwindow* w, double x, double y) {
    ImGui_ImplGlfw_CursorPosCallback(w, x, y);
    AppState& a = *g_app;
    double dx = x - g_lastX, dy = y - g_lastY;
    g_lastX = x; g_lastY = y;
    if (g_dragRotate) {
        a.cam.yawGoal -= (float)dx * 0.005f;
        a.cam.pitchGoal = std::clamp(a.cam.pitchGoal + (float)dy * 0.005f, -1.45f, 1.45f);
    }
    if (g_dragPan) {
        CameraState cs = a.cam.state(1.f);
        float s = a.cam.dist * 0.0015f;
        a.cam.targetGoal += (-cs.right * (float)dx + cs.up * (float)dy) * s;
        a.follow = false;
    }
}

static void onScroll(GLFWwindow* w, double xo, double yo) {
    ImGui_ImplGlfw_ScrollCallback(w, xo, yo);
    if (ImGui::GetIO().WantCaptureMouse) return;
    AppState& a = *g_app;
    a.cam.distGoal = std::clamp(a.cam.distGoal * std::pow(0.88f, (float)yo), 5.f, 400.f);
}

static void onKey(GLFWwindow* w, int key, int sc, int action, int mods) {
    ImGui_ImplGlfw_KeyCallback(w, key, sc, action, mods);
    if (action != GLFW_PRESS || ImGui::GetIO().WantCaptureKeyboard) return;
    AppState& a = *g_app;
    switch (key) {
        case GLFW_KEY_ESCAPE: if (a.fullscreen) a.toggleFullscreen(); else glfwSetWindowShouldClose(w, 1); break;
        case GLFW_KEY_SPACE: a.paused = !a.paused; break;
        case GLFW_KEY_H: a.showUI = !a.showUI; break;
        case GLFW_KEY_F1: a.showHelp = !a.showHelp; break;
        case GLFW_KEY_F11: a.toggleFullscreen(); break;
        case GLFW_KEY_F12: case GLFW_KEY_P: a.requestScreenshot = true; break;
        case GLFW_KEY_F5: a.requestReload = true; break;
        case GLFW_KEY_1: a.setDemo(Demo::FreeView); break;
        case GLFW_KEY_2: a.setDemo(Demo::Spaghetti); break;
        case GLFW_KEY_3: a.setDemo(Demo::OrbitLab); break;
        case GLFW_KEY_L: a.rs.lensing = !a.rs.lensing; break;
        case GLFW_KEY_D: a.rs.showDisk = !a.rs.showDisk; break;
        case GLFW_KEY_O: a.autoOrbit = !a.autoOrbit; break;
        case GLFW_KEY_F: a.follow = !a.follow; break;
        case GLFW_KEY_R:
            if (a.demo == Demo::Spaghetti) a.spaghetti.reset();
            if (a.demo == Demo::OrbitLab) a.orbit.launch();
            break;
        case GLFW_KEY_C: a.cam.targetGoal = glm::vec3(0); a.follow = false; break;
        default: break;
    }
}

// ------------------------------------------------------------------ main
struct Options {
    int width = 1600, height = 900;
    int frames = -1;          // auto-exit after N frames (for testing)
    std::string screenshot;   // save a screenshot of the last frame
    int demo = 0, quality = -1, sky = 2048, preset = -1;
    float simulate = 0.f;     // pre-simulate this many M of time before the first frame
    float yaw = -999, pitch = -999, dist = -1;
    bool noUI = false, noVsync = false;
    float bloom = -1, exposure = -1;
    bool noDisk = false, noSecondary = false, physical = false, noLensing = false;
};

static Options parseArgs(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
        if (a == "--width") o.width = std::stoi(next());
        else if (a == "--height") o.height = std::stoi(next());
        else if (a == "--frames") o.frames = std::stoi(next());
        else if (a == "--screenshot") o.screenshot = next();
        else if (a == "--demo") o.demo = std::stoi(next());
        else if (a == "--preset") o.preset = std::stoi(next());
        else if (a == "--quality") o.quality = std::stoi(next());
        else if (a == "--sky") o.sky = std::stoi(next());
        else if (a == "--simulate") o.simulate = std::stof(next());
        else if (a == "--yaw") o.yaw = std::stof(next());
        else if (a == "--pitch") o.pitch = std::stof(next());
        else if (a == "--dist") o.dist = std::stof(next());
        else if (a == "--no-ui") o.noUI = true;
        else if (a == "--no-disk") o.noDisk = true;
        else if (a == "--physical") o.physical = true;
        else if (a == "--no-lensing") o.noLensing = true;
        else if (a == "--no-secondary") o.noSecondary = true;
        else if (a == "--bloom") o.bloom = std::stof(next());
        else if (a == "--exposure") o.exposure = std::stof(next());
        else if (a == "--no-vsync") o.noVsync = true;
    }
    return o;
}

static void glfwError(int code, const char* msg) { std::fprintf(stderr, "[glfw] error %d: %s\n", code, msg); }

static void styleImGui(float scale) {
    ImGuiStyle& s = ImGui::GetStyle();
    ImGui::StyleColorsDark();
    s.WindowRounding = 8.f; s.FrameRounding = 5.f; s.GrabRounding = 5.f; s.PopupRounding = 6.f;
    s.ScrollbarRounding = 6.f; s.TabRounding = 5.f; s.ChildRounding = 6.f;
    s.WindowBorderSize = 0.f; s.FramePadding = ImVec2(8, 4); s.ItemSpacing = ImVec2(8, 6);
    s.WindowPadding = ImVec2(12, 10);
    ImVec4* c = s.Colors;
    ImVec4 accent(1.00f, 0.58f, 0.18f, 1.f);
    c[ImGuiCol_WindowBg] = ImVec4(0.05f, 0.05f, 0.07f, 0.82f);
    c[ImGuiCol_ChildBg] = ImVec4(0.08f, 0.08f, 0.10f, 0.6f);
    c[ImGuiCol_FrameBg] = ImVec4(0.13f, 0.13f, 0.16f, 1.f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.20f, 0.18f, 0.18f, 1.f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.26f, 0.20f, 0.16f, 1.f);
    c[ImGuiCol_TitleBg] = c[ImGuiCol_TitleBgActive] = ImVec4(0.07f, 0.07f, 0.09f, 0.95f);
    c[ImGuiCol_Header] = ImVec4(0.18f, 0.14f, 0.12f, 1.f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.32f, 0.22f, 0.14f, 1.f);
    c[ImGuiCol_HeaderActive] = ImVec4(0.42f, 0.27f, 0.14f, 1.f);
    c[ImGuiCol_Button] = ImVec4(0.20f, 0.16f, 0.14f, 1.f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.45f, 0.28f, 0.14f, 1.f);
    c[ImGuiCol_ButtonActive] = accent;
    c[ImGuiCol_SliderGrab] = accent;
    c[ImGuiCol_SliderGrabActive] = ImVec4(1.f, 0.75f, 0.4f, 1.f);
    c[ImGuiCol_CheckMark] = accent;
    c[ImGuiCol_Tab] = ImVec4(0.14f, 0.12f, 0.12f, 1.f);
    c[ImGuiCol_TabHovered] = ImVec4(0.45f, 0.28f, 0.14f, 1.f);
    c[ImGuiCol_TabSelected] = ImVec4(0.35f, 0.22f, 0.12f, 1.f);
    c[ImGuiCol_PlotLines] = accent;
    c[ImGuiCol_Separator] = ImVec4(0.3f, 0.25f, 0.2f, 0.5f);
    s.ScaleAllSizes(scale);
}

int main(int argc, char** argv) {
    Options opt = parseArgs(argc, argv);
    glfwSetErrorCallback(glfwError);
    if (!glfwInit()) {
        std::fprintf(stderr, "Failed to initialise GLFW.\n");
        return 1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);
    GLFWwindow* window = glfwCreateWindow(opt.width, opt.height, "Black Hole Simulator", nullptr, nullptr);
    if (!window) {
        std::fprintf(stderr, "Could not create an OpenGL 4.3 window. Please update your graphics driver.\n");
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(opt.noVsync ? 0 : 1);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::fprintf(stderr, "Failed to load OpenGL functions.\n");
        return 1;
    }

    AppState app;
    g_app = &app;
    app.window = window;
    app.gpuName = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    std::printf("OpenGL %s on %s\n", glGetString(GL_VERSION), app.gpuName.c_str());

    gfx::setShaderDir(gfx::findShaderDir(argv[0]));
    std::printf("Shaders: %s\n", gfx::shaderDir().c_str());

    // ImGui
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    float xs = 1.f, ys = 1.f;
    glfwGetWindowContentScale(window, &xs, &ys);
    float uiScale = std::max(1.f, xs);
    bool fontLoaded = false;
#ifdef _WIN32
    if (std::filesystem::exists("C:\\Windows\\Fonts\\segoeui.ttf"))
        fontLoaded = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeui.ttf", 17.f * uiScale) != nullptr;
#endif
    if (!fontLoaded) {
        ImFontConfig cfg;
        cfg.SizePixels = 13.f * uiScale;
        io.Fonts->AddFontDefault(&cfg);
    }
    styleImGui(uiScale);
    ImGui_ImplGlfw_InitForOpenGL(window, false);
    ImGui_ImplOpenGL3_Init("#version 430");
    glfwSetMouseButtonCallback(window, onMouseButton);
    glfwSetCursorPosCallback(window, onCursor);
    glfwSetScrollCallback(window, onScroll);
    glfwSetKeyCallback(window, onKey);
    glfwSetCharCallback(window, ImGui_ImplGlfw_CharCallback);
    glfwSetWindowFocusCallback(window, ImGui_ImplGlfw_WindowFocusCallback);
    glfwSetCursorEnterCallback(window, ImGui_ImplGlfw_CursorEnterCallback);

    // Renderer (bakes the sky cubemap on start-up).
    Renderer renderer;
    app.rs.skySize = opt.sky;
    if (!renderer.init(opt.sky)) {
        std::fprintf(stderr, "Shader compilation failed - see messages above.\n");
        return 1;
    }
    if (opt.quality >= 0) { app.rs.applyQuality(opt.quality); app.rs.autoQuality = false; }
    if (opt.frames > 0) app.rs.autoQuality = false;
    if (opt.noUI) app.showUI = false;
    if (opt.bloom >= 0) app.rs.bloom = opt.bloom;
    if (opt.noDisk) app.rs.showDisk = false;
    if (opt.physical) app.rs.colorMode = 1;
    if (opt.noLensing) app.rs.lensing = false;
    if (opt.noSecondary) app.rs.secondaryImages = false;
    if (opt.exposure >= 0) app.rs.exposure = opt.exposure;

    app.setDemo((Demo)std::clamp(opt.demo, 0, 2));
    if (opt.preset >= 0) {
        if (app.demo == Demo::Spaghetti) app.spaghetti.applyPreset(opt.preset);
        if (app.demo == Demo::OrbitLab) { app.orbit.clear(); app.orbit.applyPreset(opt.preset); }
    }
    if (opt.yaw > -900) app.cam.yawGoal = opt.yaw;
    if (opt.pitch > -900) app.cam.pitchGoal = opt.pitch;
    if (opt.dist > 0) app.cam.distGoal = opt.dist;
    if (opt.frames > 0) app.autoOrbit = false;
    app.cam.snap();
    if (opt.simulate > 0.f) {
        for (float t = 0; t < opt.simulate; t += 0.5f) {
            if (app.demo == Demo::Spaghetti) app.spaghetti.update(0.5);
            if (app.demo == Demo::OrbitLab) app.orbit.update(0.5);
            app.simTime += 0.5;
        }
    }

    SceneGeometry geo;
    auto last = std::chrono::high_resolution_clock::now();
    float qualityTimer = 0.f;
    int frame = 0;
    float presetScale = app.rs.renderScale;
    int lastQuality = app.rs.quality;

    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        auto now = std::chrono::high_resolution_clock::now();
        float dt = std::chrono::duration<float>(now - last).count();
        last = now;
        dt = std::min(dt, 0.1f);
        if (opt.frames > 0) dt = 1.f / 60.f;  // deterministic test runs
        app.fps = app.fps * 0.95f + 0.05f * (1.f / std::max(dt, 1e-4f));

        if (app.requestReload) { renderer.reloadShaders(); app.requestReload = false; }
        if (app.requestSky > 0) { renderer.bakeSky(app.requestSky); app.requestSky = 0; }

        // --- simulation
        auto cpu0 = std::chrono::high_resolution_clock::now();
        if (!app.paused) {
            double sdt = dt * app.timeScale;
            app.simTime += sdt;
            if (app.demo == Demo::Spaghetti) app.spaghetti.update(sdt);
            if (app.demo == Demo::OrbitLab) app.orbit.update(sdt);
        }
        geo.clear();
        if (app.demo == Demo::Spaghetti) app.spaghetti.buildGeometry(geo);
        if (app.demo == Demo::OrbitLab) app.orbit.buildGeometry(geo);
        app.cpuMs = app.cpuMs * 0.9f + 0.1f * std::chrono::duration<float, std::milli>(
                                                 std::chrono::high_resolution_clock::now() - cpu0).count();

        // --- camera
        if (app.autoOrbit && !g_dragRotate) app.cam.yawGoal += dt * app.autoOrbitSpeed;
        if (app.follow) {
            if (app.demo == Demo::Spaghetti) app.cam.targetGoal = app.spaghetti.focusPoint();
            if (app.demo == Demo::OrbitLab && app.orbit.selected >= 0 &&
                app.orbit.selected < (int)app.orbit.bodies.size())
                app.cam.targetGoal = glm::vec3(app.orbit.bodies[app.orbit.selected].x);
        }
        app.cam.update(dt);

        // --- automatic quality: keep GPU time around 14 ms (~60 fps)
        if (app.rs.quality != lastQuality) { presetScale = app.rs.renderScale; lastQuality = app.rs.quality; }
        qualityTimer += dt;
        if (app.rs.autoQuality && qualityTimer > 0.5f && frame > 30) {
            qualityTimer = 0.f;
            float g = renderer.gpuMs();
            if (g > 15.5f && app.rs.renderScale > 0.45f) app.rs.renderScale -= 0.05f;
            else if (g < 10.5f && app.rs.renderScale < presetScale - 0.01f) app.rs.renderScale += 0.05f;
        }

        int fbw, fbh;
        glfwGetFramebufferSize(window, &fbw, &fbh);
        if (fbw <= 0 || fbh <= 0) { glfwWaitEvents(); continue; }
        renderer.resize(fbw, fbh, app.rs.renderScale);
        app.renderW = renderer.renderWidth();
        app.renderH = renderer.renderHeight();
        app.gpuMs = renderer.gpuMs();

        CameraState cs = app.cam.state((float)fbw / (float)fbh);
        renderer.render(cs, app.rs, geo, (float)(app.simTime * app.rs.diskSpeed), (float)glfwGetTime());

        bool lastFrame = opt.frames > 0 && frame + 1 >= opt.frames;
        if (app.requestScreenshot && !lastFrame) {
            std::string p = saveScreenshot(fbw, fbh);
            app.lastMessage = p.empty() ? "Screenshot failed" : "Saved " + p;
            app.messageTimer = 3.f;
            app.requestScreenshot = false;
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        drawUI(app, dt);
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        if (lastFrame) {
            if (!opt.screenshot.empty()) {
                std::string p = saveScreenshot(fbw, fbh, opt.screenshot);
                std::printf("Saved %s (gpu %.2f ms)\n", p.c_str(), renderer.gpuMs());
            }
            glfwSetWindowShouldClose(window, 1);
        }
        glfwSwapBuffers(window);
        ++frame;
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
