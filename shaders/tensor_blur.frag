#version 330 core
// PASSAGENS 3/4: campo de direções que segue os contornos, passo 2.
// Gaussiana separável sobre o tensor de estrutura. Faz-se a média do tensor e não do gradiente: dos dois
// lados de uma linha fina os gradientes são opostos e anulavam-se, mas os tensores (gx^2...) não.
// Na segunda passagem (vertical) calculam-se os valores e vetores próprios do tensor suavizado
// (Kyprianidis et al. 2009):
//   lambda1,2 = (E+G +- sqrt((E-G)^2 + 4F^2)) / 2
//   vetor próprio maior g = direção dominante do gradiente
//   tangente t = (-g.y, g.x)       -> as pinceladas seguem os contornos em vez de os cruzar
//   anisotropia A = (l1 - l2) / (l1 + l2)   (0 sem direção, 1 aresta bem definida)
// Saída: (t.x, t.y, A, sqrt(l1))
#include "common.glsl"

in vec2 vUV;
layout(location = 0) out vec4 FragColor;

uniform sampler2D Src;    // tensor (1.ª passagem) ou tensor já desfocado na horizontal (2.ª)
uniform vec2 Resolution;
uniform vec2 Direction;   // (1,0) horizontal ou (0,1) vertical
uniform float Sigma;      // desvio padrão da Gaussiana em píxeis
uniform int ComputeFlow;  // 1 na segunda passagem: calcular a direção

void main() {
    vec2 p = gl_FragCoord.xy;
    int R = int(ceil(2.5 * Sigma));  // depois de 2,5 sigma os pesos são quase 0
    vec3 sum = vec3(0.0);
    float wsum = 0.0;
    for (int i = -R; i <= R; ++i) {
        float w = exp(-float(i * i) / (2.0 * Sigma * Sigma));
        vec2 q = clamp(p + Direction * float(i), vec2(0.5), Resolution - 0.5);
        sum += texture(Src, q / Resolution).rgb * w;
        wsum += w;
    }
    vec3 T = sum / wsum;  // (E, F, G)

    if (ComputeFlow == 0) {
        FragColor = vec4(T, 1.0);
        return;
    }

    float E = T.x, F = T.y, G = T.z;
    float root = sqrt(max((E - G) * (E - G) + 4.0 * F * F, 0.0));
    float l1 = 0.5 * (E + G + root);
    float l2 = 0.5 * (E + G - root);

    // vetor próprio maior, com a fórmula que dá menos erro numérico em cada caso
    vec2 g = (E >= G) ? vec2(l1 - G, F) : vec2(F, l1 - E);
    float len = length(g);
    g = (len > 1e-8) ? g / len : vec2(1.0, 0.0);  // zona lisa -> pinceladas horizontais
    vec2 t = vec2(-g.y, g.x);

    // anisotropia: quão forte é a direção
    float A = (l1 + l2 > 1e-8) ? (l1 - l2) / (l1 + l2) : 0.0;
    FragColor = vec4(t, A, sqrt(max(l1, 0.0)));
}
