// Avaliação da variante 4 (aluno 53584): luz do impasto à espátula, com o especular de Phong de uma luz
// direcional calculado a partir das derivadas do campo de alturas.
//
// runPhongEvaluation() (--evaluate): resultados exatos conhecidos, sem fotografia:
//   A) erro das normais: campo de alturas h = A sin(2pi x/l) sin(2pi y/l); normais por diferenças
//      centrais contra Sobel 3x3, com e sem ruído.
//   B) posição do brilho: cúpula hemisférica k*h = sqrt(R^2 - r^2). O brilho de Phong (R.V = 1) tem de
//      ficar onde N = H = norm(L + V), ou seja em (x,y) = R * (H.x, H.y). Compara-se a posição medida
//      com esta.
// runPhongStudy(dir) (--phong-study): sobre a fotografia:
//   figuras (sem luz / difusa / Phong / espátula, azimute e elevação da luz, brilho, termos das normais,
//   especular e difuso), tempo da passagem da luz na GPU e estatísticas da imagem (contraste local,
//   área do especular, píxeis saturados, estabilidade das normais de Sobel contra diferenças centrais).
//
// Os dois usam o mesmo composite.frag que a pintura.

#include "app.h"  // os shaders e FBOs da MonetApp

// bibliotecas padrão do C++
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <vector>

namespace {
constexpr double kPi = 3.14159265358979323846;

// ângulo em graus entre dois vetores 3D
double angleDeg(const float* a, const double* b) {
    double la = std::sqrt(double(a[0]) * a[0] + double(a[1]) * a[1] + double(a[2]) * a[2]);
    double lb = std::sqrt(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]);
    double c = (a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) / (la * lb);
    return std::acos(std::clamp(c, -1.0, 1.0)) * 180.0 / kPi;
}

double angleDegF(const float* a, const float* b) {
    double d[3] = {b[0], b[1], b[2]};
    return angleDeg(a, d);
}

// lê os píxeis RGB de 8 bits de um FBO
std::vector<unsigned char> readRGB8(GLuint fbo, int w, int h) {
    std::vector<unsigned char> px(size_t(w) * h * 3);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    return px;
}

// lê os píxeis RGBA float de um FBO (normais e especular sem arredondar)
std::vector<float> readRGBA32F(GLuint fbo, int w, int h) {
    std::vector<float> px(size_t(w) * h * 4);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_FLOAT, px.data());
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    return px;
}

// luminância média, contraste local (RMS do Laplaciano) e % de píxeis saturados (um canal a 255)
struct ImgStats {
    double meanL = 0, contrast = 0, clipped = 0;
};

// estatísticas de uma imagem RGB de 8 bits (sem as bordas)
ImgStats imageStats(const std::vector<unsigned char>& px, int w, int h) {
    std::vector<double> L(size_t(w) * h);
    for (size_t i = 0; i < L.size(); ++i)
        L[i] = (0.299 * px[i * 3] + 0.587 * px[i * 3 + 1] + 0.114 * px[i * 3 + 2]) / 255.0;
    ImgStats s;
    double sum = 0, lap2 = 0;
    long clip = 0, n = 0;
    for (int y = 1; y < h - 1; ++y)
        for (int x = 1; x < w - 1; ++x) {
            size_t i = size_t(y) * w + x;
            sum += L[i];
            double lap = 4 * L[i] - L[i - 1] - L[i + 1] - L[i - w] - L[i + w];
            lap2 += lap * lap;
            if (px[i * 3] == 255 || px[i * 3 + 1] == 255 || px[i * 3 + 2] == 255) ++clip;
            ++n;
        }
    s.meanL = sum / n;
    s.contrast = std::sqrt(lap2 / n);  // RMS do Laplaciano = micro-relevo que se vê
    s.clipped = 100.0 * clip / n;
    return s;
}
}  // namespace

//--------------------------------------------------------------------------------
// Testes sintéticos da variante 4: precisão das normais (A) e posição do brilho (B). Escreve no terminal
// e em output/phong_evaluation.csv.
int MonetApp::runPhongEvaluation() {
    const int N = 512;
    const float k = 2.2f;  // a mesma escala de altura que na pintura
    RenderTarget out;  // resultado da 6b, em float (as normais e o especular lêem-se sem arredondar)
    out.create(N, N, {GL_RGBA32F}, GL_NEAREST);
    std::vector<float> h(size_t(N) * N * 4), color(size_t(N) * N * 4, 0.5f);  // cor cinzenta uniforme
    GLuint colTex = createTexture(N, N, GL_RGBA32F, GL_RGBA, GL_FLOAT, color.data(), GL_NEAREST);

    RenderTarget heightRt;
    heightRt.create(N, N, {GL_R32F}, GL_NEAREST);

    // passagem 6a sobre a textura de alturas sintética e depois a 6b com estes parâmetros (sem tela)
    auto drawComposite = [&](GLuint hTex, int normalOp, int output, glm::vec3 L, float shininess) {
        runHeightPass(heightRt, hTex, 0.0f, 1.0f);
        out.bind();
        compShader_.use();
        bindTex(0, colTex);
        bindTex(1, hTex);
        bindTex(2, heightRt.color());
        compShader_.set("PaintColor", 0);
        compShader_.set("PaintHeight", 1);
        compShader_.set("TotalHeight", 2);
        compShader_.set("Resolution", glm::vec2(N, N));
        compShader_.set("Canvas", 0.0f);
        compShader_.set("Relief", 1.0f);
        compShader_.set("Phong", 1);
        compShader_.set("light.direction", L);
        compShader_.set("light.color", glm::vec3(1.0f));
        compShader_.set("material.ambient", 0.35f);
        compShader_.set("material.diffuse", 0.65f);
        compShader_.set("material.specular", 1.0f);
        compShader_.set("material.shininess", shininess);
        compShader_.set("HeightScale", k);
        compShader_.set("NormalOp", normalOp);
        compShader_.set("Output", output);
        drawQuad();
    };

    std::filesystem::create_directories("output");
    std::ofstream csv("output/phong_evaluation.csv");

    // ---- A) precisão das normais ---------------------------------------------
    std::printf("\nVariant 4 - normal estimation from the height field (%dx%d, k = %.1f)\n", N, N, k);
    std::printf("%-7s %-7s %-10s | %-8s %-8s %-8s\n", "lambda", "noise", "operator", "mean", "rms", "p95");
    csv << "test,lambda,noise,operator,mean_err_deg,rms_err_deg,p95_err_deg\n";
    std::mt19937 rng(7);  // semente fixa
    const double lambdas[] = {8.0, 16.0, 32.0};
    const double noises[] = {0.0, 0.02, 0.05};  // fração da amplitude
    for (double lambda : lambdas)
        for (double noise : noises) {
            const double A = 0.8 * lambda / (2.0 * kPi * k);  // inclinação máxima k*A*2pi/lambda = 0.8
            std::normal_distribution<float> gauss(0.0f, float(noise * A));
            for (int y = 0; y < N; ++y)
                for (int x = 0; x < N; ++x) {
                    float* p = &h[(size_t(y) * N + x) * 4];
                    double X = x + 0.5, Y = y + 0.5;
                    p[0] = float(A * std::sin(2 * kPi * X / lambda) * std::sin(2 * kPi * Y / lambda));
                    if (noise > 0) p[0] += gauss(rng);
                    p[1] = 1.0f; p[2] = 1.0f; p[3] = 1.0f;
                }
            GLuint hTex = createTexture(N, N, GL_RGBA32F, GL_RGBA, GL_FLOAT, h.data(), GL_NEAREST);
            for (int op = 0; op < 2; ++op) {
                drawComposite(hTex, op, 5, glm::vec3(0, 0, 1), 32.0f);  // Output 5: a normal
                auto nrm = readRGBA32F(out.fbo, N, N);
                std::vector<double> errs;
                for (int y = 4; y < N - 4; ++y)
                    for (int x = 4; x < N - 4; ++x) {
                        // normal exata: (-k dh/dx, -k dh/dy, 1)
                        double X = x + 0.5, Y = y + 0.5, w = 2 * kPi / lambda;
                        double gx = A * w * std::cos(w * X) * std::sin(w * Y);
                        double gy = A * w * std::sin(w * X) * std::cos(w * Y);
                        double n[3] = {-k * gx, -k * gy, 1.0};
                        errs.push_back(angleDeg(&nrm[(size_t(y) * N + x) * 4], n));
                    }
                double sum = 0, sq = 0;
                for (double e : errs) { sum += e; sq += e * e; }
                std::sort(errs.begin(), errs.end());
                double mean = sum / errs.size(), rms = std::sqrt(sq / errs.size());
                double p95 = errs[size_t(0.95 * (errs.size() - 1))];
                const char* name = op ? "Sobel" : "central";
                std::printf("%-7.0f %-7.2f %-10s | %8.3f %8.3f %8.3f\n", lambda, noise, name, mean, rms, p95);
                csv << "normal," << lambda << ',' << noise << ',' << name << ',' << mean << ',' << rms << ','
                    << p95 << '\n';
            }
            glDeleteTextures(1, &hTex);
        }

    // ---- B) posição do brilho numa cúpula hemisférica ------------------------
    const double R = 120.0, c = N * 0.5;  // raio da cúpula e centro da imagem
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            double dx = x + 0.5 - c, dy = y + 0.5 - c, r2 = dx * dx + dy * dy;
            float* p = &h[(size_t(y) * N + x) * 4];
            p[0] = r2 < R * R ? float(std::sqrt(R * R - r2) / k) : 0.0f;
            p[1] = 1.0f; p[2] = 1.0f; p[3] = 1.0f;
        }
    GLuint domeTex = createTexture(N, N, GL_RGBA32F, GL_RGBA, GL_FLOAT, h.data(), GL_NEAREST);

    std::printf("\nVariant 4 - Phong highlight position on a dome (R = %.0f px, n = 400)\n", R);
    std::printf("%-6s %-6s | %-18s | %-22s | %-22s\n", "az", "elev", "analytic (x,y)", "central: pos / err px",
                "Sobel: pos / err px");
    csv << "\ntest,azimuth,elevation,analytic_x,analytic_y,operator,measured_x,measured_y,error_px\n";
    const float az[] = {0.0f, 135.0f, 250.0f};
    const float el[] = {30.0f, 50.0f, 70.0f};
    for (float a : az)
        for (float e : el) {
            glm::vec3 L = lightDirection(a, e);
            glm::vec3 H = glm::normalize(L + glm::vec3(0, 0, 1));  // vetor médio (o observador olha de frente)
            double ax = R * H.x, ay = R * H.y;  // onde o brilho tem de ficar
            double res[2][3];
            for (int op = 0; op < 2; ++op) {
                drawComposite(domeTex, op, 4, L, 400.0f);  // Output 4: (R.V)^n, brilho bem pequeno
                auto sp = readRGBA32F(out.fbo, N, N);
                // centro do brilho com precisão abaixo do píxel: média pesada dos píxeis acima de 50% do pico
                float peak = 0;
                for (size_t i = 0; i < size_t(N) * N; ++i) peak = std::max(peak, sp[i * 4]);
                double sx = 0, sy = 0, sw = 0;
                for (int y = 0; y < N; ++y)
                    for (int x = 0; x < N; ++x) {
                        float v = sp[(size_t(y) * N + x) * 4];
                        if (v > 0.5f * peak) { sx += v * (x + 0.5 - c); sy += v * (y + 0.5 - c); sw += v; }
                    }
                res[op][0] = sx / sw;
                res[op][1] = sy / sw;
                res[op][2] = std::hypot(res[op][0] - ax, res[op][1] - ay);
                csv << "highlight," << a << ',' << e << ',' << ax << ',' << ay << ',' << (op ? "Sobel" : "central")
                    << ',' << res[op][0] << ',' << res[op][1] << ',' << res[op][2] << '\n';
            }
            std::printf("%-6.0f %-6.0f | (%7.2f,%7.2f)  | (%7.2f,%7.2f) %5.2f | (%7.2f,%7.2f) %5.2f\n", a, e, ax, ay,
                        res[0][0], res[0][1], res[0][2], res[1][0], res[1][1], res[1][2]);
        }
    glDeleteTextures(1, &domeTex);
    glDeleteTextures(1, &colTex);
    out.destroy();
    heightRt.destroy();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    std::printf("\nResults written to output/phong_evaluation.csv\n");
    return 0;
}

//--------------------------------------------------------------------------------
// Estudo da variante 4 sobre a fotografia: grava uma figura por configuração, as estatísticas de cada
// uma, a estabilidade das normais e os tempos na GPU (para o relatório). Tudo vai para a pasta dir.
int MonetApp::runPhongStudy(const std::string& dir) {
    std::filesystem::create_directories(dir);
    const Params start = base_;
    std::ofstream csv(dir + "/phong_study.csv");
    csv << "config,mean_luminance,rms_laplacian,clipped_pct,specular_coverage_pct\n";

    // área do especular: % de píxeis em que o termo especular passa de 0,05 (13 em 255)
    auto specCoverage = [&]() {
        renderComposite(rtDebug_, 2);
        auto px = readRGB8(rtDebug_.fbo, imgW_, imgH_);
        long n = 0;
        for (size_t i = 0; i < px.size(); i += 3) n += px[i] > 13;
        return 100.0 * n / double(size_t(imgW_) * imgH_);
    };

    // nome da figura e o que muda em relação à variante 4 por omissão
    struct Cfg { const char* name; void (*set)(Params&); };
    const Cfg cfgs[] = {
        {"a_no_relief", [](Params& p) { p.phong = false; p.knife = false; p.relief = 0; p.canvas = 0; }},
        {"b_core_diffuse_relief", [](Params& p) { p.phong = false; p.knife = false; }},
        {"c_phong_bristle_brush", [](Params& p) { p.phong = true; p.knife = false; }},
        {"d_phong_palette_knife", [](Params& p) { p.phong = true; p.knife = true; }},
        {"light_az045", [](Params& p) { p.lightAz = 45; p.lightEl = 35; }},
        {"light_az135", [](Params& p) { p.lightAz = 135; p.lightEl = 35; }},
        {"light_az225", [](Params& p) { p.lightAz = 225; p.lightEl = 35; }},
        {"light_az315", [](Params& p) { p.lightAz = 315; p.lightEl = 35; }},
        {"light_el20", [](Params& p) { p.lightEl = 20; }},
        {"light_el45", [](Params& p) { p.lightEl = 45; }},
        {"light_el70", [](Params& p) { p.lightEl = 70; }},
        {"shininess_008", [](Params& p) { p.shininess = 8; }},
        {"shininess_020", [](Params& p) { p.shininess = 20; }},
        {"shininess_080", [](Params& p) { p.shininess = 80; }},
        {"normals_central_diff", [](Params& p) { p.normalOp = 0; }},
    };

    std::printf("\nVariant 4 study on the photograph (%dx%d)\n", imgW_, imgH_);
    std::printf("%-24s | %-8s %-10s %-9s %-9s\n", "configuration", "mean L", "RMS lapl.", "clip %", "spec %");
    for (const Cfg& c : cfgs) {
        p_ = start;
        p_.phong = true;
        p_.knife = true;
        c.set(p_);
        renderPipeline(0.0f);
        savePNG(dir + "/" + c.name + ".png");
        ImgStats s = imageStats(readRGB8(rtFinal_.fbo, imgW_, imgH_), imgW_, imgH_);
        double cov = p_.phong ? specCoverage() : 0.0;
        std::printf("%-24s | %8.4f %10.4f %9.3f %9.2f\n", c.name, s.meanL, s.contrast, s.clipped, cov);
        csv << c.name << ',' << s.meanL << ',' << s.contrast << ',' << s.clipped << ',' << cov << '\n';
    }

    // os termos da luz com a variante 4 por omissão: normais, especular, difuso
    p_ = start;
    p_.phong = p_.knife = true;
    renderPipeline(0.0f);
    const char* terms[] = {"", "term_normals", "term_specular", "term_diffuse"};
    for (int o = 1; o <= 3; ++o) {
        renderComposite(rtDebug_, o);
        savePNG(dir + "/" + terms[o] + ".png", rtDebug_.fbo);
    }

    // estabilidade das normais na tinta verdadeira: ângulo médio entre normais de píxeis vizinhos
    RenderTarget nrm;
    nrm.create(imgW_, imgH_, {GL_RGBA32F}, GL_NEAREST);
    double jitter[2];
    for (int op = 0; op < 2; ++op) {
        p_.normalOp = op;
        renderComposite(nrm, 5);
        auto n = readRGBA32F(nrm.fbo, imgW_, imgH_);
        double sum = 0;
        long cnt = 0;
        for (int y = 0; y < imgH_; ++y)
            for (int x = 0; x + 1 < imgW_; ++x) {
                const float* a = &n[(size_t(y) * imgW_ + x) * 4];
                sum += angleDegF(a, a + 4);
                ++cnt;
            }
        jitter[op] = sum / cnt;
    }
    nrm.destroy();
    std::printf("\nNormal stability (mean angle between horizontal neighbours): central %.3f deg, Sobel %.3f deg\n",
                jitter[0], jitter[1]);
    csv << "\nnormal_jitter_central_deg," << jitter[0] << "\nnormal_jitter_sobel_deg," << jitter[1] << '\n';

    // tempo na GPU da passagem da luz (6) e do pipeline todo
    auto timeIt = [&](auto&& fn, int reps) {
        fn();  // uma vez antes, para aquecer
        glFinish();
        double best = 1e30;
        for (int batch = 0; batch < 3; ++batch) {  // o melhor de 3 séries: ignora a GPU a acelerar o relógio
            auto t0 = std::chrono::high_resolution_clock::now();
            for (int i = 0; i < reps; ++i) fn();
            glFinish();
            auto t1 = std::chrono::high_resolution_clock::now();
            best = std::min(best, std::chrono::duration<double, std::milli>(t1 - t0).count() / reps);
        }
        return best;
    };
    p_ = start;
    p_.normalOp = 1;
    p_.phong = false;
    double tOff = timeIt([&] { renderComposite(); }, 40);
    p_.phong = true;
    double tOn = timeIt([&] { renderComposite(); }, 40);
    p_.normalOp = 0;
    double tCentral = timeIt([&] { renderComposite(); }, 40);
    p_.normalOp = 1;
    p_.knife = true;
    double tFull = timeIt([&] { renderPipeline(0.0f); }, 10);
    std::printf("GPU time: composite without Phong %.2f ms, with Phong (Sobel normals) %.2f ms, "
                "with Phong (central) %.2f ms, full pipeline %.2f ms\n",
                tOff, tOn, tCentral, tFull);
    csv << "time_composite_no_phong_ms," << tOff << "\ntime_composite_phong_sobel_ms," << tOn
        << "\ntime_composite_phong_central_ms," << tCentral << "\ntime_full_pipeline_ms," << tFull << '\n';

    p_ = start;  // repõe os parâmetros
    std::printf("Study written to %s/\n", dir.c_str());
    return 0;
}
