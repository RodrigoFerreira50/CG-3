// Comparação com números dos operadores de gradiente 3x3 que fazem o campo de direções das pinceladas
// (variantes 1 e 7: Scharr e Prewitt contra Sobel). Corre com --evaluate.
//
// Uma imagem sintética de anéis, I(r) = 0.5 + 0.5 cos(2 pi r / lambda), tem arestas em todas as
// orientações e a direção certa do gradiente é conhecida (radial). Cada operador corre na GPU com o mesmo
// shader que a pintura usa (tensor.frag com Raw = 1) e mede-se, píxel a píxel, o erro de orientação em
// relação ao valor exato, com cada vez mais ruído gaussiano. Também se mede o campo suavizado
// (tensor_blur.frag), porque é esse que orienta as pinceladas.

#include "app.h"  // os shaders e FBOs da MonetApp

// bibliotecas padrão do C++
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <vector>

namespace {
constexpr double kPi = 3.14159265358979323846;

// erro médio, RMS e percentil 95 (graus), e diferença média entre píxeis vizinhos (o "tremor" do campo)
struct Stats {
    double mean = 0, rms = 0, p95 = 0, jitter = 0;
};

// erro de orientação (módulo 180°) entre o vetor v e o vetor unitário de referência r
double orientError(double vx, double vy, double rx, double ry) {
    double len = std::sqrt(vx * vx + vy * vy);
    if (len < 1e-12) return 90.0;
    double c = std::fabs((vx * rx + vy * ry) / len);
    return std::acos(std::min(1.0, c)) * 180.0 / kPi;
}

// diferença de ângulo entre duas orientações (módulo 180°)
double orientDiff(double ax, double ay, double bx, double by) {
    double la = std::sqrt(ax * ax + ay * ay), lb = std::sqrt(bx * bx + by * by);
    if (la < 1e-12 || lb < 1e-12) return 0.0;
    double c = std::fabs((ax * bx + ay * by) / (la * lb));
    return std::acos(std::min(1.0, c)) * 180.0 / kPi;
}

//--------------------------------------------------------------------------------
// Mede o erro de um campo (imagem RGBA float com o vetor em x, y). useTangent: compara com a tangente aos
// anéis em vez da normal (o campo de fluxo guarda a tangente).
Stats measure(const std::vector<float>& field, int N, double lambda, bool useTangent) {
    std::vector<double> errs;
    double jitterSum = 0;
    long jitterCount = 0;
    const double c = N * 0.5;
    for (int y = 2; y < N - 2; ++y) {
        for (int x = 2; x < N - 2; ++x) {
            double px = x + 0.5 - c, py = y + 0.5 - c;
            double r = std::sqrt(px * px + py * py);
            if (r < 2.0 * lambda || r > c - 6.0) continue;  // fora do centro e das bordas
            // só onde o gradiente exato é forte (no topo dos anéis a direção não está definida)
            if (std::fabs(std::sin(2.0 * kPi * r / lambda)) < 0.5) continue;
            double rx = px / r, ry = py / r;
            if (useTangent) { double t = rx; rx = -ry; ry = t; }
            const float* f = &field[(size_t(y) * N + x) * 4];
            errs.push_back(orientError(f[0], f[1], rx, ry));
            const float* g = &field[(size_t(y) * N + x + 1) * 4];  // vizinho da direita
            jitterSum += orientDiff(f[0], f[1], g[0], g[1]);
            ++jitterCount;
        }
    }
    Stats s;
    if (errs.empty()) return s;
    double sum = 0, sq = 0;
    for (double e : errs) { sum += e; sq += e * e; }
    s.mean = sum / errs.size();
    s.rms = std::sqrt(sq / errs.size());
    std::sort(errs.begin(), errs.end());
    s.p95 = errs[size_t(0.95 * (errs.size() - 1))];
    s.jitter = jitterCount ? jitterSum / jitterCount : 0.0;
    return s;
}
}  // namespace

//--------------------------------------------------------------------------------
// Para cada largura dos anéis, nível de ruído e operador: corre o gradiente e o campo suavizado na GPU,
// lê o resultado com glReadPixels, mede o erro e escreve no terminal e em output/gradient_evaluation.csv.
int MonetApp::runEvaluation() {
    const int N = 512;                          // imagem de 512 x 512
    const double lambdas[] = {6.0, 12.0};       // período dos anéis em píxeis
    const double noises[] = {0.0, 0.05, 0.10};  // desvio padrão do ruído

    // FBOs de 32 bits por canal: os erros pequenos não se perdem no arredondamento
    RenderTarget raw, tmp, flow;
    raw.create(N, N, {GL_RGBA32F}, GL_NEAREST);
    tmp.create(N, N, {GL_RGBA32F}, GL_NEAREST);
    flow.create(N, N, {GL_RGBA32F}, GL_NEAREST);
    std::vector<float> img(size_t(N) * N * 4), out(size_t(N) * N * 4);

    std::filesystem::create_directories("output");
    std::ofstream csv("output/gradient_evaluation.csv");
    csv << "lambda,noise,operator,stage,mean_err_deg,rms_err_deg,p95_err_deg,neighbour_jitter_deg\n";

    std::printf("\nGradient operator benchmark (zone-ring %dx%d, orientation error in degrees)\n", N, N);
    std::printf("%-7s %-6s %-8s | %-31s | %-31s\n", "lambda", "noise", "op",
                "raw 3x3 gradient: mean rms p95 jit", "smoothed flow t: mean rms p95 jit");

    std::mt19937 rng(1234);  // semente fixa: os resultados repetem-se
    for (double lambda : lambdas) {
        for (double noise : noises) {
            std::normal_distribution<float> gauss(0.0f, float(noise));
            const double c = N * 0.5;
            // imagem dos anéis (+ ruído) para uma textura
            for (int y = 0; y < N; ++y)
                for (int x = 0; x < N; ++x) {
                    double px = x + 0.5 - c, py = y + 0.5 - c;
                    double r = std::sqrt(px * px + py * py);
                    float v = float(0.5 + 0.5 * std::cos(2.0 * kPi * r / lambda));
                    if (noise > 0) v += gauss(rng);
                    float* p = &img[(size_t(y) * N + x) * 4];
                    p[0] = p[1] = p[2] = v;
                    p[3] = 1.0f;
                }
            GLuint tex = createTexture(N, N, GL_RGBA32F, GL_RGBA, GL_FLOAT, img.data(), GL_NEAREST);

            for (int op = 0; op < 3; ++op) {
                // gradiente puro (gx, gy)
                raw.bind();
                tensorShader_.use();
                bindTex(0, tex);
                tensorShader_.set("Src", 0);
                tensorShader_.set("Resolution", glm::vec2(N, N));
                tensorShader_.set("Op", op);
                tensorShader_.set("Raw", 1);
                drawQuad();
                glReadPixels(0, 0, N, N, GL_RGBA, GL_FLOAT, out.data());
                Stats sRaw = measure(out, N, lambda, false);

                // tensor de estrutura -> Gaussiana -> campo de tangentes (o que as pinceladas seguem)
                raw.bind();
                tensorShader_.set("Raw", 0);
                drawQuad();
                blurShader_.use();
                blurShader_.set("Src", 0);
                blurShader_.set("Resolution", glm::vec2(N, N));
                blurShader_.set("Sigma", 2.0f);
                tmp.bind();
                bindTex(0, raw.color());
                blurShader_.set("Direction", glm::vec2(1, 0));
                blurShader_.set("ComputeFlow", 0);
                drawQuad();
                flow.bind();
                bindTex(0, tmp.color());
                blurShader_.set("Direction", glm::vec2(0, 1));
                blurShader_.set("ComputeFlow", 1);
                drawQuad();
                glReadPixels(0, 0, N, N, GL_RGBA, GL_FLOAT, out.data());
                Stats sFlow = measure(out, N, lambda, true);

                std::printf("%-7.0f %-6.2f %-8s | %6.2f %6.2f %6.2f %6.2f     | %6.2f %6.2f %6.2f %6.2f\n",
                            lambda, noise, gradName(op), sRaw.mean, sRaw.rms, sRaw.p95, sRaw.jitter,
                            sFlow.mean, sFlow.rms, sFlow.p95, sFlow.jitter);
                csv << lambda << ',' << noise << ',' << gradName(op) << ",raw," << sRaw.mean << ','
                    << sRaw.rms << ',' << sRaw.p95 << ',' << sRaw.jitter << '\n';
                csv << lambda << ',' << noise << ',' << gradName(op) << ",flow," << sFlow.mean << ','
                    << sFlow.rms << ',' << sFlow.p95 << ',' << sFlow.jitter << '\n';
            }
            glDeleteTextures(1, &tex);
        }
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    raw.destroy();
    tmp.destroy();
    flow.destroy();
    std::printf("\nResults written to output/gradient_evaluation.csv\n");
    return 0;
}
