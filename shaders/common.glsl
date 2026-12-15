// Funções usadas por vários shaders (entram com #include "common.glsl", resolvido em shader.cpp).

const float PI = 3.14159265358979;

// luminância (pesos Rec. 601): o brilho que o olho vê numa cor
float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

// Números pseudo-aleatórios a partir de uma posição (Dave Hoskins, "hash without sine"): a mesma posição
// dá sempre o mesmo valor, por isso a pintura não muda de um frame para o outro.
float hash12(vec2 p) {  // um valor em [0,1)
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}
vec2 hash22(vec2 p) {  // dois valores em [0,1)
    vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.xx + p3.yz) * p3.zy);
}

// Ruído suave em [0,1]: valores aleatórios nos cantos de uma grelha, interpolados com uma curva suave
float vnoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    float a = hash12(i), b = hash12(i + vec2(1, 0));
    float c = hash12(i + vec2(0, 1)), d = hash12(i + vec2(1, 1));
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}
// fbm: 4 oitavas de ruído (cada uma com o dobro da frequência e metade da força), com mais detalhe
float fbm(vec2 p) {
    float s = 0.0, a = 0.5;
    for (int i = 0; i < 4; ++i) { s += a * vnoise(p); p = p * 2.03 + 17.1; a *= 0.5; }
    return s;
}

// RGB <-> HSV (tom, saturação, valor), na versão sem ifs de Sam Hocevar
vec3 rgb2hsv(vec3 c) {
    vec4 K = vec4(0.0, -1.0 / 3.0, 2.0 / 3.0, -1.0);
    vec4 p = mix(vec4(c.bg, K.wz), vec4(c.gb, K.xy), step(c.b, c.g));
    vec4 q = mix(vec4(p.xyw, c.r), vec4(c.r, p.yzx), step(p.x, c.r));
    float d = q.x - min(q.w, q.y);
    float e = 1.0e-10;
    return vec3(abs(q.z + (q.w - q.y) / (6.0 * d + e)), d / (q.x + e), q.x);
}
vec3 hsv2rgb(vec3 c) {
    vec3 p = abs(fract(c.xxx + vec3(1.0, 2.0 / 3.0, 1.0 / 3.0)) * 6.0 - 3.0);
    return c.z * mix(vec3(1.0), clamp(p - 1.0, 0.0, 1.0), c.y);
}

// Mistura dois tons pelo caminho mais curto no círculo das cores (0.95 e 0.05 ficam perto do vermelho)
float mixHue(float a, float b, float t) {
    float d = b - a;
    d -= floor(d + 0.5);
    return fract(a + d * t);
}

// roda o vetor v de a radianos
vec2 rotate2(vec2 v, float a) {
    float c = cos(a), s = sin(a);
    return vec2(c * v.x - s * v.y, s * v.x + c * v.y);
}
