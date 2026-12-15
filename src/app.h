#pragma once
// MonetApp: lê uma fotografia e transforma-a numa pintura impressionista ao estilo de Monet, com uma
// cadeia de passagens GLSL. Cada passagem desenha um quadrado que cobre o ecrã para dentro de um FBO, e a
// passagem seguinte lê essa textura.
//
//   Src --(pré-filtro: bilateral/mediana + ondas na água)--> Pre
//   Pre --(tensor de estrutura com Sobel/Scharr/Prewitt)---> Tensor
//   Tensor --(Gaussiana separável + valores próprios)------> Flow (tangente t, anisotropia)
//   Pre + Flow --(pinceladas + Kuwahara anisotrópico + HSV)> Paint (cor, altura da tinta)
//        [modo em camadas: primeiro a camada grossa (Under), depois o detalhe por cima]
//   Paint --(altura total: tinta + tela de linho)----------> Height (R32F)
//   Paint + Height --(relevo do impasto, Phong)------------> Final (RGBA8, gravado em PNG)
//   Final / original / vistas de depuração --> janela (com barras, sem deformar a imagem)

#include "overlay.h"        // texto das teclas por cima da janela
#include "render_target.h"  // FBOs com uma ou mais texturas
#include "shader.h"         // compilar shaders e enviar uniforms

#include <GL/glew.h>     // GLEW: funções do OpenGL moderno
#include <GLFW/glfw3.h>  // GLFW: janela, contexto OpenGL, teclado e rato
#include <glm/glm.hpp>   // GLM: vetores e matrizes

#include <string>

// operador do gradiente no tensor de estrutura (Sobel por omissão; Scharr na V1, Prewitt na V7)
enum GradientOp { GRAD_SOBEL = 0, GRAD_SCHARR = 1, GRAD_PREWITT = 2 };
// filtro antes de pintar: nenhum, bilateral (V6) ou mediana (V9)
enum PreFilter { PRE_NONE = 0, PRE_BILATERAL = 1, PRE_MEDIAN = 2 };
// paletas da hora do dia (V8): Monet normal, madrugada, meio-dia, pôr do sol
enum Preset { PRESET_MONET = 0, PRESET_DAWN = 1, PRESET_NOON = 2, PRESET_SUNSET = 3 };
// o que a janela mostra (tecla V): a pintura, comparação lado a lado, ou uma passagem intermédia
enum ViewMode {
    VIEW_PAINTING = 0, VIEW_SPLIT, VIEW_FLOW, VIEW_EDGES, VIEW_PREFILTERED, VIEW_HEIGHT,
    VIEW_NORMALS, VIEW_SPECULAR, VIEW_DIFFUSE, VIEW_COUNT
};

// Todos os parâmetros da pintura que o teclado muda. Vn = variante n do enunciado.
struct Params {
    float brush = 8.0f;        // tamanho da célula de cada pincelada, em píxeis (o pincel)
    float broken = 0.5f;       // intensidade da cor partida / mistura ótica [0,1]
    bool iso = false;          // V0: Kuwahara isotrópico (quadrados) + pinceladas redondas
    int gradOp = GRAD_SOBEL;   // V1 Scharr, V7 Prewitt
    bool layered = false;      // V2: camada grossa por baixo + passagem de detalhe
    bool pointillism = false;  // V3: pontos de Seurat sobre fundo claro
    bool phong = false;        // V4: brilho especular de Phong (espátula)
    bool knife = false;        // V4: perfil da espátula (facetas planas + rebordos)
    float shininess = 20.0f;   // expoente n de Phong (brilho)
    float ks = 0.60f;          // coeficiente especular ks
    float ka = 0.35f;          // coeficiente ambiente ka
    float kd = 0.65f;          // coeficiente difuso kd
    float heightScale = 2.2f;  // k: píxeis por unidade de altura da tinta (exagera a inclinação)
    int normalOp = 1;          // derivadas da altura: 0 diferenças centrais, 1 Sobel
    float lightAz = 135.0f;    // azimute da luz em graus (135 = canto superior esquerdo)
    float lightEl = 55.0f;     // elevação da luz acima da tela, em graus
    bool animateLight = false; // a luz roda sozinha à volta da tela
    bool water = false;        // V5: ondas na água de Giverny
    bool animateWater = false; // as ondas mexem-se com o tempo
    float waterLine = 0.40f;   // linha de água: fração da altura (a contar de baixo)
    int prefilter = PRE_NONE;  // V6 bilateral, V9 mediana
    int preset = PRESET_MONET; // V8 paletas da hora do dia
    float canvas = 1.0f;       // força do grão da tela de linho
    float relief = 1.0f;       // força do relevo do impasto
    int view = VIEW_PAINTING;  // o que a janela mostra (ViewMode)
    bool showOriginal = false; // mostrar a fotografia original (tecla O)
    float split = 0.5f;        // posição da divisória em VIEW_SPLIT (0 a 1)
};

// Opções da linha de comandos (lidas em main.cpp).
struct Options {
    std::string image;      // fotografia a pintar
    std::string out;        // pintar sem janela, gravar este PNG e sair
    std::string gallery;    // pintar todas as variantes para uma pasta, sem janela
    bool evaluate = false;  // testes sintéticos do gradiente e de Phong
    std::string phongStudy; // estudo da variante 4 sobre a fotografia (figuras, tempos, estatísticas)
    int variant = 4;        // 0..9, variante pelo número de aluno (53584 -> 4); -1 = só o pipeline base
    Params params;
    bool brushSet = false;  // o --brush foi dado (a variante não muda o pincel)
};

// A aplicação: janela, texturas, FBOs, shaders, desenho de cada frame e interação.
class MonetApp {
public:
    ~MonetApp();
    bool init(const Options& opt);
    int run();  // ciclo com janela, ou o trabalho sem janela pedido nas opções

    // nomes para o título da janela e para o terminal
    static const char* gradName(int op);
    static const char* prefilterName(int f);
    static const char* presetName(int p);
    static const char* viewName(int v);
    static void applyVariant(Params& p, int variant);           // liga os parâmetros de uma variante
    static glm::vec3 lightDirection(float azDeg, float elDeg);  // azimute/elevação -> vetor unitário

private:
    // preparação (com a mesma estrutura das aulas práticas)
    bool transferDataToGPUMemory();
    void cleanupDataFromGPU();
    void draw();
    bool loadImage(const std::string& path);
    bool loadShaders();
    void createTargets();
    void createQuad();

    // desenho
    void renderPipeline(float time);
    void runPaintPass(RenderTarget& rt, float brush, int layer);
    void renderComposite();
    void renderComposite(RenderTarget& rt, int output);
    void runHeightPass(RenderTarget& dst, GLuint paintHeight, float canvas, float relief);
    void display();
    void drawQuad() const;
    static void bindTex(int unit, GLuint tex);

    // saída
    bool savePNG(const std::string& path, GLuint fbo = 0);  // 0 -> a pintura final
    bool saveView(int mode, const std::string& path);       // uma vista da janela / de depuração
    void drawDisplay(int mode, GLuint finalTex = 0);
    std::string timestampedOutputPath() const;
    int renderGallery(const std::string& dir);
    int runEvaluation();             // evaluation.cpp: operadores de gradiente
    int runPhongEvaluation();        // evaluation_phong.cpp: normais + brilho (sintético)
    int runPhongStudy(const std::string& dir);  // evaluation_phong.cpp: estudo sobre a fotografia

    // interação
    void onChar(unsigned int c);
    void onKey(int key, int action, int mods);
    void onCursor(double x, double y);
    void onMouseButton(int button, int action);
    void updateTitle();
    void printHelp() const;
    void drawKeyHelp();   // lista discreta das teclas (H), desenhada só na janela
    void printState() const;

    GLFWwindow* window_ = nullptr;
    Options opt_;
    Params p_;
    Params base_;  // parâmetros do arranque, usados pelas teclas das variantes

    int imgW_ = 0, imgH_ = 0;          // tamanho da fotografia (todas as passagens usam este tamanho)
    GLuint srcTex_ = 0;                // a fotografia, como textura
    GLuint quadVao_ = 0, quadVbo_ = 0; // o quadrado que cobre o ecrã, desenhado em todas as passagens

    // um programa GLSL por passagem e um FBO para o resultado de cada uma
    Shader preShader_, tensorShader_, blurShader_, paintShader_, heightShader_, compShader_, displayShader_;
    RenderTarget rtPre_, rtTensor_, rtTmp_, rtFlow_, rtUnder_, rtPaint_, rtHeight_, rtFinal_, rtDebug_;

    bool dirtyPaint_ = true;      // o pipeline todo tem de correr outra vez
    bool dirtyComposite_ = true;  // só a passagem da luz / tela tem de correr outra vez
    bool mouseDown_ = false;        // botão do rato carregado (arrastar a luz / a divisória)
    Overlay overlay_;               // texto por cima da janela
    bool showKeys_ = false;         // lista das teclas visível
    double lastPipelineMs_ = 0.0;   // tempo do último pipeline na GPU (ms)
};
