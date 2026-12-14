// Small OpenGL helpers: shader programs (with #include support), textures, FBOs.
#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <string>
#include <vector>
#include <unordered_map>

namespace gfx {

// Directory that holds the .glsl/.vert/.frag files. Set once at startup.
void setShaderDir(const std::string& dir);
const std::string& shaderDir();

// Locate the shader directory: next to the executable, then the source tree.
std::string findShaderDir(const char* argv0);

class Program {
public:
    Program() = default;
    ~Program();
    Program(const Program&) = delete;
    Program& operator=(const Program&) = delete;

    // Each stage is a file name relative to the shader dir (empty = unused stage).
    bool loadGraphics(const std::string& vs, const std::string& fs, const std::string& gs = "");
    bool loadCompute(const std::string& cs);
    bool reload();  // re-reads files; keeps the old program if compilation fails

    void use() const { glUseProgram(id_); }
    GLuint id() const { return id_; }
    bool valid() const { return id_ != 0; }

    GLint loc(const char* name);
    void set(const char* n, int v)              { glUniform1i(loc(n), v); }
    void set(const char* n, float v)            { glUniform1f(loc(n), v); }
    void set(const char* n, const glm::vec2& v) { glUniform2fv(loc(n), 1, &v[0]); }
    void set(const char* n, const glm::vec3& v) { glUniform3fv(loc(n), 1, &v[0]); }
    void set(const char* n, const glm::vec4& v) { glUniform4fv(loc(n), 1, &v[0]); }
    void set(const char* n, const glm::mat4& m) { glUniformMatrix4fv(loc(n), 1, GL_FALSE, &m[0][0]); }

private:
    GLuint build();
    GLuint id_ = 0;
    std::string vs_, fs_, gs_, cs_;
    std::unordered_map<std::string, GLint> cache_;
};

// 2D texture + framebuffer pair used for render targets.
struct RenderTarget {
    GLuint fbo = 0, tex = 0;
    int w = 0, h = 0;
    void create(int width, int height, GLenum internalFormat);
    void destroy();
};

GLuint emptyVAO();  // for attribute-less full-screen triangles
void drawFullscreen();

}  // namespace gfx
