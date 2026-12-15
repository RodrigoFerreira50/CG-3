#version 330 core
// PASSAGEM 6a: altura total da tela, escrita uma vez por píxel numa textura R32F.
//
// h(x,y) = tinta(x,y) * Relief + linho(x,y) * Canvas * (1 - cobertura)
//
// Depois o composite.frag lê os 3x3 vizinhos desta textura para tirar as normais, em vez de voltar a
// calcular a trama do linho (3 chamadas de ruído) 8 vezes por píxel.
#include "common.glsl"

in vec2 vUV;
layout(location = 0) out vec4 FragColor;

uniform sampler2D PaintHeight;   // r: altura, g: cobertura, b: brilho (da passagem 5)
uniform vec2 Resolution;
uniform float Canvas;            // força do linho
uniform float Relief;            // força do impasto

// Linho em tafetá: os fios da teia (verticais) e da trama (horizontais) passam alternadamente por cima e
// por baixo; os nós (espessura irregular dos fios) e o ruído das fibras fazem com que pareça linho.
float linen(vec2 p) {
    float P = max(3.0, max(Resolution.x, Resolution.y) / 450.0);  // distância entre fios em píxeis
    vec2 q = p / P;
    vec2 c = floor(q), f = fract(q);
    // espessura de cada fio, que varia devagar ao longo dele
    float slubX = 0.75 + 0.5 * vnoise(vec2(c.x * 1.7, q.y * 0.15));
    float slubY = 0.75 + 0.5 * vnoise(vec2(q.x * 0.15, c.y * 1.9 + 40.0));
    // perfil redondo de cada fio
    float warp = pow(sin(PI * f.x), 0.8) * slubX;
    float weft = pow(sin(PI * f.y), 0.8) * slubY;
    bool over = mod(c.x + c.y, 2.0) > 0.5;  // xadrez: que fio passa por cima
    float top = over ? warp : weft;
    float bot = over ? weft : warp;
    float h = max(top, 0.55 * bot);
    h += 0.15 * (vnoise(p * 0.9) - 0.5);  // fibras
    return h;
}

void main() {
    ivec2 ip = ivec2(gl_FragCoord.xy);
    float paint = texelFetch(PaintHeight, ip, 0).r * Relief;
    // a trama vê-se através da tinta fina e desaparece debaixo do impasto grosso
    float grain = Canvas * 0.22 * linen(vec2(ip) + 0.5) * (1.0 - 0.8 * smoothstep(0.0, 0.6, paint));
    FragColor = vec4(paint + grain, 0.0, 0.0, 1.0);
}
