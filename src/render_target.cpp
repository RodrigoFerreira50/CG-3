// Texturas e FBOs usados pelas passagens do pipeline (ver render_target.h).
#include "render_target.h"

#include <iostream>

//--------------------------------------------------------------------------------
// Cria uma textura 2D com os píxeis de data (ou vazia, se data for nullptr), sem mipmaps.
GLuint createTexture(int w, int h, GLenum internalFormat, GLenum format, GLenum type,
                     const void* data, GLenum filter) {
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);  // linhas sem alinhamento a 4 bytes (imagens RGB de largura ímpar)
    glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, w, h, 0, format, type, data);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);  // só o nível 0: a textura fica completa sem mipmaps
    return t;
}

//--------------------------------------------------------------------------------
// Cria o FBO com uma textura por formato e diz ao OpenGL que o shader escreve em todas (glDrawBuffers).
bool RenderTarget::create(int w, int h, const std::vector<GLenum>& formats, GLenum filter) {
    destroy();  // se já existia (ex.: outra imagem), apaga o antigo
    width = w;
    height = h;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);

    std::vector<GLenum> drawBuffers;
    for (size_t i = 0; i < formats.size(); ++i) {
        GLenum type = (formats[i] == GL_RGBA8) ? GL_UNSIGNED_BYTE : GL_FLOAT;  // 8 bits ou vírgula flutuante
        GLuint t = createTexture(w, h, formats[i], GL_RGBA, type, nullptr, filter);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GLenum(GL_COLOR_ATTACHMENT0 + i), GL_TEXTURE_2D, t, 0);
        tex.push_back(t);
        drawBuffers.push_back(GLenum(GL_COLOR_ATTACHMENT0 + i));
    }
    glDrawBuffers(GLsizei(drawBuffers.size()), drawBuffers.data());

    GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);  // o FBO está pronto a usar?
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "[fbo] incomplete framebuffer: 0x" << std::hex << status << std::dec << std::endl;
        return false;
    }
    return true;
}

// Apaga as texturas e o FBO da placa gráfica.
void RenderTarget::destroy() {
    if (!tex.empty()) glDeleteTextures(GLsizei(tex.size()), tex.data());
    tex.clear();
    if (fbo) glDeleteFramebuffers(1, &fbo);
    fbo = 0;
}

// A partir daqui desenha-se para este FBO, com o viewport do tamanho das suas texturas.
void RenderTarget::bind() const {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, width, height);
}
