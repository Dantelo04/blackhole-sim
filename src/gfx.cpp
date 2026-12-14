#include "gfx.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace gfx {

static std::string g_shaderDir = "shaders";

void setShaderDir(const std::string& dir) { g_shaderDir = dir; }
const std::string& shaderDir() { return g_shaderDir; }

static fs::path exeDir(const char* argv0) {
#ifdef _WIN32
    char buf[MAX_PATH] = {};
    if (GetModuleFileNameA(nullptr, buf, MAX_PATH)) return fs::path(buf).parent_path();
#else
    std::error_code ec;
    auto p = fs::read_symlink("/proc/self/exe", ec);
    if (!ec) return p.parent_path();
#endif
    return fs::absolute(fs::path(argv0)).parent_path();
}

std::string findShaderDir(const char* argv0) {
    std::vector<fs::path> candidates;
    candidates.push_back(exeDir(argv0) / "shaders");
    candidates.push_back(fs::current_path() / "shaders");
#ifdef BH_SOURCE_SHADER_DIR
    candidates.push_back(fs::path(BH_SOURCE_SHADER_DIR));
#endif
    for (auto& c : candidates) {
        std::error_code ec;
        if (fs::exists(c / "blackhole.frag", ec)) return c.string();
    }
    return "shaders";
}

// ------------------------------------------------------------------ source loading
static bool readFile(const fs::path& p, std::string& out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    std::stringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

// Expands lines of the form:  #include "file.glsl"
static bool preprocess(const std::string& name, std::string& out, int depth = 0) {
    if (depth > 8) return false;
    std::string src;
    if (!readFile(fs::path(g_shaderDir) / name, src)) {
        std::fprintf(stderr, "[shader] cannot read %s/%s\n", g_shaderDir.c_str(), name.c_str());
        return false;
    }
    std::istringstream in(src);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        auto pos = line.find("#include");
        if (pos != std::string::npos && line.find_first_not_of(" \t") == pos) {
            auto a = line.find('"'), b = line.rfind('"');
            if (a != std::string::npos && b > a) {
                std::string inc;
                if (!preprocess(line.substr(a + 1, b - a - 1), inc, depth + 1)) return false;
                out += inc;
                out += "\n";
                continue;
            }
        }
        out += line;
        out += "\n";
    }
    return true;
}

static GLuint compile(GLenum type, const std::string& file) {
    std::string src;
    if (!preprocess(file, src)) return 0;
    GLuint s = glCreateShader(type);
    const char* p = src.c_str();
    glShaderSource(s, 1, &p, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        glGetShaderiv(s, GL_INFO_LOG_LENGTH, &len);
        std::string log(len > 1 ? len : 1, '\0');
        glGetShaderInfoLog(s, len, nullptr, log.data());
        std::fprintf(stderr, "[shader] compile error in %s:\n%s\n", file.c_str(), log.c_str());
        glDeleteShader(s);
        return 0;
    }
    return s;
}

Program::~Program() {
    if (id_) glDeleteProgram(id_);
}

GLuint Program::build() {
    std::vector<GLuint> shaders;
    auto add = [&](GLenum t, const std::string& f) {
        if (f.empty()) return true;
        GLuint s = compile(t, f);
        if (!s) return false;
        shaders.push_back(s);
        return true;
    };
    bool ok = add(GL_VERTEX_SHADER, vs_) && add(GL_GEOMETRY_SHADER, gs_) &&
              add(GL_FRAGMENT_SHADER, fs_) && add(GL_COMPUTE_SHADER, cs_);
    if (!ok) {
        for (auto s : shaders) glDeleteShader(s);
        return 0;
    }
    GLuint prog = glCreateProgram();
    for (auto s : shaders) glAttachShader(prog, s);
    glLinkProgram(prog);
    for (auto s : shaders) glDeleteShader(s);
    GLint linked = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &linked);
    if (!linked) {
        GLint len = 0;
        glGetProgramiv(prog, GL_INFO_LOG_LENGTH, &len);
        std::string log(len > 1 ? len : 1, '\0');
        glGetProgramInfoLog(prog, len, nullptr, log.data());
        std::fprintf(stderr, "[shader] link error (%s %s %s):\n%s\n", vs_.c_str(), fs_.c_str(),
                     cs_.c_str(), log.c_str());
        glDeleteProgram(prog);
        return 0;
    }
    return prog;
}

bool Program::loadGraphics(const std::string& vs, const std::string& fs, const std::string& gs) {
    vs_ = vs; fs_ = fs; gs_ = gs; cs_.clear();
    return reload();
}

bool Program::loadCompute(const std::string& cs) {
    vs_.clear(); fs_.clear(); gs_.clear(); cs_ = cs;
    return reload();
}

bool Program::reload() {
    GLuint p = build();
    if (!p) return false;
    if (id_) glDeleteProgram(id_);
    id_ = p;
    cache_.clear();
    return true;
}

GLint Program::loc(const char* name) {
    auto it = cache_.find(name);
    if (it != cache_.end()) return it->second;
    GLint l = glGetUniformLocation(id_, name);
    cache_[name] = l;
    return l;
}

// ------------------------------------------------------------------ render targets
void RenderTarget::create(int width, int height, GLenum internalFormat) {
    destroy();
    w = width; h = height;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexStorage2D(GL_TEXTURE_2D, 1, internalFormat, w, h);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        std::fprintf(stderr, "[gfx] framebuffer incomplete (%dx%d)\n", w, h);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void RenderTarget::destroy() {
    if (fbo) glDeleteFramebuffers(1, &fbo);
    if (tex) glDeleteTextures(1, &tex);
    fbo = tex = 0;
}

GLuint emptyVAO() {
    static GLuint vao = 0;
    if (!vao) glGenVertexArrays(1, &vao);
    return vao;
}

void drawFullscreen() {
    glBindVertexArray(emptyVAO());
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

}  // namespace gfx
