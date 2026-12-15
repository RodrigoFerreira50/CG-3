// Texto por cima da janela, desenhado com a imagem da fonte (ver overlay.h).
#include "overlay.h"

#include "stb_image.h"  // ler a imagem da fonte

#include <glm/gtc/matrix_transform.hpp>  // glm::ortho

#include <iostream>

namespace {
const int kCols = 16, kRows = 14, kFirst = 32;   // 16 x 14 letras, a começar no espaço (tools/make_font.py)
const int kPad = 4;                              // margem vazia à volta de cada letra (evita ver a letra vizinha)
}

// largura de uma letra e altura da linha, em píxeis da imagem da fonte (a célula menos a margem)
float Overlay::cellW() const { return atlasW_ / float(kCols) - 2 * kPad; }
float Overlay::cellH() const { return atlasH_ / float(kRows) - 2 * kPad; }

//--------------------------------------------------------------------------------
// Lê a imagem da fonte para uma textura de um só canal (GL_R8) e prepara o VAO/VBO dos quadrados.
bool Overlay::init(const std::string& fontPath) {
    int n = 0;
    stbi_set_flip_vertically_on_load(0);   // a linha 0 fica em cima: v cresce para baixo
    unsigned char* data = stbi_load(fontPath.c_str(), &atlasW_, &atlasH_, &n, 1);
    stbi_set_flip_vertically_on_load(1);  // repõe o que o resto do programa usa
    if (!data) {
        std::cerr << "[overlay] cannot load " << fontPath << ": key help disabled" << std::endl;
        return false;
    }
    glGenTextures(1, &fontTex_);
    glBindTexture(GL_TEXTURE_2D, fontTex_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, atlasW_, atlasH_, 0, GL_RED, GL_UNSIGNED_BYTE, data);
    stbi_image_free(data);
    // as letras desenham-se ~3x mais pequenas do que na imagem: os mipmaps evitam o serrilhado
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    if (!shader_.load("overlay.vert", "overlay.frag")) return false;

    glGenVertexArrays(1, &vao_);
    glBindVertexArray(vao_);
    glGenBuffers(1, &vbo_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    // cada vértice tem 8 floats: posição (0), coordenadas de textura (1) e cor RGBA (2)
    const GLsizei stride = 8 * sizeof(float);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride, (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride, (void*)(2 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, (void*)(4 * sizeof(float)));
    glBindVertexArray(0);
    return true;
}

// Apaga a textura, o VBO e o VAO.
void Overlay::destroy() {
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
    if (fontTex_) glDeleteTextures(1, &fontTex_);
    vbo_ = vao_ = fontTex_ = 0;
}

// Junta à lista dois triângulos com a cor c, de (x0,y0) a (x1,y1) e de uv0 a uv1 na imagem da fonte.
void Overlay::quad(float x0, float y0, float x1, float y1, glm::vec2 uv0, glm::vec2 uv1,
                   const glm::vec4& c) {
    const float v[6][4] = {{x0, y0, uv0.x, uv0.y}, {x1, y0, uv1.x, uv0.y}, {x1, y1, uv1.x, uv1.y},
                           {x0, y0, uv0.x, uv0.y}, {x1, y1, uv1.x, uv1.y}, {x0, y1, uv0.x, uv1.y}};
    for (const auto& p : v)
        vertices_.insert(vertices_.end(), {p[0], p[1], p[2], p[3], c.r, c.g, c.b, c.a});
}

// O texto do código está em UTF-8 (ex.: "é" são 2 bytes); a imagem só tem Latin-1 (um código por letra).
std::vector<unsigned> Overlay::latin1(const std::string& s) {
    std::vector<unsigned> out;
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned char c = s[i];
        if (c < 0x80) out.push_back(c);
        else if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) out.push_back(((c & 0x1F) << 6) | (s[++i] & 0x3F));
        else out.push_back('?');
    }
    return out;
}

// Largura do texto: todas as letras têm a mesma largura (fonte monoespaçada).
float Overlay::textWidth(const std::string& utf8, float size) const {
    if (!atlasH_) return 0.0f;
    return size * cellW() / cellH() * latin1(utf8).size();
}

//--------------------------------------------------------------------------------
// Uma letra = um quadrado com a parte da imagem da fonte onde ela está. size = altura da linha em píxeis.
void Overlay::text(float x, float y, const std::string& utf8, float size, const glm::vec4& color) {
    if (!fontTex_) return;
    const float cellU = 1.0f / kCols, cellV = 1.0f / kRows;
    const float k = size / cellH();                 // píxeis da fonte -> píxeis do ecrã
    const float cw = cellW() * k, pad = kPad * k;   // o quadrado também cobre a margem
    for (unsigned c : latin1(utf8)) {
        if (c > kFirst && c < 256 && (c < 127 || c >= 160)) {  // o espaço e os códigos de controlo não se desenham
            int i = int(c) - kFirst;  // posição da letra na grelha
            glm::vec2 uv0((i % kCols) * cellU, (i / kCols) * cellV);
            quad(x - pad, y - pad, x + cw + pad, y + size + pad, uv0, uv0 + glm::vec2(cellU, cellV), color);
        }
        x += cw;  // a próxima letra fica à direita
    }
}

//--------------------------------------------------------------------------------
// Desenha de uma vez todas as letras deste frame na janela (framebuffer 0), com transparência.
void Overlay::draw(int fbWidth, int fbHeight) {
    if (!fontTex_ || vertices_.empty()) {
        vertices_.clear();
        return;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, fbWidth, fbHeight);
    glEnable(GL_BLEND);  // a letra mistura-se com a pintura por baixo
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    shader_.use();
    // projeção ortográfica em píxeis, com y para baixo (0 no topo, como as posições do texto)
    shader_.set("MVP", glm::ortho(0.0f, float(fbWidth), float(fbHeight), 0.0f));
    shader_.set("Font", 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, fontTex_);

    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, vertices_.size() * sizeof(float), vertices_.data(), GL_DYNAMIC_DRAW);  // muda a cada frame
    glDrawArrays(GL_TRIANGLES, 0, GLsizei(vertices_.size() / 8));
    glBindVertexArray(0);

    glDisable(GL_BLEND);
    vertices_.clear();  // o próximo frame começa vazio
}
