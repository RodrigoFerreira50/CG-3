#version 330 core
// PASSAGEM 6b: relevo do impasto, tela de linho e (variante 4) luz de Phong do impasto à espátula.
//
// Alturas       h(x,y) = tinta(x,y) * Relief + linho(x,y) * Canvas * (1 - cobertura)   (height.frag)
// Normal        N = normalize( -k dh/dx, -k dh/dy, 1 )     (k = HeightScale, píxeis por unidade de altura)
//               dh/dx, dh/dy: diferenças centrais ou máscara de Sobel 3x3 (NormalOp)
// Base          só o relevo difuso (Lambert, dividido pelo da tela plana)
// Variante 4    modelo de Phong com luz direcional, sobre as normais do campo de alturas:
//               I = C * (ka + kd max(N.L,0)) / (ka + kd L.z)  +  ks g max(R.V,0)^(n g')
//               R = reflect(-L, N), V = (0,0,1) (observador ortográfico em frente da tela)
//               g = brilho do óleo molhado, maior onde a tinta é grossa (impasto à espátula)

in vec2 vUV;
layout(location = 0) out vec4 FragColor;

uniform sampler2D PaintColor;    // cor da tinta (passagem 5)
uniform sampler2D PaintHeight;   // r: altura, g: cobertura, b: brilho
uniform sampler2D TotalHeight;   // r: h(x,y) do height.frag (passagem 6a)
uniform vec2 Resolution;
uniform float Canvas;            // força do linho (escurece as cavidades, em baixo)
uniform float Relief;            // força do impasto
uniform int Phong;               // variante 4
struct Material {                // coeficientes do óleo molhado (a cor é a da tinta)
    float ambient;               // ka
    float diffuse;               // kd
    float specular;              // ks
    float shininess;             // n
};
struct Light {                   // luz direcional (como o sol): a mesma direção em todos os píxeis
    vec3 direction;              // vetor unitário para a luz
    vec3 color;                  // cor da luz
};
uniform Material material;
uniform Light light;
uniform float HeightScale;       // k
uniform int NormalOp;            // 0 diferenças centrais, 1 Sobel
uniform int Output;              // 0 pintura iluminada, 1 normais, 2 termo especular, 3 termo difuso,
                                 // 4 só pow(R.V,n) (testes), 5 só a normal (testes)

// altura total (tinta + linho), já calculada pelo height.frag; fora da imagem repete a borda
float totalH(ivec2 ip) {
    ip = clamp(ip, ivec2(0), ivec2(Resolution) - 1);
    return texelFetch(TotalHeight, ip, 0).r;
}

// derivadas do campo de alturas (dh/dx, dh/dy), em unidades de altura por píxel
vec2 heightGradient(ivec2 p) {
    float ml = totalH(p + ivec2(-1, 0)), mr = totalH(p + ivec2(1, 0));
    float bc = totalH(p + ivec2(0, -1)), tc = totalH(p + ivec2(0, 1));
    if (NormalOp == 0)  // diferenças centrais: só os 4 vizinhos diretos
        return vec2(mr - ml, tc - bc) * 0.5;
    // Sobel: também os cantos, com pesos 1-2-1 (suaviza o ruído na direção perpendicular)
    float tl = totalH(p + ivec2(-1, 1)), tr = totalH(p + ivec2(1, 1));
    float bl = totalH(p + ivec2(-1, -1)), br = totalH(p + ivec2(1, -1));
    float gx = ((tr + 2.0 * mr + br) - (tl + 2.0 * ml + bl)) / 8.0;
    float gy = ((tl + 2.0 * tc + tr) - (bl + 2.0 * bc + br)) / 8.0;
    return vec2(gx, gy);
}

void main() {
    ivec2 ip = ivec2(gl_FragCoord.xy);
    vec3 albedo = texelFetch(PaintColor, ip, 0).rgb;
    vec4 ph = texelFetch(PaintHeight, ip, 0);
    float paint = ph.r * Relief;

    vec2 g = heightGradient(ip);
    vec3 N = normalize(vec3(-HeightScale * g, 1.0));
    vec3 L = normalize(light.direction);
    vec3 V = vec3(0.0, 0.0, 1.0);   // observador ortográfico em frente da tela

    if (Output == 5) { FragColor = vec4(N, 1.0); return; }  // testes: só a normal

    // --- difusa + ambiente, divididas pelas da tela plana, para a tela plana manter a cor pintada
    // flatNL = N.L da tela plana, N = (0,0,1). Nunca menos de 0,2 (luz ~12° acima da tela), para uma
    // luz rasante não dividir por quase 0 e fazer a razão explodir.
    // A razão fica no máximo em 1,8: as encostas viradas para a luz ficam mais claras, mas não queimam.
    float NdotL = max(dot(N, L), 0.0);
    float flatNL = max(L.z, 0.2);
    float lambert = (material.ambient + material.diffuse * NdotL) /
                    (material.ambient + material.diffuse * flatNL);
    lambert = clamp(lambert, 0.0, 1.8);

    // --- especular de Phong
    vec3 R = reflect(-L, N);
    float RdotV = max(dot(R, V), 0.0);
    if (Output == 4) { FragColor = vec4(vec3(pow(RdotV, material.shininess)), 1.0); return; }  // testes: só o brilho

    // gloss em [0,1]: 0 na tinta fina / tela nua, 1 no impasto grosso (ph.b = brilho de cada pincelada,
    // escrito pelo paint.frag). O óleo grosso e molhado é mais liso, por isso o brilho fica mais
    // pequeno (n de 0,5n a 1,5n) e mais forte (ks de 15% a 100%).
    float gloss = smoothstep(0.05, 0.50, paint) * (0.5 + 0.5 * ph.b);
    float n = material.shininess * mix(0.5, 1.5, gloss);
    // sem brilho nas faces viradas para o outro lado da luz (N.L <= 0)
    float spec = (NdotL > 0.0) ? pow(RdotV, n) * material.specular * (0.15 + 0.85 * gloss) : 0.0;

    vec3 col;
    if (Phong == 1) {
        col = albedo * lambert + spec * light.color;
    } else {
        // base: só um relevo difuso mais suave (55% da razão de Lambert, limitada a [0,45, 1,5])
        col = albedo * mix(1.0, clamp(lambert, 0.45, 1.5), 0.55);
    }
    // as cavidades da trama recebem um pouco menos de luz
    col *= 1.0 - 0.06 * Canvas * (1.0 - smoothstep(0.0, 0.4, paint));

    // vistas de depuração da variante 4 (tecla V)
    if (Output == 1) col = N * 0.5 + 0.5;  // normal de [-1,1] para cor [0,1]
    else if (Output == 2) col = vec3(spec);
    else if (Output == 3) col = vec3(lambert * 0.5);

    FragColor = vec4(clamp(col, 0.0, 1.0), 1.0);
}
