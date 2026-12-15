#pragma once
// FBO (Framebuffer Object): desenha-se para texturas em vez de para a janela. Pode ter várias texturas de
// cor (MRT), e o fragment shader escreve uma saída em cada uma.

#include <GL/glew.h>

#include <vector>

struct RenderTarget {
    GLuint fbo = 0;
    std::vector<GLuint> tex;   // uma textura por saída de cor
    int width = 0, height = 0; // tamanho em píxeis

    // formats: formato interno de cada textura (ex.: GL_RGBA16F, GL_RGBA8)
    bool create(int w, int h, const std::vector<GLenum>& formats, GLenum filter = GL_LINEAR);
    void destroy();
    void bind() const;   // liga o FBO e ajusta o viewport ao seu tamanho

    GLuint color(int i = 0) const { return tex.at(i); }
};

// Cria uma textura 2D que não se repete nas bordas (clamp to edge).
GLuint createTexture(int w, int h, GLenum internalFormat, GLenum format, GLenum type,
                     const void* data, GLenum filter = GL_LINEAR);
