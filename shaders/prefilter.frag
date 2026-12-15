#version 330 core
// PASSAGEM 1: filtrar a fotografia antes de se tirarem as cores das pinceladas.
//   Mode 0: nenhum filtro
//   Mode 1: filtro bilateral, que preserva as arestas (variante 6): tira o ruído da câmara e mantém os
//           contornos nítidos. Peso de cada vizinho: w = Gs(|dp|) * Gr(|dI|) (distância e diferença de cor)
//   Mode 2: mediana 3x3 (variante 9): tira pontos isolados (sal e pimenta)
// Reflexos na água de Giverny (variante 5, opcional): abaixo da linha de água a imagem é deslocada na
// horizontal por ondas (senos) e esborratada na vertical, como os reflexos num lago.
#include "common.glsl"

in vec2 vUV;
layout(location = 0) out vec4 FragColor;

uniform sampler2D Src;      // a fotografia
uniform vec2 Resolution;    // tamanho da imagem em píxeis
uniform int Mode;           // filtro (ver acima)
uniform int Water;          // 1: ondas na água
uniform float WaterLine;   // fração da altura, a contar de baixo
uniform float Time;         // segundos (as ondas mexem-se)

vec3 src(vec2 p) {  // cor da fotografia no píxel p
    return texture(Src, p / Resolution).rgb;
}

// Filtro bilateral 7x7: média dos vizinhos, pesada pela distância (sigmaS) e pela diferença de cor
// (sigmaR). Do outro lado de uma aresta a cor é muito diferente, o peso é quase 0 e a aresta fica.
vec3 bilateral(vec2 p) {
    const int R = 3;            // raio em píxeis
    const float sigmaS = 2.5;   // distância
    const float sigmaR = 0.10;  // diferença de cor
    vec3 c0 = src(p);
    vec3 sum = vec3(0.0);
    float wsum = 0.0;
    for (int j = -R; j <= R; ++j) {
        for (int i = -R; i <= R; ++i) {
            vec3 c = src(p + vec2(i, j));
            vec3 d = c - c0;
            float ws = exp(-float(i * i + j * j) / (2.0 * sigmaS * sigmaS));
            float wr = exp(-dot(d, d) / (2.0 * sigmaR * sigmaR));
            sum += c * ws * wr;
            wsum += ws * wr;
        }
    }
    return sum / wsum;
}

// Mediana de 9 valores com uma rede de trocas min/max, sem ordenar tudo (M. McGuire, "A fast,
// small-radius GPU median filter", ShaderX6). Faz-se em cada canal de cor.
#define s2(a, b) { vec3 t = a; a = min(t, b); b = max(t, b); }
#define mn3(a, b, c) s2(a, b); s2(a, c);
#define mx3(a, b, c) s2(b, c); s2(a, c);
#define mnmx3(a, b, c) mx3(a, b, c); s2(a, b);
#define mnmx4(a, b, c, d) s2(a, b); s2(c, d); s2(a, c); s2(b, d);
#define mnmx5(a, b, c, d, e) s2(a, b); s2(c, d); mn3(a, c, e); mx3(b, d, e);
#define mnmx6(a, b, c, d, e, f) s2(a, d); s2(b, e); s2(c, f); mn3(a, b, c); mx3(d, e, f);

vec3 median3x3(vec2 p) {
    vec3 v[9];
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i)
            v[(j + 1) * 3 + (i + 1)] = src(p + vec2(i, j));
    mnmx6(v[0], v[1], v[2], v[3], v[4], v[5]);
    mnmx5(v[1], v[2], v[3], v[4], v[6]);
    mnmx4(v[2], v[3], v[4], v[7]);
    mnmx3(v[3], v[4], v[8]);
    return v[4];
}

// cor filtrada com o filtro escolhido
vec3 filtered(vec2 p) {
    if (Mode == 1) return bilateral(p);
    if (Mode == 2) return median3x3(p);
    return src(p);
}

void main() {
    vec2 p = gl_FragCoord.xy;                // este píxel
    float yLine = WaterLine * Resolution.y;  // linha de água em píxeis

    if (Water == 1 && p.y < yLine) {
        // profundidade: 0 na linha de água (longe), 1 em baixo (perto de quem vê)
        float depth = 1.0 - p.y / yLine;
        // perspetiva: perto do horizonte as ondas são finas e juntas; perto de quem vê, largas
        float wave = 0.010 * Resolution.y * (0.25 + depth);
        float freq = 0.55 / (0.08 + depth * 1.6);           // radianos por píxel em y
        float phase = p.y * freq + Time * 1.5;
        // um pouco de ruído, para as ondas não serem regulares
        float n = vnoise(vec2(p.y * 0.08, Time * 0.3)) - 0.5;
        float dx = wave * (sin(phase) * 0.7 + sin(phase * 2.31 + 1.7) * 0.3 + n * 0.8);

        // riscos verticais como os reflexos: média ao longo de y, mais compridos perto de quem vê
        float streak = (3.0 + 22.0 * depth) * (Resolution.y / 1000.0);
        vec3 sum = vec3(0.0);
        float wsum = 0.0;
        for (int k = -4; k <= 4; ++k) {
            float t = float(k) / 4.0;
            float w = exp(-2.0 * t * t);
            vec2 q = vec2(p.x + dx, p.y + t * streak);
            q.y = min(q.y, yLine - 1.0);  // não ir buscar cor acima da margem
            sum += filtered(q) * w;
            wsum += w;
        }
        vec3 c = sum / wsum;
        // tom do lago, mais frio e um pouco mais escuro, e um brilho leve no topo das ondas
        c = mix(c, c * vec3(0.86, 0.95, 1.05), 0.35 * depth + 0.1);
        c += 0.035 * smoothstep(0.85, 1.0, sin(phase)) * (1.0 - depth);
        FragColor = vec4(c, 1.0);
        return;
    }
    FragColor = vec4(filtered(p), 1.0);
}
