#version 330 core
// Texto das teclas na janela: os quadrados das letras vêm em píxeis do framebuffer.
layout(location = 0) in vec2 vertexPosition;  // em píxeis
layout(location = 1) in vec2 vertexUV;      // posição na imagem da fonte
layout(location = 2) in vec4 vertexColor;   // cor RGBA do texto

uniform mat4 MVP;   // glm::ortho(0, largura, altura, 0): origem no canto superior esquerdo

out vec2 UV;
out vec4 Color;

void main() {
    UV = vertexUV;
    Color = vertexColor;
    gl_Position = MVP * vec4(vertexPosition, 0.0, 1.0);
}
