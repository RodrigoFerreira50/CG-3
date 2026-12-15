#version 330 core
// Passagem da janela: mostra a pintura, a original ou uma das vistas de depuração usadas para avaliar o
// pipeline (tecla V).
//   0 pintura   1 original   2 lado a lado (original | pintura)
//   3 campo de direções (convolução ao longo das linhas, LIC; o tom é o ângulo da pincelada)
//   4 força das arestas   5 imagem pré-filtrada   6 altura do impasto
#include "common.glsl"

in vec2 vUV;
layout(location = 0) out vec4 FragColor;

uniform sampler2D Final;     // a pintura (ou uma vista da variante 4)
uniform sampler2D Original;  // a fotografia
uniform sampler2D Flow;      // campo de direções
uniform sampler2D Pre;       // imagem pré-filtrada
uniform sampler2D Height;    // altura da tinta
uniform int Mode;            // o que mostrar (ver acima)
uniform float Split;         // posição da divisória (0 a 1)
uniform vec2 Resolution;

// tangente do campo de direções no ponto p (em píxeis)
vec2 flowDir(vec2 p) {
    ivec2 ip = clamp(ivec2(p), ivec2(0), ivec2(Resolution) - 1);
    return texelFetch(Flow, ip, 0).xy;
}

// LIC: média de ruído branco ao longo das linhas do campo de tangentes (14 passos para cada lado). O
// ruído fica esticado na direção das pinceladas, por isso vêem-se as linhas do campo.
vec3 lic(vec2 uv) {
    vec2 p0 = uv * Resolution;
    float cell = max(1.0, Resolution.x / 900.0);
    float sum = hash12(floor(p0 / cell));
    float cnt = 1.0;
    for (int dir = -1; dir <= 1; dir += 2) {
        vec2 p = p0;
        vec2 t = flowDir(p) * float(dir);
        for (int k = 0; k < 14; ++k) {
            p += t * cell;
            vec2 nt = flowDir(p);
            if (dot(nt, t) < 0.0) nt = -nt;  // t e -t são a mesma direção: não andar para trás
            t = nt;
            sum += hash12(floor(p / cell));
            cnt += 1.0;
        }
    }
    float v = sum / cnt;
    v = clamp((v - 0.5) * 2.5 + 0.5, 0.0, 1.0);  // mais contraste
    vec4 f = texelFetch(Flow, ivec2(p0), 0);
    float hue = fract(atan(f.y, f.x) / PI);  // orientação módulo 180°
    return hsv2rgb(vec3(hue, 0.55 * f.z, 0.25 + 0.75 * v));
}

void main() {
    vec2 uv = vUV;
    vec3 c;
    if (Mode == 1) {
        c = texture(Original, uv).rgb;
    } else if (Mode == 2) {
        c = (uv.x < Split) ? texture(Original, uv).rgb : texture(Final, uv).rgb;
        if (abs(uv.x - Split) * Resolution.x < 1.5) c = vec3(1.0);  // linha branca na divisória
    } else if (Mode == 3) {
        c = lic(uv);
    } else if (Mode == 4) {
        float m = texture(Flow, uv).w;
        c = vec3(1.0 - clamp(m * 12.0, 0.0, 1.0));
    } else if (Mode == 5) {
        c = texture(Pre, uv).rgb;
    } else if (Mode == 6) {
        c = vec3(texture(Height, uv).r);
    } else {
        c = texture(Final, uv).rgb;
    }
    FragColor = vec4(c, 1.0);
}
