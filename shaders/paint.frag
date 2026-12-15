#version 330 core
// PASSAGEM 5: o pintor. Os números (2)..(5) são as etapas do enunciado.
//
//  (2) Pinceladas: o ecrã divide-se em células do tamanho do pincel (Brush) e cada célula tem uma
//      pincelada (uma elipse alongada e com bordas irregulares) num sítio aleatório, virada segundo a
//      tangente t do campo de direções no seu centro. Cada píxel fica com a pincelada de maior
//      prioridade que o cobre (ordem aleatória do pintor), por isso as pinceladas sobrepõem-se.
//  (2) Kuwahara anisotrópico: a cor da pincelada sai de quatro setores alongados (quadrantes de uma
//      elipse alinhada com t e n); ganha o setor com menor variância de cor -> pinceladas de cor
//      lisa e bordas nítidas. Com Iso = 1 (variante 0) usa-se o Kuwahara clássico, com quadrados
//      alinhados com os eixos, e pinceladas redondas sem direção.
//  (3) Cor partida em HSV: desvios de tom, fixos, por pincelada e por micro-pincelada (mistura ótica),
//      mais saturação nos tons pastel e escuros luminosos em vez de pretos.
//  (4) Tons de Monet: sombras violeta/ultramarino e luzes douradas. Preset != 0 -> paletas da hora do
//      dia (variante 8).
//  (5) A altura da tinta (sulcos das cerdas na direção de n) vai para uma segunda textura (MRT), para a
//      passagem do impasto.
//  Layer 1/2 -> camada grossa por baixo e depois pinceladas de detalhe (variante 2).
//  Pointillism = 1 -> pontos de Seurat sobre um fundo claro (variante 3).
#include "common.glsl"

in vec2 vUV;
layout(location = 0) out vec4 FragColor;   // cor da tinta
layout(location = 1) out vec4 FragHeight;  // r: altura da tinta, g: cobertura, b: brilho (gloss)

uniform sampler2D Src;          // fotografia pré-filtrada
uniform sampler2D Flow;         // (t.x, t.y, anisotropia, força do gradiente)
uniform sampler2D UnderColor;   // camada de baixo (só na camada 2)
uniform sampler2D UnderHeight;  // altura da camada de baixo
uniform vec2 Resolution;
uniform float Brush;            // tamanho da célula de cada pincelada, em píxeis
uniform float Broken;           // intensidade da cor partida [0,1]
uniform int Iso;                // 1: Kuwahara isotrópico e pinceladas redondas (V0)
uniform int Layer;              // 0 uma só camada, 1 camada de baixo, 2 detalhe por cima
uniform int Pointillism;        // 1: pontilhismo (V3)
uniform int Preset;             // paleta (V8)
uniform int Water;              // 1: água com pinceladas horizontais (V5)
uniform int Knife;              // variante 4: perfil da espátula
uniform float WaterLine;        // linha de água (fração da altura)

// ---------------------------------------------------------------------------
// cor da imagem pré-filtrada no ponto p (em píxeis)
vec3 srcAt(vec2 p) { return textureLod(Src, p / Resolution, 0.0).rgb; }

// campo de direções no ponto p
vec4 flowAt(vec2 p) {
    // o píxel mais próximo, sem interpolar: t e -t são a mesma direção e a média deles daria 0
    ivec2 ip = clamp(ivec2(p), ivec2(0), ivec2(Resolution) - 1);
    return texelFetch(Flow, ip, 0);
}

// ---------------------------------------------------------------------------
// (4) Tons da atmosfera: cada paleta tem uma cor para as sombras e outra para as luzes, exposição,
// saturação, névoa e a cor da luz que cai sobre a cena toda.
struct Grade {
    vec3 shadow; vec3 highlight;
    float shadowAmt; float highlightAmt;
    float exposure; float saturation;
    vec3 haze; float hazeAmt;
    vec3 key;   // cor da luz que cai sobre a cena toda
};

Grade getGrade(int p) {
    if (p == 1)  // madrugada: rosa / azul frios, névoa nacarada
        return Grade(vec3(0.40, 0.50, 0.95), vec3(1.00, 0.70, 0.76), 0.60, 0.50, 1.04, 0.92,
                     vec3(0.88, 0.82, 0.90), 0.12, vec3(1.00, 0.90, 0.97));
    if (p == 2)  // meio-dia: dourado forte, sombras azul-claras, tudo claro
        return Grade(vec3(0.50, 0.60, 0.95), vec3(1.00, 0.88, 0.50), 0.30, 0.55, 1.14, 1.10,
                     vec3(1.00, 0.97, 0.86), 0.06, vec3(1.05, 1.01, 0.88));
    if (p == 3)  // pôr do sol: luz laranja quente, sombras violeta escuras
        return Grade(vec3(0.52, 0.30, 0.80), vec3(1.00, 0.56, 0.26), 0.65, 0.60, 1.00, 1.15,
                     vec3(0.96, 0.66, 0.56), 0.08, vec3(1.10, 0.86, 0.72));
    // Monet "Impression": sombras ultramarino/violeta, luzes douradas, névoa leve
    return Grade(vec3(0.36, 0.38, 0.92), vec3(1.00, 0.80, 0.45), 0.40, 0.40, 1.05, 1.00,
                 vec3(0.78, 0.83, 0.88), 0.06, vec3(1.00));
}

// Aplica a paleta: as sombras puxam para a cor das sombras e as luzes para a cor das luzes.
vec3 grade(vec3 c) {
    Grade g = getGrade(Preset);
    c *= g.exposure * g.key;
    float L = luma(c);
    float ws = 1.0 - smoothstep(0.0, 0.55, L);   // peso das sombras
    float wh = smoothstep(0.45, 1.0, L);         // peso das luzes
    vec3 tS = g.shadow / luma(g.shadow);         // tons que não mudam a luminância
    vec3 tH = g.highlight / luma(g.highlight);
    c = mix(c, c * tS, ws * g.shadowAmt);
    c = mix(c, c * tH, wh * g.highlightAmt);
    float L2 = luma(c);
    c = mix(vec3(L2), c, g.saturation);
    c = mix(c, g.haze, g.hazeAmt);
    return clamp(c, 0.0, 1.0);
}

// ---------------------------------------------------------------------------
// (2) Kuwahara anisotrópico com quatro setores no referencial (t, n) da pincelada: média e variância de
// cor em cada quadrante da elipse; devolve a média do quadrante mais uniforme.
vec3 kuwahara(vec2 q, vec2 t, float A, float R, bool iso) {
    vec2 n = vec2(-t.y, t.x);
    float a = iso ? R : R * (1.0 + A);   // semi-eixo ao longo da pincelada
    float b = iso ? R : R / (1.0 + A);   // semi-eixo de lado a lado
    // m = soma das cores, s = soma dos quadrados, k = número de amostras, por setor
    vec3 m0 = vec3(0), m1 = vec3(0), m2 = vec3(0), m3 = vec3(0);
    vec3 s0 = vec3(0), s1 = vec3(0), s2 = vec3(0), s3 = vec3(0);
    float k0 = 0.0, k1 = 0.0, k2 = 0.0, k3 = 0.0;
    const int N = 4;  // grelha de 9 x 9 amostras
    for (int j = -N; j <= N; ++j) {
        for (int i = -N; i <= N; ++i) {
            vec2 xy = vec2(i, j) / float(N);
            if (!iso && dot(xy, xy) > 1.0) continue;          // só dentro da elipse
            vec2 off = iso ? xy * R : t * (xy.x * a) + n * (xy.y * b);
            vec3 c = srcAt(q + off);
            vec3 c2 = c * c;
            if (xy.x >= 0.0 && xy.y >= 0.0) { m0 += c; s0 += c2; k0 += 1.0; }
            if (xy.x <= 0.0 && xy.y >= 0.0) { m1 += c; s1 += c2; k1 += 1.0; }
            if (xy.x <= 0.0 && xy.y <= 0.0) { m2 += c; s2 += c2; k2 += 1.0; }
            if (xy.x >= 0.0 && xy.y <= 0.0) { m3 += c; s3 += c2; k3 += 1.0; }
        }
    }
    m0 /= k0; m1 /= k1; m2 /= k2; m3 /= k3;
    // variância = média dos quadrados - quadrado da média (somada nos 3 canais)
    vec3 v;
    v = abs(s0 / k0 - m0 * m0); float var0 = v.r + v.g + v.b;
    v = abs(s1 / k1 - m1 * m1); float var1 = v.r + v.g + v.b;
    v = abs(s2 / k2 - m2 * m2); float var2 = v.r + v.g + v.b;
    v = abs(s3 / k3 - m3 * m3); float var3 = v.r + v.g + v.b;

    vec3 best = m0; float bv = var0;
    if (var1 < bv) { bv = var1; best = m1; }
    if (var2 < bv) { bv = var2; best = m2; }
    if (var3 < bv) { bv = var3; best = m3; }
    return best;
}

// ---------------------------------------------------------------------------
// (2) Pinceladas
struct Dab {
    vec2 cell;      // célula (semente de tudo o que é aleatório na pincelada)
    vec2 center;    // centro em píxeis
    vec2 t, n;      // tangente e normal da pincelada
    float u, v;     // posição do píxel no referencial da pincelada
    float halfL, halfW;  // meio comprimento e meia largura
    float A;        // anisotropia do tensor no centro
    float strength; // força do gradiente no centro
    float covered;  // 1 se o píxel está dentro da pincelada
};

// Direção da pincelada com centro c (f = campo de direções em c, h = número aleatório da pincelada).
vec2 strokeDir(vec2 c, vec4 f, float h) {
    vec2 t = f.xy;
    // em zonas lisas, sem estrutura (céu, água parada), a direção do tensor é só ruído: mistura-se com
    // um campo suave que curva devagar, tanto mais quanto menos confiança houver na direção
    float conf = smoothstep(0.004, 0.025, f.w) * smoothstep(0.05, 0.35, f.z);
    vec2 np = c / (Brush * 16.0);
    float ang = (vnoise(np) * 0.65 + vnoise(np * 2.1 + 9.0) * 0.35 - 0.5) * 1.3;
    vec2 tn = vec2(cos(ang), sin(ang));
    if (dot(tn, t) < 0.0) tn = -tn;
    t = normalize(mix(tn, t, conf));
    // Monet pinta a superfície da água com pinceladas horizontais
    if (Water == 1 && c.y < WaterLine * Resolution.y) {
        vec2 hz = vec2(t.x >= 0.0 ? 1.0 : -1.0, 0.0);
        t = normalize(mix(t, hz, 0.75));
    }
    return rotate2(t, (h - 0.5) * 0.35);   // a mão treme um pouco
}

// A pincelada da célula cell, vista do píxel p. e < 1 quando p está dentro dela (e é a "distância"
// na forma da pincelada: 1 na borda).
Dab makeDab(vec2 cell, vec2 p, float S, float seed, out float e) {
    Dab d;
    d.cell = cell + seed;
    vec2 j = hash22(d.cell);
    float h = hash12(d.cell * 1.37 + 5.1);
    d.center = (cell + 0.1 + 0.8 * j) * S;  // sítio aleatório dentro da célula
    vec4 f = flowAt(d.center);
    d.A = (Iso == 1) ? 0.0 : f.z;
    d.strength = f.w;
    if (Iso == 1) {  // V0: redonda, com direção aleatória
        d.t = rotate2(vec2(1.0, 0.0), h * 2.0 * PI);
        d.halfL = d.halfW = S * (0.72 + 0.25 * h);
    } else {         // alongada, mais ainda onde a direção é forte
        d.t = strokeDir(d.center, f, h);
        d.halfL = S * (0.85 + 0.45 * h) * (1.0 + 0.45 * d.A);
        d.halfW = S * (0.40 + 0.12 * hash12(d.cell + 9.3));
    }
    d.n = vec2(-d.t.y, d.t.x);
    vec2 dp = p - d.center;
    d.u = dot(dp, d.t);
    d.v = dot(dp, d.n);
    // contorno irregular, como as pontas das cerdas; a ponta é mais quadrada (expoente 2,5)
    float rag = 1.0 + 0.22 * (vnoise(vec2(d.u / S * 3.0, h * 61.0)) - 0.5);
    e = pow(abs(d.u) / d.halfL, 2.5) + pow(abs(d.v) / (d.halfW * rag), 2.0);
    d.covered = (e < 1.0) ? 1.0 : 0.0;
    return d;
}

// Devolve a pincelada de cima que cobre p (procura nas 5 x 5 células à volta). Se nenhuma o cobre, usa a
// mais próxima, para a tela ficar toda pintada (a camada de detalhe deixa esse píxel com a de baixo).
Dab findDab(vec2 p, float S, float seed, bool allowGaps) {
    vec2 base = floor(p / S);
    Dab best, nearest;
    float bestPrio = -1.0, nearestE = 1e9;
    for (int j = -2; j <= 2; ++j) {
        for (int i = -2; i <= 2; ++i) {
            float e;
            Dab d = makeDab(base + vec2(i, j), p, S, seed, e);
            if (e < 1.0) {
                float prio = hash12(d.cell + 2.7);  // ordem em que o pintor a pôs
                if (prio > bestPrio) { bestPrio = prio; best = d; }
            }
            if (e < nearestE) { nearestE = e; nearest = d; }
        }
    }
    if (bestPrio >= 0.0) return best;
    nearest.covered = 0.0;
    return nearest;
}

// ---------------------------------------------------------------------------
// (3) Cor partida e mistura ótica: cada pincelada (e cada bocado dela) desvia um pouco o tom, a
// saturação e o valor; de longe, o olho mistura as cores vizinhas.
vec3 brokenColor(vec3 c, Dab d, float S) {
    vec3 hsv = rgb2hsv(c);
    float v0 = hsv.z;
    // números aleatórios por pincelada e por micro-pincelada (bocados da pincelada)
    float hD = hash12(d.cell + 17.0) - 0.5;
    vec2 micro = floor(vec2(d.u, d.v) / (S * 0.4));
    float hM = hash12(micro + d.cell * 3.7 + 1.3) - 0.5;
    float hV = hash12(micro + d.cell * 5.1 + 7.7) - 0.5;

    // os escuros ficam azul-violeta luminosos em vez de pretos (antes dos desvios, para os escuros
    // também ficarem partidos)
    float dark = 1.0 - smoothstep(0.04, 0.35, v0);
    hsv.x = mixHue(hsv.x, 0.70, dark * 0.85);
    hsv.y = max(hsv.y, dark * 0.30);

    hsv.x = fract(hsv.x + Broken * (0.10 * hD + 0.06 * hM));          // desvio do tom
    hsv.y = clamp(hsv.y * (1.0 + 0.6 * Broken) + 0.04 * Broken          // mais saturação (pastel)
                  + Broken * 0.12 * hD, 0.0, 0.85);
    hsv.z = 0.16 + 0.84 * hsv.z;                                       // sem pretos puros
    hsv.z *= 1.0 + Broken * (0.16 * hV + 0.10 * hD);                   // o valor vibra

    vec3 rgb = hsv2rgb(hsv);
    // luzes pastel: um toque de branco de chumbo
    rgb = mix(rgb, vec3(1.0, 0.98, 0.94), 0.10 * smoothstep(0.65, 1.0, luma(rgb)));
    return rgb;
}

// ---------------------------------------------------------------------------
// (5) Altura da tinta de uma pincelada: perfil arredondado, pontas a afinar, tinta acumulada onde o
// pincel levanta e sulcos das cerdas cuja fase varia ao longo de n (ou seja, sulcos paralelos à
// direção da pincelada).
float strokeHeight(Dab d, float S) {
    // posição na pincelada: x ao comprido, y de lado a lado, ambos de -1 a 1
    float x = clamp(d.u / d.halfL, -1.0, 1.0);
    float y = clamp(d.v / d.halfW, -1.0, 1.0);
    float profile = sqrt(max(1.0 - y * y, 0.0)) * d.covered;  // meia elipse de lado a lado
    float taper = smoothstep(1.0, 0.55, abs(x));
    float pile = 0.35 * smoothstep(0.35, 0.85, x) * smoothstep(1.0, 0.85, x) * profile;
    // número de sulcos: pelo menos ~3 píxeis entre eles, para não serrilhar
    float nb = max(2.0, floor(2.0 * d.halfW / 3.0 * (0.8 + 0.4 * hash12(d.cell + 3.3))));
    float wob = 0.6 * (vnoise(vec2(d.u / S * 2.0, d.cell.x * 7.1 + d.cell.y)) - 0.5);
    float ridges = 0.5 + 0.5 * sin((y * nb + wob) * PI + hash12(d.cell) * 6.28);
    float thick = 0.55 + 0.45 * hash12(d.cell + 6.6);  // cada pincelada tem a sua espessura

    if (Knife == 1) {
        // Espátula (variante 4): a lâmina deixa um planalto liso, um pouco inclinado, com paredes
        // íngremes, um rebordo de tinta espremida dos dois lados, uma crista onde a espátula levanta e
        // só riscos leves. As facetas largas e planas e as cristas finas fazem o brilho de Phong
        // acender de repente, como no impasto à espátula.
        float ay = abs(y);
        float plateau = (1.0 - smoothstep(0.72, 1.0, ay)) * d.covered;
        float lip = 0.32 * exp(-pow((ay - 0.80) / 0.11, 2.0)) * d.covered;
        float dir = hash12(d.cell + 1.9) > 0.5 ? 1.0 : -1.0;
        float tilt = 0.65 + 0.35 * x * dir;            // a espátula carrega mais numa ponta
        tilt *= 1.0 - 0.6 * y * y;                     // lâmina um pouco curva -> faixa de brilho
        float lift = 0.45 * smoothstep(0.55, 0.9, x * dir) * smoothstep(1.0, 0.9, x * dir) * plateau;
        float knifeTaper = smoothstep(1.0, 0.8, abs(x));
        return thick * knifeTaper * (plateau * tilt + lip + lift + 0.08 * ridges * plateau);
    }
    return thick * (0.65 * profile * taper + 0.35 * ridges * profile + pile);
}

// ---------------------------------------------------------------------------
// Variante 3: pontilhismo. Duas grelhas de pontos desencontradas; cada ponto tem uma cor só.
void pointillism(vec2 p, float S, out vec3 col, out float h, out float cov) {
    float D = max(S * 0.7, 3.0);             // distância entre pontos
    vec3 ground = vec3(0.97, 0.95, 0.89);    // fundo claro preparado
    float bestPrio = -1.0;
    vec2 bc = vec2(0.0), bcell = vec2(0.0);
    float bd = 0.0;
    for (int layer = 0; layer < 2; ++layer) {
        vec2 off = vec2(float(layer) * 0.5 * D);
        vec2 base = floor((p - off) / D);
        for (int j = -1; j <= 1; ++j)
            for (int i = -1; i <= 1; ++i) {
                vec2 cell = base + vec2(i, j);
                vec2 cc = cell + float(layer) * 31.7;
                vec2 c = (cell + 0.2 + 0.6 * hash22(cc)) * D + off;
                // nas zonas escuras os pontos são maiores, para o fundo branco se ver menos
                float Lc = luma(srcAt(c));
                float r = D * (0.36 + 0.16 * hash12(cc + 4.1)) * mix(1.3, 0.95, Lc);
                float dist = length(p - c) / r;
                if (dist < 1.0) {
                    float prio = hash12(cc + 8.8);
                    if (prio > bestPrio) { bestPrio = prio; bc = c; bcell = cc; bd = dist; }
                }
            }
    }
    if (bestPrio < 0.0) { col = ground; h = 0.0; cov = 0.0; return; }

    // cor média à volta do centro do ponto
    vec3 m = srcAt(bc) * 0.4;
    m += (srcAt(bc + vec2(D * 0.4, 0)) + srcAt(bc - vec2(D * 0.4, 0)) +
          srcAt(bc + vec2(0, D * 0.4)) + srcAt(bc - vec2(0, D * 0.4))) * 0.15;

    // divisionismo: a cor local divide-se em tons vizinhos que o olho volta a misturar
    vec3 hsv = rgb2hsv(m);
    float pick = hash12(bcell + 2.2);
    float shift = 0.02 + 0.07 * Broken;
    if (pick < 0.40) hsv.x += shift;
    else if (pick < 0.80) hsv.x -= shift;
    else if (pick < 0.95) hsv.z *= 1.15;
    else { hsv.x += 0.5; hsv.y *= 0.5; }  // alguns pontos na cor complementar
    hsv.x = fract(hsv.x);
    hsv.y = clamp(hsv.y * 1.25 + 0.08, 0.0, 1.0);
    hsv.z = clamp(0.18 + 0.9 * hsv.z, 0.0, 1.0);
    col = grade(hsv2rgb(hsv));
    h = sqrt(max(1.0 - bd * bd, 0.0)) * (0.6 + 0.4 * hash12(bcell + 6.1));
    cov = 1.0;
}

// ---------------------------------------------------------------------------
// Para cada píxel: encontra a pincelada que o cobre, tira-lhe a cor (Kuwahara), parte a cor, aplica a
// paleta e escreve a cor e a altura da tinta.
void main() {
    vec2 p = gl_FragCoord.xy;
    float S = Brush;

    if (Pointillism == 1) {
        vec3 col; float h, cov;
        pointillism(p, S, col, h, cov);
        FragColor = vec4(col, 1.0);
        FragHeight = vec4(h, cov, 0.6, 1.0);
        return;
    }

    bool fine = (Layer == 2);  // camada de detalhe
    float seed = (Layer == 1) ? 37.0 : (fine ? 91.0 : 0.0);  // outra semente por camada: as pinceladas não coincidem
    Dab d = findDab(p, S, seed, fine);

    vec3 under = vec3(0.0);
    float underH = 0.0;
    if (fine) {
        ivec2 ip = ivec2(p);
        under = texelFetch(UnderColor, ip, 0).rgb;
        underH = texelFetch(UnderHeight, ip, 0).r;
        // as pinceladas de detalhe vão para onde a imagem tem estrutura; algumas vão para todo o lado
        float detail = smoothstep(0.012, 0.05, d.strength);
        bool paintHere = d.covered > 0.5 && hash12(d.cell + 11.1) < 0.18 + 0.82 * detail;
        if (!paintHere) {
            FragColor = vec4(under, 1.0);
            FragHeight = vec4(underH, 1.0, 0.3, 1.0);
            return;
        }
    }

    // a cor tira-se perto do eixo da pincelada -> pincelada de cor lisa
    float R = S * (Iso == 1 ? 0.8 : 0.9) * (fine ? 0.7 : 1.0);
    vec2 q = d.center + d.t * (d.u * 0.55) + d.n * (d.v * 0.2);
    vec3 col = kuwahara(q, d.t, d.A, R, Iso == 1);
    col = brokenColor(col, d, S);
    col = grade(col);

    float h = strokeHeight(d, S);
    if (Layer == 1) h *= 0.6;                 // a camada de baixo é fina
    if (fine) h = 0.35 * underH + h;          // a tinta nova fica por cima

    FragColor = vec4(col, 1.0);
    FragHeight = vec4(h, 1.0, 0.5 + 0.5 * hash12(d.cell + 4.4), 1.0);
}
