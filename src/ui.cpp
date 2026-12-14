#include "ui.h"
#include "app.h"
#include "physics.h"

#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

static void help(const char* text) {
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    if (ImGui::BeginItemTooltip()) {
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28.f);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

static void note(const char* text) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.72f, 0.72f, 0.78f, 1.f));
    ImGui::TextWrapped("%s", text);
    ImGui::PopStyleColor();
}

static bool modeButton(const char* label, bool active, float w) {
    if (active) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.85f, 0.45f, 0.12f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.95f, 0.55f, 0.2f, 1.f));
    }
    bool r = ImGui::Button(label, ImVec2(w, 0));
    if (active) ImGui::PopStyleColor(2);
    return r;
}

// ------------------------------------------------------------------ effective potential plot
static void potentialPlot(const OrbitBody& b) {
    auto o = phys::orbitOf(b.x, b.v);
    float W = ImGui::GetContentRegionAvail().x, H = 150.f * ImGui::GetFontSize() / 16.f;
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##veff", ImVec2(W, H));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p0, ImVec2(p0.x + W, p0.y + H), IM_COL32(12, 12, 18, 230), 6.f);

    double rMin = 2.0, rMax = std::max(30.0, o.r * 1.25);
    // Fit the vertical range to the interesting part: the barrier, the well and the energy line.
    double vLo = 10.0, vHi = 0.0;
    for (int i = 0; i <= 200; ++i) {
        double r = 3.0 + (rMax - 3.0) * i / 200.0;
        double v = phys::effectivePotential(r, o.L);
        vLo = std::min(vLo, v);
        vHi = std::max(vHi, v);
    }
    vLo = std::min(vLo, o.E);
    vHi = std::max(vHi, o.E);
    double pad = std::max(0.01, (vHi - vLo) * 0.25);
    double vMin = vLo - pad, vMax = vHi + pad;
    auto X = [&](double r) { return p0.x + float((r - rMin) / (rMax - rMin)) * W; };
    auto Y = [&](double v) { return p0.y + H - float((v - vMin) / (vMax - vMin)) * H; };

    // reference lines
    for (double r : {3.0, 6.0}) {
        dl->AddLine(ImVec2(X(r), p0.y), ImVec2(X(r), p0.y + H), IM_COL32(90, 90, 110, 120));
    }
    dl->AddText(ImVec2(X(3.0) + 2, p0.y + 2), IM_COL32(255, 150, 60, 200), "3M");
    dl->AddText(ImVec2(X(6.0) + 2, p0.y + 2), IM_COL32(80, 200, 255, 200), "ISCO");
    dl->AddLine(ImVec2(p0.x, Y(1.0)), ImVec2(p0.x + W, Y(1.0)), IM_COL32(90, 90, 110, 100));

    // V_eff(r)
    ImVec2 prev;
    for (int i = 0; i <= 200; ++i) {
        double r = rMin + (rMax - rMin) * i / 200.0;
        double v = std::clamp(phys::effectivePotential(r, o.L), vMin, vMax);
        ImVec2 q(X(r), Y(v));
        if (i) dl->AddLine(prev, q, IM_COL32(255, 160, 60, 255), 2.f);
        prev = q;
    }
    // particle energy & position
    ImU32 col = ImGui::ColorConvertFloat4ToU32(ImVec4(b.color.r, b.color.g, b.color.b, 1.f));
    dl->AddLine(ImVec2(p0.x, Y(o.E)), ImVec2(p0.x + W, Y(o.E)), col, 1.5f);
    float px = X(std::clamp(o.r, rMin, rMax));
    dl->AddCircleFilled(ImVec2(px, Y(o.E)), 5.f, col);
    dl->AddText(ImVec2(p0.x + W - 140, p0.y + H - 18), IM_COL32(200, 200, 210, 200), "V_eff(r)  vs  energy E");
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Effective potential. The particle can only be where its energy line is above the\n"
                          "orange curve. The hump near r = 4M is the barrier that keeps it from falling in;\n"
                          "if E is above the hump, nothing stops it from plunging.");
}

// ------------------------------------------------------------------ demo panels
static void freeViewPanel(AppState& a) {
    note("A non-rotating (Schwarzschild) black hole of mass M. Light is bent by integrating "
         "the exact photon geodesic for every pixel. The bright arc above and below the shadow is the "
         "far side of the disk, lensed over the top. One side is brighter because the gas there moves "
         "towards you (relativistic beaming).");
    ImGui::Spacing();
    ImGui::Text("Camera presets");
    float w = (ImGui::GetContentRegionAvail().x - 8.f) / 2.f;
    if (ImGui::Button("Classic (near edge-on)", ImVec2(w, 0))) a.cam.set(a.cam.yawGoal, 0.09f, 30.f);
    ImGui::SameLine();
    if (ImGui::Button("High angle", ImVec2(w, 0))) a.cam.set(a.cam.yawGoal, 0.6f, 34.f);
    if (ImGui::Button("Close to the photon ring", ImVec2(w, 0))) a.cam.set(a.cam.yawGoal, 0.05f, 11.f);
    ImGui::SameLine();
    if (ImGui::Button("Far away", ImVec2(w, 0))) a.cam.set(a.cam.yawGoal, 0.2f, 90.f);
    if (ImGui::Button("Top down", ImVec2(w, 0))) a.cam.set(a.cam.yawGoal, 1.42f, 40.f);
    ImGui::SameLine();
    if (ImGui::Button("Exactly edge-on", ImVec2(w, 0))) a.cam.set(a.cam.yawGoal, 0.0f, 26.f);
}

static void spaghettiPanel(AppState& a) {
    SpaghettiDemo& s = a.spaghetti;
    SpaghettiParams& p = s.p;
    note("An object falls toward the hole. Gravity pulls its near side harder than its far side; "
         "inside the tidal radius (red ring) that difference beats the object's own gravity and it is "
         "stretched into a long thin stream: spaghettification.");

    static int preset = 0;
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##preset", SpaghettiDemo::presetName(preset))) {
        for (int i = 0; i < SpaghettiDemo::presetCount(); ++i)
            if (ImGui::Selectable(SpaghettiDemo::presetName(i), i == preset)) { preset = i; s.applyPreset(i); }
        ImGui::EndCombo();
    }
    float w = ImGui::GetContentRegionAvail().x;
    if (ImGui::Button("Restart  (R)", ImVec2(w * 0.5f - 4, 0))) s.reset();
    ImGui::SameLine();
    if (ImGui::Button(a.follow ? "Stop following" : "Follow object (F)", ImVec2(-1, 0))) a.follow = !a.follow;

    // live stats
    ImGui::Spacing();
    float frac = s.alive() > 0 ? float(s.bound()) / float(std::max(1, p.count)) : 0.f;
    ImGui::Text("Distance to hole: %.1f M", s.comDistance());
    char buf[64];
    std::snprintf(buf, sizeof buf, "still bound %d / %d", s.bound(), p.count);
    ImGui::ProgressBar(frac, ImVec2(-1, 0), buf);
    float sw = float(s.swallowed()) / float(std::max(1, p.count));
    std::snprintf(buf, sizeof buf, "swallowed %d", s.swallowed());
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(0.7f, 0.2f, 0.2f, 1.f));
    ImGui::ProgressBar(sw, ImVec2(-1, 0), buf);
    ImGui::PopStyleColor();
    float beta = p.tidalRadius / std::max(p.periapsis, 0.1f);
    ImGui::Text("Penetration factor beta = r_t / r_p = %.2f", beta);
    help("beta < 1: the object never enters the tidal radius (survives or only loses its outer layers).\n"
         "beta > 1: full disruption.\nPeriapsis below 4M: no orbit can turn back, the object plunges.");

    if (ImGui::CollapsingHeader("Object & orbit", ImGuiTreeNodeFlags_DefaultOpen)) {
        bool changed = false;
        const char* objs[] = {"Star (gas)", "Rocky planet", "Astronaut (rod)"};
        changed |= ImGui::Combo("Object", &p.object, objs, 3);
        changed |= ImGui::SliderFloat("Size", &p.radius, 0.2f, 3.f, "%.2f M");
        changed |= ImGui::SliderFloat("Tidal radius", &p.tidalRadius, 3.f, 30.f, "%.1f M");
        help("Where tides overpower the object's self-gravity. Denser objects have smaller tidal radii.");
        changed |= ImGui::SliderFloat("Periapsis", &p.periapsis, 2.2f, 25.f, "%.1f M");
        help("Closest approach of the parabolic orbit. Below 4M the object plunges straight in.");
        changed |= ImGui::SliderFloat("Start distance", &p.startDistance, 20.f, 90.f, "%.0f M");
        changed |= ImGui::SliderFloat("Orbit tilt", &p.inclination, -80.f, 80.f, "%.0f deg");
        changed |= ImGui::SliderInt("Particles", &p.count, 2000, 80000);
        if (changed) s.reset();
        ImGui::SliderFloat("Brightness", &p.brightness, 0.1f, 4.f);
        ImGui::Checkbox("Show orbit", &p.showPath);
        ImGui::SameLine();
        ImGui::Checkbox("Tidal ring", &p.showTidalRadius);
        ImGui::SameLine();
        ImGui::Checkbox("Disk", &a.rs.showDisk);
    }
}

static void orbitPanel(AppState& a) {
    OrbitLab& o = a.orbit;
    note("Launch test particles and watch how relativity changes orbits: ellipses precess into "
         "rosettes, nothing stays in a stable circle inside r = 6M (ISCO, blue ring), and below the "
         "photon sphere (r = 3M, orange) even light can only circle unstably.");

    if (ImGui::CollapsingHeader("Presets", ImGuiTreeNodeFlags_DefaultOpen)) {
        float w = (ImGui::GetContentRegionAvail().x - 8.f) / 2.f;
        for (int i = 0; i < OrbitLab::presetCount(); ++i) {
            if (i % 2) ImGui::SameLine();
            if (ImGui::Button(OrbitLab::presetName(i), ImVec2(w, 0))) o.applyPreset(i);
        }
    }
    if (ImGui::CollapsingHeader("Custom launch", ImGuiTreeNodeFlags_DefaultOpen)) {
        auto& p = o.p;
        ImGui::SliderFloat("Radius", &p.r0, 2.5f, 60.f, "%.1f M");
        ImGui::SliderFloat("Speed", &p.speed, 0.f, 2.f, "%.3f x circular");
        help("1.0 = exactly the speed of a circular orbit at that radius. Below ~0.7 the particle "
             "falls in; above ~1.41 (far out) it escapes.");
        ImGui::SliderFloat("Direction", &p.angle, -90.f, 90.f, "%.0f deg");
        help("0 = sideways (tangential), +90 = straight away from the hole, -90 = straight at it.");
        ImGui::SliderFloat("Tilt", &p.inclination, -90.f, 90.f, "%.0f deg");
        ImGui::SliderFloat("Position", &p.azimuth, 0.f, 360.f, "%.0f deg");
        float w = ImGui::GetContentRegionAvail().x;
        if (ImGui::Button("Launch  (R)", ImVec2(w * 0.5f - 4, 0))) o.launch();
        ImGui::SameLine();
        if (ImGui::Button("Clear all", ImVec2(-1, 0))) o.clear();
        ImGui::SliderInt("Trail length", &p.trailLength, 100, 8000);
        ImGui::Checkbox("Show photon sphere & ISCO", &p.showRings);
        ImGui::SameLine();
        ImGui::Checkbox("Disk", &a.rs.showDisk);
    }
    if (!o.bodies.empty() && ImGui::CollapsingHeader("Bodies", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::BeginChild("##bodies", ImVec2(0, std::min(6, (int)o.bodies.size()) * ImGui::GetFrameHeightWithSpacing() + 6),
                          ImGuiChildFlags_Borders);
        for (size_t i = 0; i < o.bodies.size(); ++i) {
            const auto& b = o.bodies[i];
            ImGui::PushID((int)i);
            ImGui::ColorButton("##c", ImVec4(b.color.r, b.color.g, b.color.b, 1), ImGuiColorEditFlags_NoTooltip,
                               ImVec2(12, 12));
            ImGui::SameLine();
            const char* st = !b.alive ? "  [swallowed]" : (b.escaped ? "  [escaped]" : "");
            char label[96];
            std::snprintf(label, sizeof label, "%s%s", b.name.c_str(), st);
            if (ImGui::Selectable(label, o.selected == (int)i)) o.selected = (int)i;
            ImGui::PopID();
        }
        ImGui::EndChild();
        if (o.selected >= 0 && o.selected < (int)o.bodies.size()) {
            const auto& b = o.bodies[o.selected];
            auto orb = phys::orbitOf(b.x, b.v);
            const char* status = !b.alive ? "crossed the event horizon"
                               : b.escaped ? "escaped to infinity"
                               : orb.E >= 1.0 ? "unbound (will escape unless it falls in)"
                               : "bound orbit";
            ImGui::Text("Status: %s", status);
            if (b.alive && !b.escaped) {
                ImGui::Text("r = %.2f M     dr/dtau = %+.3f", orb.r, orb.vr);
                ImGui::Text("Energy E = %.4f    Ang. mom. L = %.3f", orb.E, orb.L);
                double dil = orb.E / std::max(1e-6, 1.0 - 2.0 / orb.r);
                ImGui::Text("Own clock: %.0f M    Far-away clock: %.0f M", b.tau, b.coordTime);
                ImGui::Text("Time dilation: its clock runs %.2fx slower", dil);
                help("dt/dtau = E / (1 - 2M/r): how many seconds pass far away for every second "
                     "on the particle's own clock.");
                potentialPlot(b);
            }
            if (ImGui::Button(a.follow ? "Stop following" : "Follow selected (F)")) a.follow = !a.follow;
        }
    }
}

// ------------------------------------------------------------------ settings tabs
static void blackHoleTab(AppState& a) {
    auto& s = a.rs;
    ImGui::Checkbox("Gravitational lensing  (L)", &s.lensing);
    help("Turn off to see what the scene would look like if light travelled in straight lines.");
    ImGui::Checkbox("Accretion disk  (D)", &s.showDisk);
    const char* modes[] = {"Cinematic", "Physical (blackbody + true Doppler colour)"};
    ImGui::Combo("Colour", &s.colorMode, modes, 2);
    ImGui::SliderFloat("Inner edge", &s.diskInner, 2.5f, 12.f, "%.1f M");
    help("Real thin disks end at the ISCO, 6M.");
    ImGui::SliderFloat("Outer edge", &s.diskOuter, 8.f, 60.f, "%.1f M");
    ImGui::SliderFloat("Brightness", &s.diskBrightness, 0.f, 4.f);
    ImGui::SliderFloat("Density", &s.diskDensity, 0.f, 3.f);
    help("Optical depth. Lower values make the disk translucent so you can see lensed light through it.");
    if (s.colorMode == 1) ImGui::SliderFloat("Inner temperature", &s.diskTemp, 2000.f, 30000.f, "%.0f K");
    ImGui::SliderFloat("Doppler strength", &s.doppler, 0.f, 1.5f);
    help("1 = physically correct orbital speeds. 0 = no beaming.");
    ImGui::SliderFloat("Beaming power", &s.beamPow, 0.f, 4.f);
    ImGui::SliderFloat("Rotation speed", &s.diskSpeed, 0.f, 4.f);
    ImGui::SliderFloat("Starfield", &s.skyBrightness, 0.f, 3.f);
}

static void renderingTab(AppState& a) {
    auto& s = a.rs;
    const char* q[] = {"Low", "Medium", "High", "Ultra"};
    int qi = s.quality;
    if (ImGui::Combo("Quality", &qi, q, 4)) s.applyQuality(qi);
    ImGui::Checkbox("Auto resolution (target 60 fps)", &s.autoQuality);
    ImGui::SliderFloat("Render scale", &s.renderScale, 0.3f, 1.5f, "%.2f");
    ImGui::SliderInt("Max ray steps", &s.maxSteps, 50, 1500);
    ImGui::SliderFloat("Step size", &s.stepScale, 0.02f, 0.2f, "%.3f");
    help("Smaller = more accurate photon ring, slower.");
    ImGui::Separator();
    ImGui::SliderFloat("Exposure", &s.exposure, 0.1f, 4.f);
    ImGui::SliderFloat("Bloom", &s.bloom, 0.f, 0.4f);
    ImGui::SliderFloat("Vignette", &s.vignette, 0.f, 1.f);
    ImGui::SliderFloat("Film grain", &s.grain, 0.f, 4.f);
    ImGui::SliderFloat("FOV", &a.cam.fovDeg, 20.f, 100.f, "%.0f deg");
    ImGui::Separator();
    ImGui::SliderFloat("Particle brightness", &s.particleBrightness, 0.1f, 5.f);
    ImGui::SliderFloat("Particle size", &s.particleSize, 0.2f, 4.f);
    ImGui::SliderFloat("Trail width", &s.lineWidth, 0.5f, 5.f);
    ImGui::Checkbox("Secondary lensed images", &s.secondaryImages);
    help("Light from particles can also reach you by going around the far side of the hole, "
         "creating a second, fainter image on the opposite side.");
    ImGui::Separator();
    const char* sizes[] = {"512", "1024", "2048"};
    static int sk = 2;
    ImGui::SetNextItemWidth(100);
    ImGui::Combo("Sky resolution", &sk, sizes, 3);
    ImGui::SameLine();
    if (ImGui::Button("Rebuild sky")) a.requestSky = 512 << sk;
    if (ImGui::Button("Reload shaders (F5)")) a.requestReload = true;
}

static void helpTab() {
    ImGui::SeparatorText("Controls");
    ImGui::BulletText("Left mouse drag: orbit camera");
    ImGui::BulletText("Right / middle drag: pan   C: re-centre");
    ImGui::BulletText("Mouse wheel: zoom");
    ImGui::BulletText("Space: pause    O: auto-orbit");
    ImGui::BulletText("1 / 2 / 3: Free view / Spaghettification / Orbit lab");
    ImGui::BulletText("R: restart (spaghetti) / launch (orbit lab)");
    ImGui::BulletText("F: follow object   L: lensing   D: disk");
    ImGui::BulletText("H: hide UI   F11: fullscreen   F12 or P: screenshot");
    ImGui::SeparatorText("Units");
    note("Everything is measured in units of the black hole mass M (G = c = 1). The event horizon is "
         "at r = 2M, the photon sphere at 3M, the innermost stable circular orbit at 6M. For a "
         "10-solar-mass hole, 1M = 15 km of distance and 49 microseconds of time.");
}

void drawUI(AppState& a, float dt) {
    if (a.messageTimer > 0.f) {
        a.messageTimer -= dt;
        ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(ImVec2(vp->Size.x * 0.5f, vp->Size.y - 40), 0, ImVec2(0.5f, 1.f));
        ImGui::SetNextWindowBgAlpha(0.7f);
        ImGui::Begin("##toast", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                                             ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextUnformatted(a.lastMessage.c_str());
        ImGui::End();
    }
    if (!a.showUI) return;

    float fs = ImGui::GetFontSize() / 13.f;
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(390 * fs, std::min(vp->Size.y - 24.f, 900.f * fs)), ImGuiCond_FirstUseEver);
    ImGui::Begin("Black Hole Simulator", &a.showUI);

    ImGui::TextColored(ImVec4(1.f, 0.7f, 0.35f, 1.f), "%.0f fps", a.fps);
    ImGui::SameLine();
    ImGui::TextDisabled("GPU %.1f ms  |  %dx%d  |  %s", a.gpuMs, a.renderW, a.renderH, a.gpuName.c_str());

    float bw = (ImGui::GetContentRegionAvail().x - 16.f) / 3.f;
    if (modeButton("Free view", a.demo == Demo::FreeView, bw)) a.setDemo(Demo::FreeView);
    ImGui::SameLine();
    if (modeButton("Spaghettify", a.demo == Demo::Spaghetti, bw)) a.setDemo(Demo::Spaghetti);
    ImGui::SameLine();
    if (modeButton("Orbit lab", a.demo == Demo::OrbitLab, bw)) a.setDemo(Demo::OrbitLab);

    // time controls
    if (ImGui::Button(a.paused ? "  Play  " : " Pause ")) a.paused = !a.paused;
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    ImGui::SliderFloat("##speed", &a.timeScale, 0.5f, 200.f, "time warp: %.1f M/s", ImGuiSliderFlags_Logarithmic);
    ImGui::Checkbox("Auto-orbit camera (O)", &a.autoOrbit);
    if (a.autoOrbit) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-1);
        ImGui::SliderFloat("##orbsp", &a.autoOrbitSpeed, -0.5f, 0.5f, "%.2f rad/s");
    }
    ImGui::Separator();

    if (ImGui::BeginTabBar("tabs")) {
        if (ImGui::BeginTabItem("Demo")) {
            if (a.demo == Demo::FreeView) freeViewPanel(a);
            if (a.demo == Demo::Spaghetti) spaghettiPanel(a);
            if (a.demo == Demo::OrbitLab) orbitPanel(a);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Black hole")) { blackHoleTab(a); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Graphics")) { renderingTab(a); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Help")) { helpTab(); ImGui::EndTabItem(); }
        ImGui::EndTabBar();
    }
    ImGui::End();

    if (a.showHelp) {
        ImGui::SetNextWindowPos(ImVec2(vp->Size.x * 0.5f, vp->Size.y * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        ImGui::Begin("Help", &a.showHelp, ImGuiWindowFlags_AlwaysAutoResize);
        helpTab();
        ImGui::End();
    }
}
