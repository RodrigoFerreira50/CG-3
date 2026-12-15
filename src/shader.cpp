// Leitura, compilação e ligação dos shaders, e envio dos uniforms (ver shader.h).
#include "shader.h"

#include <glm/gtc/type_ptr.hpp>

#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <vector>

std::string Shader::searchDir_ = "shaders/";  // relativo à pasta de onde o programa corre

// O programa é apagado da GPU quando o objeto desaparece.
Shader::~Shader() {
    if (program_) glDeleteProgram(program_);
}

//--------------------------------------------------------------------------------
// O GLSL não tem #include: esta função lê o ficheiro linha a linha e, onde encontra `#include "x"`,
// cola o conteúdo de x (que também pode ter includes, até 8 níveis).
std::string Shader::readWithIncludes(const std::string& path, int depth) {
    if (depth > 8) throw std::runtime_error("include depth exceeded at " + path);
    std::ifstream in(searchDir_ + path);
    if (!in) throw std::runtime_error("cannot open shader file " + searchDir_ + path);

    std::ostringstream out;
    std::string line;
    int lineNo = 0;
    while (std::getline(in, line)) {
        ++lineNo;
        auto pos = line.find("#include");
        if (pos != std::string::npos && line.find_first_not_of(" \t") == pos) {  // só no início da linha
            auto a = line.find('"', pos);
            auto b = line.find('"', a + 1);
            if (a == std::string::npos || b == std::string::npos)
                throw std::runtime_error("bad #include in " + path);
            out << readWithIncludes(line.substr(a + 1, b - a - 1), depth + 1);
            // depois do bloco colado, as linhas voltam a contar como no ficheiro original (erros certos)
            out << "#line " << lineNo + 1 << "\n";
        } else {
            out << line << '\n';
        }
    }
    return out.str();
}

//--------------------------------------------------------------------------------
// Compila um shader; se houver erro, lança uma exceção com o registo do compilador.
GLuint Shader::compile(GLenum type, const std::string& src, const std::string& path) {
    GLuint s = glCreateShader(type);
    const char* c = src.c_str();
    glShaderSource(s, 1, &c, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        glGetShaderiv(s, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len + 1, 0);
        glGetShaderInfoLog(s, len, nullptr, log.data());
        glDeleteShader(s);
        throw std::runtime_error("compile error in " + path + ":\n" + log.data());
    }
    return s;
}

//--------------------------------------------------------------------------------
// Guarda os nomes dos ficheiros e compila.
bool Shader::load(const std::string& vertPath, const std::string& fragPath) {
    vertPath_ = vertPath;
    fragPath_ = fragPath;
    return reload();
}

//--------------------------------------------------------------------------------
// Compila os dois shaders e liga-os num programa. Só substitui o programa antigo se tudo correr bem,
// por isso um erro ao editar um shader (tecla R) não estraga a imagem.
bool Shader::reload() {
    try {
        GLuint vs = compile(GL_VERTEX_SHADER, readWithIncludes(vertPath_), vertPath_);
        GLuint fs = compile(GL_FRAGMENT_SHADER, readWithIncludes(fragPath_), fragPath_);
        GLuint p = glCreateProgram();
        glAttachShader(p, vs);
        glAttachShader(p, fs);
        glLinkProgram(p);
        glDeleteShader(vs);
        glDeleteShader(fs);
        GLint ok = 0;
        glGetProgramiv(p, GL_LINK_STATUS, &ok);
        if (!ok) {
            GLint len = 0;
            glGetProgramiv(p, GL_INFO_LOG_LENGTH, &len);
            std::vector<char> log(len + 1, 0);
            glGetProgramInfoLog(p, len, nullptr, log.data());
            glDeleteProgram(p);
            throw std::runtime_error("link error (" + fragPath_ + "):\n" + log.data());
        }
        if (program_) glDeleteProgram(program_);
        program_ = p;
        cache_.clear();  // as localizações eram do programa antigo
        return true;
    } catch (const std::exception& e) {
        std::cerr << "[shader] " << e.what() << std::endl;
        return false;
    }
}

//--------------------------------------------------------------------------------
// Localização de um uniform: pede-se ao OpenGL só da primeira vez e depois vem da cache.
GLint Shader::location(const char* name) {
    auto it = cache_.find(name);
    if (it != cache_.end()) return it->second;
    GLint loc = glGetUniformLocation(program_, name);
    cache_[name] = loc;
    return loc;
}

// enviar uniforms de cada tipo
void Shader::set(const char* n, int v) { glUniform1i(location(n), v); }
void Shader::set(const char* n, float v) { glUniform1f(location(n), v); }
void Shader::set(const char* n, const glm::vec2& v) { glUniform2f(location(n), v.x, v.y); }
void Shader::set(const char* n, const glm::vec3& v) { glUniform3f(location(n), v.x, v.y, v.z); }
void Shader::set(const char* n, const glm::vec4& v) { glUniform4f(location(n), v.x, v.y, v.z, v.w); }
void Shader::set(const char* n, const glm::mat4& m) { glUniformMatrix4fv(location(n), 1, GL_FALSE, glm::value_ptr(m)); }
