// MonetApp: a janela, o pipeline de passagens GLSL que pinta a fotografia, a gravação dos PNG e o teclado
// e o rato. O desenho de cada passagem está nos shaders (pasta shaders/); aqui ligam-se as texturas, os
// uniforms e os FBOs de cada uma, pela ordem certa.
#include "app.h"

#include "stb_image.h"        // ler a fotografia (JPG/PNG)
#include "stb_image_write.h"  // gravar a pintura em PNG

#include <glm/gtc/matrix_transform.hpp>  // glm::scale (barras na janela)

#ifndef MONET_SHADER_DIR  // o CMake dá o caminho absoluto; com o Makefile corre-se da pasta do projeto
#define MONET_SHADER_DIR "shaders/"
#endif

// bibliotecas padrão do C++
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <vector>

namespace fs = std::filesystem;

// =====================================================================================================
// nomes e variantes
// =====================================================================================================

// Nomes das opções, para o título da janela e para o terminal.
const char* MonetApp::gradName(int op) {
    static const char* n[] = {"Sobel", "Scharr", "Prewitt"};
    return n[std::clamp(op, 0, 2)];
}
const char* MonetApp::prefilterName(int f) {
    static const char* n[] = {"none", "bilateral", "median 3x3"};
    return n[std::clamp(f, 0, 2)];
}
const char* MonetApp::presetName(int p) {
    static const char* n[] = {"Monet (Impression)", "Dawn", "Noon", "Sunset"};
    return n[std::clamp(p, 0, 3)];
}
const char* MonetApp::viewName(int v) {
    static const char* n[] = {"painting", "split original|painting", "flow field (LIC)",
                              "edge magnitude", "pre-filtered input", "impasto height",
                              "normal map (V4)", "Phong specular term (V4)", "diffuse term (V4)"};
    return n[std::clamp(v, 0, int(VIEW_COUNT) - 1)];
}

//--------------------------------------------------------------------------------
// Liga a opção da variante do último dígito do número de aluno (53584 -> 4). Tudo o resto volta ao
// pipeline base, para se ver o efeito de uma variante sozinha.
void MonetApp::applyVariant(Params& p, int v) {
    p.iso = false;
    p.gradOp = GRAD_SOBEL;
    p.layered = false;
    p.pointillism = false;
    p.phong = false;
    p.knife = false;
    p.water = false;
    p.prefilter = PRE_NONE;
    p.preset = PRESET_MONET;
    switch (v) {
        case 0: p.iso = true; break;               // isotrópico em vez de anisotrópico (tecla K)
        case 1: p.gradOp = GRAD_SCHARR; break;      // gradiente de Scharr
        case 2: p.layered = true; break;            // pintura em duas camadas
        case 3: p.pointillism = true; break;        // pontilhismo
        case 4: p.phong = true; p.knife = true; break;  // impasto à espátula + Phong
        case 5: p.water = true; break;              // ondas na água
        case 6: p.prefilter = PRE_BILATERAL; break; // filtro bilateral
        case 7: p.gradOp = GRAD_PREWITT; break;     // gradiente de Prewitt
        case 8: p.preset = PRESET_DAWN; break;      // paletas da hora do dia (tecla T)
        case 9: p.prefilter = PRE_MEDIAN; break;    // filtro de mediana
        default: break;
    }
}

//--------------------------------------------------------------------------------
// Direção da luz a partir de dois ângulos: azimute na tela (0 = direita, 90 = cima) e elevação acima
// dela. x, y ficam no plano da tela e z aponta para o observador.
glm::vec3 MonetApp::lightDirection(float azDeg, float elDeg) {
    float az = glm::radians(azDeg), el = glm::radians(elDeg);
    return glm::normalize(glm::vec3(std::cos(el) * std::cos(az), std::cos(el) * std::sin(az), std::sin(el)));
}

// =====================================================================================================
// preparação
// =====================================================================================================

// No fim, liberta a memória da placa gráfica e fecha a janela.
MonetApp::~MonetApp() {
    if (window_) {
        cleanupDataFromGPU();
        glfwDestroyWindow(window_);
    }
    glfwTerminate();
}

//--------------------------------------------------------------------------------
// Apaga os FBOs, a textura da fotografia, o quadrado e o texto da placa gráfica.
void MonetApp::cleanupDataFromGPU() {
    for (RenderTarget* rt : {&rtPre_, &rtTensor_, &rtTmp_, &rtFlow_, &rtUnder_, &rtPaint_, &rtHeight_, &rtFinal_,
                             &rtDebug_})
        rt->destroy();
    if (srcTex_) glDeleteTextures(1, &srcTex_);
    if (quadVbo_) glDeleteBuffers(1, &quadVbo_);
    if (quadVao_) glDeleteVertexArrays(1, &quadVao_);
    overlay_.destroy();
    srcTex_ = quadVbo_ = quadVao_ = 0;
}

//--------------------------------------------------------------------------------
// Cria a janela e o contexto OpenGL 3.3 core, liga o teclado e o rato, compila os shaders e envia os
// dados para a placa gráfica. Nos trabalhos sem janela (--out, --gallery...) a janela fica escondida,
// porque o OpenGL precisa de um contexto na mesma.
bool MonetApp::init(const Options& opt) {
    opt_ = opt;
    p_ = opt.params;

    if (!glfwInit()) {
        std::cerr << "GLFW initialisation failed" << std::endl;
        return false;
    }
    // OpenGL 3.3 core (o forward compat é obrigatório no macOS)
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
    const bool headless = !opt.out.empty() || !opt.gallery.empty() || opt.evaluate ||
                          !opt.phongStudy.empty();
    if (headless) glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);

    // lê só o tamanho da imagem, para a janela ter as mesmas proporções
    int iw = 1024, ih = 768, n = 0;
    if (!opt.image.empty() && !stbi_info(opt.image.c_str(), &iw, &ih, &n)) {
        std::cerr << "Cannot read image '" << opt.image << "': " << stbi_failure_reason() << std::endl;
        return false;
    }
    int ww = iw, wh = ih;
    if (GLFWmonitor* mon = glfwGetPrimaryMonitor()) {  // no máximo 85% do ecrã
        int mx, my, mw, mh;
        glfwGetMonitorWorkarea(mon, &mx, &my, &mw, &mh);
        float s = std::min({1.0f, 0.85f * mw / float(iw), 0.85f * mh / float(ih)});
        ww = std::max(320, int(iw * s));
        wh = std::max(240, int(ih * s));
    }

    // a janela tem o nome do aluno e o trabalho no título
    window_ = glfwCreateWindow(ww, wh, "Rodrigo Ferreira 53584 - Trabalho 3 (Monet)", nullptr, nullptr);
    if (!window_) {
        std::cerr << "Could not create an OpenGL 3.3 core window" << std::endl;
        return false;
    }
    glfwMakeContextCurrent(window_);
    glfwSwapInterval(1);  // sincronizar com o ecrã (vsync)

    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK) {
        std::cerr << "GLEW initialisation failed" << std::endl;
        return false;
    }
    glGetError();  // o GLEW pode deixar um GL_INVALID_ENUM sem importância

    std::cout << "OpenGL " << glGetString(GL_VERSION) << " | " << glGetString(GL_RENDERER) << std::endl;

    // a GLFW chama funções C: o ponteiro da janela leva-nos de volta a este objeto
    glfwSetWindowUserPointer(window_, this);
    glfwSetCharCallback(window_, [](GLFWwindow* w, unsigned int c) {
        static_cast<MonetApp*>(glfwGetWindowUserPointer(w))->onChar(c);
    });
    glfwSetKeyCallback(window_, [](GLFWwindow* w, int k, int, int a, int m) {
        static_cast<MonetApp*>(glfwGetWindowUserPointer(w))->onKey(k, a, m);
    });
    glfwSetCursorPosCallback(window_, [](GLFWwindow* w, double x, double y) {
        static_cast<MonetApp*>(glfwGetWindowUserPointer(w))->onCursor(x, y);
    });
    glfwSetMouseButtonCallback(window_, [](GLFWwindow* w, int b, int a, int) {
        static_cast<MonetApp*>(glfwGetWindowUserPointer(w))->onMouseButton(b, a);
    });

    // pasta dos shaders: ./shaders se o programa corre da pasta do projeto; senão, a pasta do código
    if (fs::exists("shaders/paint.frag"))
        Shader::setSearchDir("shaders/");
    else
        Shader::setSearchDir(MONET_SHADER_DIR);
    if (!loadShaders()) return false;
    if (!headless) overlay_.init(Shader::searchDir() + "../assets/font.png");  // sem a fonte, só falta a lista das teclas
    return transferDataToGPUMemory();
}

//--------------------------------------------------------------------------------
// O quadrado (VAO/VBO), a textura da fotografia e todos os FBOs do pipeline.
bool MonetApp::transferDataToGPUMemory() {
    createQuad();
    if (opt_.evaluate) return true;  // os testes usam imagens sintéticas próprias

    if (!loadImage(opt_.image)) return false;
    // o pincel cresce com a imagem (~1/130 do lado maior), entre 4 e 32 píxeis
    if (!opt_.brushSet) p_.brush = std::clamp(std::round(std::max(imgW_, imgH_) / 130.0f), 4.0f, 32.0f);
    if (opt_.variant >= 0) {
        applyVariant(p_, opt_.variant);
        std::cout << "Variant " << opt_.variant << " enabled"
                  << (opt_.variant == 4 ? " (student 53584: palette-knife Phong impasto)" : "") << std::endl;
    }
    base_ = p_;  // as teclas das variantes partem deste estado
    createTargets();
    return true;
}

//--------------------------------------------------------------------------------
// Um programa por passagem; todos usam o mesmo vertex shader (quad.vert).
bool MonetApp::loadShaders() {
    bool ok = true;
    ok &= preShader_.load("quad.vert", "prefilter.frag");
    ok &= tensorShader_.load("quad.vert", "tensor.frag");
    ok &= blurShader_.load("quad.vert", "tensor_blur.frag");
    ok &= paintShader_.load("quad.vert", "paint.frag");
    ok &= heightShader_.load("quad.vert", "height.frag");
    ok &= compShader_.load("quad.vert", "composite.frag");
    ok &= displayShader_.load("quad.vert", "display.frag");
    // o quadrado já está em coordenadas de recorte (-1 a 1): nas passagens a MVP é a identidade
    for (Shader* s : {&preShader_, &tensorShader_, &blurShader_, &paintShader_, &heightShader_, &compShader_,
                       &displayShader_}) {
        s->use();
        s->set("MVP", glm::mat4(1.0f));
    }
    return ok;
}

//--------------------------------------------------------------------------------
// Lê a fotografia para uma textura RGBA8.
bool MonetApp::loadImage(const std::string& path) {
    stbi_set_flip_vertically_on_load(1);  // no OpenGL a textura começa no canto inferior esquerdo
    int n = 0;
    unsigned char* data = stbi_load(path.c_str(), &imgW_, &imgH_, &n, 4);
    if (!data) {
        std::cerr << "Cannot load '" << path << "': " << stbi_failure_reason() << std::endl;
        return false;
    }
    GLint maxSize = 0;  // a placa gráfica tem um tamanho máximo de textura
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxSize);
    if (imgW_ > maxSize || imgH_ > maxSize) {
        std::cerr << "Image larger than GL_MAX_TEXTURE_SIZE (" << maxSize << ")" << std::endl;
        stbi_image_free(data);
        return false;
    }
    srcTex_ = createTexture(imgW_, imgH_, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, data, GL_LINEAR);
    stbi_image_free(data);
    std::cout << "Loaded " << path << " (" << imgW_ << "x" << imgH_ << ")" << std::endl;
    return true;
}

//--------------------------------------------------------------------------------
// Um FBO por passagem. Todas trabalham na resolução da fotografia, seja qual for o tamanho da janela.
// RGBA16F guarda valores com vírgula (tensor, direções, alturas) sem perder precisão.
void MonetApp::createTargets() {
    rtPre_.create(imgW_, imgH_, {GL_RGBA16F});     // 1: imagem pré-filtrada
    rtTensor_.create(imgW_, imgH_, {GL_RGBA16F});  // 2: tensor de estrutura
    rtTmp_.create(imgW_, imgH_, {GL_RGBA16F});     // 3: tensor desfocado na horizontal
    rtFlow_.create(imgW_, imgH_, {GL_RGBA16F});    // 4: campo de direções (tangente e anisotropia)
    rtUnder_.create(imgW_, imgH_, {GL_RGBA16F, GL_RGBA16F});  // 5: camada de baixo (V2): cor + altura (MRT)
    rtPaint_.create(imgW_, imgH_, {GL_RGBA16F, GL_RGBA16F});  // 5: a pintura: cor + altura (MRT)
    rtHeight_.create(imgW_, imgH_, {GL_R32F}, GL_NEAREST);  // 6a: altura total h(x,y), um float por píxel
    rtFinal_.create(imgW_, imgH_, {GL_RGBA8});     // 6b: a pintura final (a que se grava)
    rtDebug_.create(imgW_, imgH_, {GL_RGBA8});  // vistas das normais / especular / difusa
    // a janela costuma mostrar a pintura reduzida: com mipmaps o grão da tela não fica serrilhado
    glBindTexture(GL_TEXTURE_2D, rtFinal_.color());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 16);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glGenerateMipmap(GL_TEXTURE_2D);
}

//--------------------------------------------------------------------------------
// O quadrado que cobre o ecrã: dois triângulos em coordenadas de recorte. Cada vértice tem a posição
// (x, y) no atributo 0 e as coordenadas de textura (u, v) no atributo 1, intercaladas no mesmo VBO.
void MonetApp::createQuad() {
    const float v[] = {
        -1.f, -1.f, 0.f, 0.f,   1.f, -1.f, 1.f, 0.f,   1.f, 1.f, 1.f, 1.f,
        -1.f, -1.f, 0.f, 0.f,   1.f,  1.f, 1.f, 1.f,  -1.f, 1.f, 0.f, 1.f,
    };
    glGenVertexArrays(1, &quadVao_);
    glGenBuffers(1, &quadVbo_);
    glBindVertexArray(quadVao_);
    glBindBuffer(GL_ARRAY_BUFFER, quadVbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(v), v, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
    glEnableVertexAttribArray(1);
    glBindVertexArray(0);
}

// =====================================================================================================
// desenho: o pipeline
// =====================================================================================================

// Desenha o quadrado: cada píxel do FBO ligado corre o fragment shader uma vez.
void MonetApp::drawQuad() const {
    glBindVertexArray(quadVao_);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);
}

// Liga uma textura a uma unidade (o sampler do shader recebe o número da unidade).
void MonetApp::bindTex(int unit, GLuint tex) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, tex);
}

//--------------------------------------------------------------------------------
// Corre todas as passagens pela ordem: cada uma escreve no seu FBO e a seguinte lê essa textura.
// No fim mede o tempo na GPU (o glFinish espera que ela acabe).
void MonetApp::renderPipeline(float time) {
    auto t0 = std::chrono::high_resolution_clock::now();
    glDisable(GL_DEPTH_TEST);  // imagens 2D: sem profundidade nem transparência
    glDisable(GL_BLEND);
    const glm::vec2 res(imgW_, imgH_);

    // Passagem 1: pré-filtro (bilateral / mediana) e ondas na água de Giverny
    rtPre_.bind();
    preShader_.use();
    bindTex(0, srcTex_);
    preShader_.set("Src", 0);
    preShader_.set("Resolution", res);
    preShader_.set("Mode", p_.prefilter);
    preShader_.set("Water", int(p_.water));
    preShader_.set("WaterLine", p_.waterLine);
    preShader_.set("Time", p_.animateWater ? time : 0.0f);
    drawQuad();

    // Passagem 2: gradiente da luminância com um operador 3x3 -> tensor de estrutura
    rtTensor_.bind();
    tensorShader_.use();
    bindTex(0, rtPre_.color());
    tensorShader_.set("Src", 0);
    tensorShader_.set("Resolution", res);
    tensorShader_.set("Op", p_.gradOp);
    tensorShader_.set("Raw", 0);
    drawQuad();

    // Passagens 3/4: Gaussiana separável sobre o tensor (horizontal, depois vertical) e, na segunda,
    // os valores e vetores próprios. Pincéis maiores seguem direções mais suaves (sigma maior).
    const float sigma = 2.0f + 0.15f * p_.brush;
    blurShader_.use();
    blurShader_.set("Src", 0);
    blurShader_.set("Resolution", res);
    blurShader_.set("Sigma", sigma);

    rtTmp_.bind();  // horizontal
    bindTex(0, rtTensor_.color());
    blurShader_.set("Direction", glm::vec2(1, 0));
    blurShader_.set("ComputeFlow", 0);
    drawQuad();

    rtFlow_.bind();  // vertical + campo de direções
    bindTex(0, rtTmp_.color());
    blurShader_.set("Direction", glm::vec2(0, 1));
    blurShader_.set("ComputeFlow", 1);
    drawQuad();

    // Passagem 5: as pinceladas (uma vez, ou camada grossa com pincel 2,4x maior e depois o detalhe)
    if (p_.layered && !p_.pointillism) {
        runPaintPass(rtUnder_, p_.brush * 2.4f, 1);
        runPaintPass(rtPaint_, p_.brush, 2);
    } else {
        runPaintPass(rtPaint_, p_.brush, 0);
    }

    // Passagem 6: altura total (6a), depois relevo do impasto + tela de linho (+ Phong) (6b)
    renderComposite();

    glFinish();
    auto t1 = std::chrono::high_resolution_clock::now();
    lastPipelineMs_ = std::chrono::duration<double, std::milli>(t1 - t0).count();
}

//--------------------------------------------------------------------------------
// Passagem 5 para o FBO rt. layer: 0 pintura numa só camada, 1 camada de baixo, 2 detalhe por cima
// (lê a camada de baixo nas unidades 2 e 3).
void MonetApp::runPaintPass(RenderTarget& rt, float brush, int layer) {
    rt.bind();
    paintShader_.use();
    bindTex(0, rtPre_.color());     // cores (imagem pré-filtrada)
    bindTex(1, rtFlow_.color());    // direções das pinceladas
    bindTex(2, rtUnder_.color(0));
    bindTex(3, rtUnder_.color(1));
    paintShader_.set("Src", 0);
    paintShader_.set("Flow", 1);
    paintShader_.set("UnderColor", 2);
    paintShader_.set("UnderHeight", 3);
    paintShader_.set("Resolution", glm::vec2(imgW_, imgH_));
    paintShader_.set("Brush", brush);
    paintShader_.set("Broken", p_.broken);
    paintShader_.set("Iso", int(p_.iso));
    paintShader_.set("Layer", layer);
    paintShader_.set("Pointillism", int(p_.pointillism));
    paintShader_.set("Preset", p_.preset);
    paintShader_.set("Water", int(p_.water));
    paintShader_.set("WaterLine", p_.waterLine);
    paintShader_.set("Knife", int(p_.knife && !p_.pointillism));
    drawQuad();
}

// A pintura final, para o FBO rtFinal_.
void MonetApp::renderComposite() {
    renderComposite(rtFinal_, 0);
}

//--------------------------------------------------------------------------------
// Passagem 6a: altura da tinta + trama da tela de linho -> dst, um float por píxel. Fica numa passagem à
// parte para a 6b ler as alturas dos vizinhos (Sobel) sem as voltar a calcular 9 vezes por píxel.
void MonetApp::runHeightPass(RenderTarget& dst, GLuint paintHeight, float canvas, float relief) {
    dst.bind();
    heightShader_.use();
    bindTex(1, paintHeight);
    heightShader_.set("PaintHeight", 1);
    heightShader_.set("Resolution", glm::vec2(dst.width, dst.height));
    heightShader_.set("Canvas", canvas);
    heightShader_.set("Relief", relief);
    drawQuad();
}

//--------------------------------------------------------------------------------
// Passagem 6 completa para o FBO rt. output: 0 a pintura, 1 normais, 2 só o especular, 3 só o difuso
// (as vistas de depuração da variante 4); 4 e 5 só nos testes de evaluation_phong.cpp.
void MonetApp::renderComposite(RenderTarget& rt, int output) {
    runHeightPass(rtHeight_, rtPaint_.color(1), p_.canvas, p_.relief);

    rt.bind();
    compShader_.use();
    bindTex(0, rtPaint_.color(0));
    bindTex(1, rtPaint_.color(1));
    bindTex(2, rtHeight_.color());  // altura total da 6a
    compShader_.set("PaintColor", 0);
    compShader_.set("PaintHeight", 1);
    compShader_.set("TotalHeight", 2);
    compShader_.set("Resolution", glm::vec2(imgW_, imgH_));
    compShader_.set("Canvas", p_.canvas);
    compShader_.set("Relief", p_.relief);
    compShader_.set("Phong", int(p_.phong));
    // luz direcional e material de Phong (os mesmos nomes que no Cookbook)
    compShader_.set("light.direction", lightDirection(p_.lightAz, p_.lightEl));
    compShader_.set("light.color", glm::vec3(1.0f, 0.97f, 0.90f));  // luz do dia, um pouco quente
    compShader_.set("material.ambient", p_.ka);
    compShader_.set("material.diffuse", p_.kd);
    compShader_.set("material.specular", p_.ks);
    compShader_.set("material.shininess", p_.shininess);
    compShader_.set("HeightScale", p_.heightScale);
    compShader_.set("NormalOp", p_.normalOp);
    compShader_.set("Output", output);
    drawQuad();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (rt.tex.size() == 1 && &rt == &rtFinal_) {  // refazer os mipmaps da pintura nova
        glBindTexture(GL_TEXTURE_2D, rtFinal_.color());
        glGenerateMipmap(GL_TEXTURE_2D);
    }
}

//--------------------------------------------------------------------------------
// Mostra na janela a pintura (ou a vista escolhida com V / O), sem a deformar.
void MonetApp::display() {
    int fbw, fbh;
    glfwGetFramebufferSize(window_, &fbw, &fbh);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, fbw, fbh);
    glClearColor(0.0f, 0.0f, 0.4f, 0.0f);  // a cor das barras à volta da imagem
    glClear(GL_COLOR_BUFFER_BIT);

    // barras com a GLM: escala do quadrado [-1,1] para a imagem manter as proporções na janela
    float s = std::min(fbw / float(imgW_), fbh / float(imgH_));
    glm::mat4 MVP = glm::scale(glm::mat4(1.0f), glm::vec3(imgW_ * s / fbw, imgH_ * s / fbh, 1.0f));

    int mode = 0;          // modo do display.frag (0 pintura, 1 original, 2.. vistas de depuração)
    GLuint finalTex = 0;   // 0 -> a pintura final
    if (p_.showOriginal) {
        mode = 1;
    } else if (p_.view >= VIEW_NORMALS) {
        // vistas da variante 4: pinta o termo de luz pedido para o rtDebug_ e mostra-o
        int output = (p_.view == VIEW_NORMALS) ? 1 : (p_.view == VIEW_SPECULAR) ? 2 : 3;
        renderComposite(rtDebug_, output);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, fbw, fbh);
        mode = 0;
        finalTex = rtDebug_.color();
    } else {
        mode = (p_.view == VIEW_PAINTING) ? 0 : p_.view + 1;
    }
    displayShader_.use();
    displayShader_.set("MVP", MVP);
    drawDisplay(mode, finalTex);
    displayShader_.set("MVP", glm::mat4(1.0f));  // a gravação das vistas usa o quadrado inteiro
}

//--------------------------------------------------------------------------------
// Liga todas as texturas que o display.frag pode mostrar e desenha o quadrado no framebuffer ligado.
void MonetApp::drawDisplay(int mode, GLuint finalTex) {
    displayShader_.use();
    bindTex(0, finalTex ? finalTex : rtFinal_.color());
    bindTex(1, srcTex_);
    bindTex(2, rtFlow_.color());
    bindTex(3, rtPre_.color());
    bindTex(4, rtPaint_.color(1));
    displayShader_.set("Final", 0);
    displayShader_.set("Original", 1);
    displayShader_.set("Flow", 2);
    displayShader_.set("Pre", 3);
    displayShader_.set("Height", 4);
    displayShader_.set("Mode", mode);
    displayShader_.set("Split", p_.split);
    displayShader_.set("Resolution", glm::vec2(imgW_, imgH_));
    drawQuad();
}

// =====================================================================================================
// gravar imagens
// =====================================================================================================

// Desenha uma vista (fluxo, arestas, altura...) num FBO temporário do tamanho da imagem e grava-a.
bool MonetApp::saveView(int mode, const std::string& path) {
    RenderTarget rt;
    rt.create(imgW_, imgH_, {GL_RGBA8});
    rt.bind();
    drawDisplay(mode);
    bool ok = savePNG(path, rt.fbo);
    rt.destroy();
    return ok;
}

//--------------------------------------------------------------------------------
// Lê os píxeis do FBO (por omissão, a pintura final em resolução completa) e grava-os em PNG. Não lê a
// janela, por isso o PNG não tem as barras nem o texto das teclas.
bool MonetApp::savePNG(const std::string& path, GLuint fbo) {
    std::vector<unsigned char> px(size_t(imgW_) * imgH_ * 3);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo ? fbo : rtFinal_.fbo);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);  // linhas RGB seguidas, sem bytes de alinhamento
    glReadPixels(0, 0, imgW_, imgH_, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);

    fs::path p(path);
    if (p.has_parent_path()) fs::create_directories(p.parent_path());  // cria a pasta se faltar
    stbi_flip_vertically_on_write(1);  // o OpenGL lê de baixo para cima; o PNG começa em cima
    bool ok = stbi_write_png(path.c_str(), imgW_, imgH_, 3, px.data(), imgW_ * 3) != 0;
    std::cout << (ok ? "Saved " : "FAILED to save ") << path << " (" << imgW_ << "x" << imgH_ << ")"
              << std::endl;
    return ok;
}

// Nome do PNG gravado com S: output/monet_AAAAMMDD_HHMMSS.png
std::string MonetApp::timestampedOutputPath() const {
    std::time_t t = std::time(nullptr);
    char buf[64];
    std::strftime(buf, sizeof(buf), "%Y%m%d_%H%M%S", std::localtime(&t));
    return std::string("output/monet_") + buf + ".png";
}

//--------------------------------------------------------------------------------
// --gallery: pinta a mesma fotografia com cada variante e com pincel / cor partida diferentes, e grava
// também as vistas de depuração (para o relatório).
int MonetApp::renderGallery(const std::string& dir) {
    // nome do ficheiro, variante (-1 = só o pipeline base) e, se for preciso, um ajuste extra
    struct Job { const char* name; int variant; void (*tweak)(Params&); };
    const Job jobs[] = {
        {"core_monet", -1, nullptr},
        {"v0_isotropic_kuwahara", 0, nullptr},
        {"v1_scharr", 1, nullptr},
        {"v2_layered_underpainting", 2, nullptr},
        {"v3_pointillism", 3, nullptr},
        {"v4_phong_impasto", 4, nullptr},
        {"v5_water_ripples", 5, nullptr},
        {"v6_bilateral", 6, nullptr},
        {"v7_prewitt", 7, nullptr},
        {"v8_dawn", 8, nullptr},
        {"v8_noon", 8, [](Params& p) { p.preset = PRESET_NOON; }},
        {"v8_sunset", 8, [](Params& p) { p.preset = PRESET_SUNSET; }},
        {"v9_median", 9, nullptr},
        {"core_brush_small", -1, [](Params& p) { p.brush *= 0.6f; }},
        {"core_brush_large", -1, [](Params& p) { p.brush *= 1.8f; }},
        {"core_broken_0", -1, [](Params& p) { p.broken = 0.0f; }},
        {"core_broken_1", -1, [](Params& p) { p.broken = 1.0f; }},
    };
    for (const Job& j : jobs) {
        p_ = base_;
        applyVariant(p_, j.variant);
        if (j.tweak) j.tweak(p_);
        renderPipeline(0.0f);
        std::cout << "  " << j.name << ": " << lastPipelineMs_ << " ms" << std::endl;
        if (!savePNG(dir + "/" + j.name + ".png")) return 1;
    }
    // vistas para o relatório: campo de direções de cada operador de gradiente, arestas, altura
    for (int op = 0; op < 3; ++op) {
        p_ = base_;
        p_.gradOp = op;
        renderPipeline(0.0f);
        saveView(3, dir + "/flow_lic_" + std::string(gradName(op)) + ".png");
    }
    p_ = base_;
    renderPipeline(0.0f);
    saveView(4, dir + "/edges.png");
    saveView(6, dir + "/height.png");
    p_.view = VIEW_SPLIT;
    saveView(2, dir + "/split_original_painting.png");
    return 0;
}

// =====================================================================================================
// ciclo principal e interação
// =====================================================================================================

// Faz o trabalho sem janela pedido nas opções, ou abre o ciclo da janela até ESC.
int MonetApp::run() {
    if (opt_.evaluate) {
        int r = runEvaluation();
        return r ? r : runPhongEvaluation();
    }
    if (!opt_.phongStudy.empty()) return runPhongStudy(opt_.phongStudy);
    if (!opt_.gallery.empty()) return renderGallery(opt_.gallery);
    if (!opt_.out.empty()) {
        renderPipeline(0.0f);
        std::cout << "Pipeline: " << lastPipelineMs_ << " ms" << std::endl;
        return savePNG(opt_.out) ? 0 : 1;
    }

    printHelp();
    printState();
    glfwSetInputMode(window_, GLFW_STICKY_KEYS, GL_TRUE);  // não perder um ESC entre frames
    do {
        draw();
        glfwSwapBuffers(window_);
        if ((p_.water && p_.animateWater) || p_.animateLight)
            glfwPollEvents();  // há animação: frame a frame
        else
            glfwWaitEventsTimeout(0.25);  // nada se mexe: não gastar a GPU à toa
    } while (glfwGetKey(window_, GLFW_KEY_ESCAPE) != GLFW_PRESS && glfwWindowShouldClose(window_) == 0);
    return 0;
}

//--------------------------------------------------------------------------------
// Um frame: volta a correr só as passagens cujas entradas mudaram e mostra o resultado. Mudar a luz só
// refaz a passagem 6; mudar o pincel refaz o pipeline todo.
void MonetApp::draw() {
    if (p_.water && p_.animateWater) dirtyPaint_ = true;
    if (p_.animateLight) {
        // a luz roda à volta da tela: vê-se o brilho a deslizar pelos sulcos da tinta
        p_.lightAz = std::fmod(float(glfwGetTime()) * 40.0f, 360.0f);
        dirtyComposite_ = true;
    }
    if (dirtyPaint_) {
        renderPipeline(float(glfwGetTime()));
        dirtyPaint_ = dirtyComposite_ = false;
        updateTitle();
    } else if (dirtyComposite_) {
        renderComposite();
        dirtyComposite_ = false;
    }
    display();
    drawKeyHelp();
}

//--------------------------------------------------------------------------------
// Canto inferior esquerdo: o aviso apagado "H · teclas" ou, depois do H, a lista das teclas. Não há
// painel por trás: a pintura fica como está e uma sombra leve deixa ler o texto. Os tamanhos estão em
// pontos e multiplicam-se pela escala do ecrã Retina (framebuffer / janela).
void MonetApp::drawKeyHelp() {
    int fbw, fbh, ww, wh;
    glfwGetFramebufferSize(window_, &fbw, &fbh);
    glfwGetWindowSize(window_, &ww, &wh);
    const float s = ww > 0 ? fbw / float(ww) : 1.0f;
    const float margin = 12.0f * s;

    if (!showKeys_) {  // só o aviso: sombra deslocada 1 ponto, depois o texto
        const float size = 12.0f * s;
        const float y = fbh - margin - size;
        overlay_.text(margin + s, y + s, "H · teclas", size, glm::vec4(0.0f, 0.0f, 0.0f, 0.40f));
        overlay_.text(margin, y, "H · teclas", size, glm::vec4(1.0f, 1.0f, 1.0f, 0.60f));
        overlay_.draw(fbw, fbh);
        return;
    }

    struct Row { const char* key; const char* desc; };   // key == nullptr: título de secção
    static const Row rows[] = {
        {nullptr, "geral"},
        {"Espaço O", "original / pintura"},
        {"+ -", "tamanho do pincel"},
        {"] [", "cor partida"},
        {"S", "gravar PNG"},
        {"V", "mudar vista"},
        {"C", "grão da tela"},
        {nullptr, "variante 4"},
        {"I", "Phong"},
        {"J", "espátula / cerdas"},
        {"rato", "mover a luz"},
        {"Y", "luz em órbita"},
        {"X Z", "brilho n"},
        {"E D", "especular ks"},
        {"Q", "Sobel / dif. centrais"},
        {nullptr, "outras"},
        {"0-9", "variantes"},
        {"K G L P W F T", "extras"},
        {"R", "recarregar shaders"},
        {"H", "esconder"},
        {"Esc", "sair"},
    };
    const int n = int(sizeof(rows) / sizeof(rows[0]));

    // se a janela for baixa demais para a lista toda, o texto encolhe
    float size = 12.5f * s;
    const float rowsH = n * 1.3f + 2 * 0.4f;   // em unidades de size (dois espaços extra entre secções)
    const float maxH = fbh - 2.0f * margin;
    if ((rowsH * size + 2.0f * 10.0f * s) > maxH) size = std::max(6.0f * s, (maxH - 20.0f * s) / rowsH);
    const float line = 1.3f * size, pad = 10.0f * s, gap = 1.2f * size;

    float keyW = 0.0f;  // a coluna das descrições começa depois da tecla mais larga
    for (const Row& r : rows)
        if (r.key) keyW = std::max(keyW, overlay_.textWidth(r.key, size));
    const float h = 2.0f * pad + rowsH * size;
    const float x0 = margin, y0 = fbh - margin - h;

    const glm::vec4 shadow(0.0f, 0.0f, 0.0f, 0.45f);
    // cada texto: primeiro a sombra, depois o texto por cima
    auto label = [&](float x, float y, const char* t, const glm::vec4& c) {
        overlay_.text(x + s, y + s, t, size, shadow);
        overlay_.text(x, y, t, size, c);
    };
    float y = y0 + pad;
    for (int i = 0; i < n; ++i) {
        const Row& r = rows[i];
        if (!r.key) {
            if (i > 0) y += 0.4f * size;  // espaço antes de cada secção
            label(x0 + pad, y, r.desc, glm::vec4(1.0f, 1.0f, 1.0f, 0.50f));
        } else {
            label(x0 + pad, y, r.key, glm::vec4(1.0f, 0.90f, 0.70f, 0.90f));
            label(x0 + pad + keyW + gap, y, r.desc, glm::vec4(1.0f, 1.0f, 1.0f, 0.80f));
        }
        y += line;
    }
    overlay_.draw(fbw, fbh);
}

//--------------------------------------------------------------------------------
// Teclas de letras e símbolos (a GLFW já dá o carácter certo para o teclado português). repaint diz se é
// preciso o pipeline todo; as teclas da luz e da tela só pedem a passagem 6 (dirtyComposite_).
void MonetApp::onChar(unsigned int c) {
    bool repaint = true;
    switch (c) {
        case '+': case '=': p_.brush = std::min(p_.brush + 1.0f, 48.0f); break;
        case '-': case '_': p_.brush = std::max(p_.brush - 1.0f, 3.0f); break;
        case ']': case '>': p_.broken = std::min(p_.broken + 0.1f, 1.0f); break;
        case '[': case '<': p_.broken = std::max(p_.broken - 0.1f, 0.0f); break;
        case 'k': case 'K': p_.iso = !p_.iso; break;
        case 'g': case 'G': p_.gradOp = (p_.gradOp + 1) % 3; break;
        case 'l': case 'L': p_.layered = !p_.layered; break;
        case 'p': case 'P': p_.pointillism = !p_.pointillism; break;
        case 'w': case 'W': p_.water = !p_.water; break;
        case 'a': case 'A': p_.animateWater = !p_.animateWater; break;
        case 'n': case 'N': p_.waterLine = std::max(p_.waterLine - 0.05f, 0.05f); break;
        case 'm': case 'M': p_.waterLine = std::min(p_.waterLine + 0.05f, 0.95f); break;
        case 'f': case 'F': p_.prefilter = (p_.prefilter + 1) % 3; break;
        case 't': case 'T': p_.preset = (p_.preset + 1) % 4; break;
        case 'i': case 'I': p_.phong = !p_.phong; repaint = false; dirtyComposite_ = true; break;
        case 'j': case 'J': p_.knife = !p_.knife; break;
        case 'x': case 'X': p_.shininess = std::min(p_.shininess * 1.5f, 512.0f); repaint = false; dirtyComposite_ = true; break;
        case 'z': case 'Z': p_.shininess = std::max(p_.shininess / 1.5f, 2.0f); repaint = false; dirtyComposite_ = true; break;
        case 'e': case 'E': p_.ks = std::min(p_.ks + 0.1f, 2.0f); repaint = false; dirtyComposite_ = true; break;
        case 'd': case 'D': p_.ks = std::max(p_.ks - 0.1f, 0.0f); repaint = false; dirtyComposite_ = true; break;
        case 'y': case 'Y': p_.animateLight = !p_.animateLight; repaint = false; break;
        case 'q': case 'Q': p_.normalOp = 1 - p_.normalOp; repaint = false; dirtyComposite_ = true; break;
        case 'c': case 'C':  // tela: 1 -> 0 -> 0,5 -> 1
            p_.canvas = (p_.canvas > 0.75f) ? 0.0f : (p_.canvas > 0.25f ? 1.0f : 0.5f);
            repaint = false; dirtyComposite_ = true; break;
        case 'v': case 'V': p_.view = (p_.view + 1) % VIEW_COUNT; repaint = false; break;
        case 'o': case 'O': p_.showOriginal = !p_.showOriginal; repaint = false; break;
        case 's': case 'S': savePNG(timestampedOutputPath()); return;  // grava sem mudar nada
        case 'r': case 'R':
            if (loadShaders()) std::cout << "Shaders reloaded" << std::endl;
            break;
        case 'h': case 'H': showKeys_ = !showKeys_; return;
        default:
            if (c >= '0' && c <= '9') {  // variante N, mas mantém o pincel e a cor partida atuais
                float brush = p_.brush, broken = p_.broken;
                applyVariant(p_, int(c - '0'));
                p_.brush = brush;
                p_.broken = broken;
                std::cout << "Variant " << char(c) << " preset applied" << std::endl;
            } else {
                return;
            }
    }
    if (repaint) dirtyPaint_ = true;
    updateTitle();
    printState();
}

//--------------------------------------------------------------------------------
// Teclas sem carácter (ESC, espaço, setas) e o teclado numérico.
void MonetApp::onKey(int key, int action, int /*mods*/) {
    if (action != GLFW_PRESS && action != GLFW_REPEAT) return;
    switch (key) {
        case GLFW_KEY_ESCAPE: glfwSetWindowShouldClose(window_, GLFW_TRUE); break;
        case GLFW_KEY_SPACE:
            if (action == GLFW_PRESS) { p_.showOriginal = !p_.showOriginal; updateTitle(); }
            break;
        case GLFW_KEY_UP: onChar('+'); break;
        case GLFW_KEY_DOWN: onChar('-'); break;
        case GLFW_KEY_RIGHT: onChar(']'); break;
        case GLFW_KEY_LEFT: onChar('['); break;
        case GLFW_KEY_KP_ADD: onChar('+'); break;
        case GLFW_KEY_KP_SUBTRACT: onChar('-'); break;
        default: break;
    }
}

//--------------------------------------------------------------------------------
// Rato: na vista lado a lado move a divisória; a arrastar com o botão esquerdo move a luz.
void MonetApp::onCursor(double x, double y) {
    int ww, wh;
    glfwGetWindowSize(window_, &ww, &wh);
    // posição do rato -> coordenadas (u, v) da imagem, descontando as barras
    float s = std::min(ww / float(imgW_), wh / float(imgH_));
    float ox = (ww - imgW_ * s) * 0.5f, oy = (wh - imgH_ * s) * 0.5f;
    float u = std::clamp(float((x - ox) / (imgW_ * s)), 0.0f, 1.0f);
    float v = std::clamp(1.0f - float((y - oy) / (imgH_ * s)), 0.0f, 1.0f);

    if (p_.view == VIEW_SPLIT) p_.split = u;
    if (mouseDown_) {
        // mover a luz: azimute = direção do centro da tela para o rato; elevação = 85° no centro,
        // a descer até 10° na borda
        glm::vec2 d(u * 2.0f - 1.0f, v * 2.0f - 1.0f);
        float len = std::min(glm::length(d), 1.0f);
        if (len > 1e-3f) p_.lightAz = glm::degrees(std::atan2(d.y, d.x));
        p_.lightEl = 85.0f - 75.0f * len;
        dirtyComposite_ = true;
        updateTitle();
    }
}

// Guarda se o botão esquerdo está carregado.
void MonetApp::onMouseButton(int button, int action) {
    if (button == GLFW_MOUSE_BUTTON_LEFT) mouseDown_ = (action == GLFW_PRESS);
}

//--------------------------------------------------------------------------------
// Título da janela com o estado atual (vista, pincel, variantes ligadas, tempo do pipeline).
void MonetApp::updateTitle() {
    std::ostringstream t;
    t << "Rodrigo Ferreira 53584 - Trabalho 3 (Monet) | " << (p_.showOriginal ? "ORIGINAL" : viewName(p_.view))
      << " | brush " << int(p_.brush) << " | broken " << int(p_.broken * 100 + 0.5f) << "%"
      << " | " << (p_.iso ? "iso" : "aniso") << " Kuwahara | " << gradName(p_.gradOp)
      << " | " << presetName(p_.preset);
    if (p_.prefilter) t << " | " << prefilterName(p_.prefilter);
    if (p_.layered) t << " | layered";
    if (p_.pointillism) t << " | pointillism";
    if (p_.phong)
        t << " | Phong n=" << int(p_.shininess) << " ks=" << int(p_.ks * 100 + 0.5f) / 100.0f
          << " light " << int(p_.lightAz) << "/" << int(p_.lightEl) << "deg";
    if (p_.knife) t << " | knife";
    if (p_.water) t << " | water";
    t << " | " << int(lastPipelineMs_ + 0.5) << " ms";
    glfwSetWindowTitle(window_, t.str().c_str());
}

// Uma linha no terminal com todos os parâmetros (depois de cada tecla).
void MonetApp::printState() const {
    std::cout << "[state] brush=" << p_.brush << " broken=" << p_.broken
              << " kuwahara=" << (p_.iso ? "isotropic" : "anisotropic")
              << " gradient=" << gradName(p_.gradOp) << " prefilter=" << prefilterName(p_.prefilter)
              << " preset=" << presetName(p_.preset) << " layered=" << p_.layered
              << " pointillism=" << p_.pointillism << " phong=" << p_.phong << " knife=" << p_.knife
              << " n=" << p_.shininess << " ks=" << p_.ks << " light(az,el)=(" << p_.lightAz << ","
              << p_.lightEl << ") normals=" << (p_.normalOp ? "Sobel" : "central") << " water=" << p_.water
              << " waterline=" << p_.waterLine << " canvas=" << p_.canvas << " view=" << viewName(p_.view) << std::endl;
}

// Lista das teclas no terminal, ao abrir a janela.
void MonetApp::printHelp() const {
    std::cout <<
        "\n=== Rodrigo Ferreira 53584 - Monet Painter - controls =================\n"
        "  SPACE / O     toggle original photograph vs painted view\n"
        "  + / - (Up/Dn) brush (dab) size\n"
        "  ] / [ (Rt/Lt) broken-colour intensity\n"
        "  S             save the full-resolution FBO result to output/*.png\n"
        "  V             cycle view: painting, split, flow field, edges, pre-filter, height,\n"
        "                normal map, specular term, diffuse term\n"
        "  C             linen canvas grain: on / half / off\n"
        "  --- variants (student-number digit) ---\n"
        "  0..9          apply the preset of variant N (resets the other variants)\n"
        "  K   [0]       isotropic box Kuwahara <-> anisotropic elliptical Kuwahara\n"
        "  G   [1,7]     gradient operator: Sobel -> Scharr -> Prewitt\n"
        "  L   [2]       multi-pass layered underpainting\n"
        "  P   [3]       pointillism (Seurat) mode\n"
        "  --- variant 4 (student 53584): palette-knife Phong impasto ---\n"
        "  I             Phong lighting on/off        J  palette-knife stroke profile on/off\n"
        "  mouse drag    move the light (azimuth/elevation)   Y  orbit the light\n"
        "  X / Z         shininess n up / down        E / D  specular ks up / down\n"
        "  Q             height derivatives: Sobel <-> central differences\n"
        "  --- other variants ---\n"
        "  W   [5]       Giverny water ripples (A = animate, N/M = lower/raise water line)\n"
        "  F   [6,9]     pre-filter: none -> bilateral -> median 3x3\n"
        "  T   [8]       time of day: Monet -> Dawn -> Noon -> Sunset\n"
        "  R             reload shaders     H  key list in the window     ESC  quit\n"
        "========================================================================\n"
              << std::endl;
}
