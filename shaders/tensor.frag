#version 330 core
// PASSAGEM 2: campo de direções que segue os contornos, passo 1: gradiente da luminância.
// Aplica-se à luminância uma máscara 3x3 de derivada, separável:  [w0 w1 w0]^T x [-1 0 1]
//      Sobel   (w0,w1) = (1, 2)    pipeline base
//      Scharr  (w0,w1) = (3,10)    variante 1 (responde quase igual em todas as direções)
//      Prewitt (w0,w1) = (1, 1)    variante 7
// Saída (Raw = 0): tensor de estrutura  (E, F, G) = (gx^2, gx*gy, gy^2)
// Saída (Raw = 1): o próprio gradiente (gx, gy), usado nos testes (evaluation.cpp).
#include "common.glsl"

in vec2 vUV;
layout(location = 0) out vec4 FragColor;

uniform sampler2D Src;    // imagem pré-filtrada
uniform vec2 Resolution;
uniform int Op;           // 0 Sobel, 1 Scharr, 2 Prewitt
uniform int Raw;          // 1: escrever o gradiente em vez do tensor

// luminância no píxel p; fora da imagem repete a borda
float L(ivec2 p) {
    p = clamp(p, ivec2(0), ivec2(Resolution) - 1);
    return luma(texelFetch(Src, p, 0).rgb);
}

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);

    vec2 w = (Op == 1) ? vec2(3.0, 10.0) : (Op == 2) ? vec2(1.0, 1.0) : vec2(1.0, 2.0);
    float norm = 1.0 / (2.0 * (2.0 * w.x + w.y));  // numa rampa de inclinação 1 o resultado é 1

    // os 8 vizinhos (t = cima, b = baixo, l = esquerda, r = direita, m/c = meio)
    float tl = L(p + ivec2(-1, 1)), tc = L(p + ivec2(0, 1)), tr = L(p + ivec2(1, 1));
    float ml = L(p + ivec2(-1, 0)),                          mr = L(p + ivec2(1, 0));
    float bl = L(p + ivec2(-1, -1)), bc = L(p + ivec2(0, -1)), br = L(p + ivec2(1, -1));

    float gx = (w.x * (tr - tl) + w.y * (mr - ml) + w.x * (br - bl)) * norm;
    float gy = (w.x * (tl - bl) + w.y * (tc - bc) + w.x * (tr - br)) * norm;

    if (Raw == 1)
        FragColor = vec4(gx, gy, 0.0, 1.0);
    else
        FragColor = vec4(gx * gx, gx * gy, gy * gy, 1.0);
}
