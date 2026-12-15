#version 330 core
// Vertex shader de todas as passagens: o quadrado com textura que cobre o ecrã. O trabalho está todo no
// fragment shader, que corre uma vez por píxel do FBO.
layout(location = 0) in vec2 vertexPosition;  // canto do quadrado, de -1 a 1
layout(location = 1) in vec2 vertexUV;        // coordenadas de textura, de 0 a 1

uniform mat4 MVP;   // identidade nas passagens dos FBOs; na janela, a escala que põe as barras

out vec2 vUV;  // interpolado para cada píxel

void main() {
    vUV = vertexUV;
    gl_Position = MVP * vec4(vertexPosition, 0.0, 1.0);
}
