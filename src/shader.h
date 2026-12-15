#pragma once
// Programa GLSL: lê o vertex shader e o fragment shader do disco, resolve as linhas `#include "ficheiro"`,
// compila, liga e guarda as localizações dos uniforms. Baseado na classe GLSLProgram do OpenGL 4 Shading
// Language Cookbook (ingredients/glslprogram.*).

#include <GL/glew.h>    // funções do OpenGL
#include <glm/glm.hpp>  // vetores e matrizes enviados como uniforms

#include <string>
#include <unordered_map>

class Shader {
public:
    // um Shader é dono do seu programa na GPU: não se copia
    Shader() = default;
    ~Shader();
    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;

    // Devolve false (e escreve o erro) se falhar; nesse caso fica o programa antigo.
    bool load(const std::string& vertPath, const std::string& fragPath);
    bool reload();  // volta a ler os ficheiros (tecla R)

    void use() const { glUseProgram(program_); }
    GLuint id() const { return program_; }

    // enviar um uniform pelo nome (int também serve para os samplers)
    void set(const char* name, int v);
    void set(const char* name, float v);
    void set(const char* name, const glm::vec2& v);
    void set(const char* name, const glm::vec3& v);
    void set(const char* name, const glm::vec4& v);
    void set(const char* name, const glm::mat4& m);

    // pasta onde estão os shaders (muda se o programa correr de outra pasta)
    static void setSearchDir(const std::string& dir) { searchDir_ = dir; }
    static const std::string& searchDir() { return searchDir_; }

private:
    GLint location(const char* name);  // glGetUniformLocation, com cache

    static std::string readWithIncludes(const std::string& path, int depth = 0);  // texto com os #include já colados
    static GLuint compile(GLenum type, const std::string& src, const std::string& path);

    GLuint program_ = 0;                            // id do programa ligado
    std::string vertPath_, fragPath_;               // ficheiros, para o reload
    std::unordered_map<std::string, GLint> cache_;  // nome do uniform -> localização
    static std::string searchDir_;                  // pasta dos shaders
};
