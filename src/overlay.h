#pragma once
// Texto 2D por cima da janela (a lista das teclas). Só se desenha na janela e nunca nos FBOs, por isso
// não aparece no PNG gravado. As letras vêm de uma imagem com todos os caracteres Latin-1 de uma fonte
// monoespaçada (assets/font.png, feita por tools/make_font.py): cada letra é um quadrado com textura.

#include "shader.h"  // o shader do texto (overlay.vert / overlay.frag)

#include <GL/glew.h>
#include <glm/glm.hpp>

#include <string>
#include <vector>

class Overlay {
public:
    bool init(const std::string& fontPath);  // lê a imagem da fonte e prepara o VAO/VBO
    void destroy();

    // Posições em píxeis do framebuffer, com a origem no canto superior esquerdo.
    // text junta as letras à lista deste frame; size é a altura da linha em píxeis.
    void text(float x, float y, const std::string& utf8, float size, const glm::vec4& color);
    float textWidth(const std::string& utf8, float size) const;  // largura do texto em píxeis

    void draw(int fbWidth, int fbHeight);   // envia os quadrados deste frame para a GPU e desenha-os

private:
    // um quadrado (dois triângulos) com as coordenadas de textura de uma letra
    void quad(float x0, float y0, float x1, float y1, glm::vec2 uv0, glm::vec2 uv1, const glm::vec4& c);
    static std::vector<unsigned> latin1(const std::string& utf8);  // UTF-8 -> códigos Latin-1
    float cellW() const;  // largura e altura de uma letra na imagem da fonte
    float cellH() const;

    Shader shader_;
    GLuint fontTex_ = 0, vao_ = 0, vbo_ = 0;  // textura da fonte, VAO e VBO
    int atlasW_ = 0, atlasH_ = 0;             // tamanho da imagem da fonte
    std::vector<float> vertices_;   // vértices deste frame: x, y, u, v, r, g, b, a
};
