// =====================================================================================================
// Computação Gráfica, trabalho 3: Digital Impressionism, pintura ao estilo de Monet (NPR)
// Aluno: Rodrigo Ferreira, n.º 53584 (variante 4: impasto à espátula com Phong)
//
// O programa lê uma fotografia e transforma-a numa pintura impressionista. Usa OpenGL 3.3 core (VAO/VBO,
// FBOs e shaders), GLEW, GLFW, GLM e stb_image. Este ficheiro só lê as opções da linha de comandos e
// arranca a aplicação (MonetApp, em app.cpp).
//
// uso: monet <imagem> [opções]
//   --variant N        liga a variante do dígito N do número de aluno (0..9)
//                      por omissão: 4 (aluno 53584, impasto à espátula com Phong)
//   --core             só o pipeline base, sem variante
//   --brush S          tamanho do pincel (das pinceladas) em píxeis
//   --broken X         intensidade da cor partida, entre 0 e 1
//   --waterline Y      altura da linha de água (fração a contar de baixo, variante 5)
//   --out f.png        pinta uma vez (sem janela) e grava o PNG
//   --gallery pasta    pinta todas as variantes / definições para a pasta (sem janela)
//   --evaluate         testes sintéticos: operadores de gradiente, normais e brilho de Phong
//   --phong-study dir  estudo da variante 4 sobre a fotografia (figuras, tempos, estatísticas)
// =====================================================================================================

#include "app.h"  // MonetApp: janela, pipeline de shaders e teclado

// bibliotecas padrão do C++
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>

namespace fs = std::filesystem;

//--------------------------------------------------------------------------------
// Escreve no terminal como se usa o programa.
static void usage(const char* argv0) {
    std::cout << "usage: " << argv0
              << " <image> [--variant N] [--brush S] [--broken X] [--waterline Y] [--out file.png]"
                 " [--gallery dir] [--phong-study dir] [--core]\n"
              << "       " << argv0 << " --evaluate\n";
}

//--------------------------------------------------------------------------------
// Lê as opções, cria a aplicação e corre-a (com janela, ou o trabalho sem janela pedido nas opções).
int main(int argc, char** argv) {
    Options opt;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        // valor da opção seguinte (ex.: o N de --variant N); sem valor, o programa termina
        auto next = [&](const char* what) -> const char* {
            if (i + 1 >= argc) {
                std::cerr << "missing value for " << what << std::endl;
                std::exit(2);
            }
            return argv[++i];
        };
        if (a == "--variant") opt.variant = std::atoi(next("--variant"));
        else if (a == "--brush") { opt.params.brush = float(std::atof(next("--brush"))); opt.brushSet = true; }
        else if (a == "--broken") opt.params.broken = float(std::atof(next("--broken")));
        else if (a == "--waterline") opt.params.waterLine = float(std::atof(next("--waterline")));
        else if (a == "--out") opt.out = next("--out");
        else if (a == "--gallery") opt.gallery = next("--gallery");
        else if (a == "--evaluate") opt.evaluate = true;
        else if (a == "--phong-study") opt.phongStudy = next("--phong-study");
        else if (a == "--core") opt.variant = -1;
        else if (a == "-h" || a == "--help") { usage(argv[0]); return 0; }
        else if (!a.empty() && a[0] == '-') { std::cerr << "unknown option " << a << std::endl; usage(argv[0]); return 2; }
        else opt.image = a;  // o que não começa por '-' é a imagem
    }
    // os ficheiros dados na linha de comandos ficam com o caminho completo, porque a seguir a pasta atual
    // pode mudar
    for (std::string* f : {&opt.image, &opt.out, &opt.gallery, &opt.phongStudy})
        if (!f->empty()) *f = fs::absolute(*f).string();

    // se o programa não correr na pasta do projeto (por exemplo a partir de bin/, build/ ou build/Release/),
    // sobe a partir da pasta do executável até encontrar a pasta com os shaders e as imagens
    for (auto dir = fs::absolute(argv[0]).parent_path(); !fs::exists("shaders/paint.frag") && dir.has_relative_path();
         dir = dir.parent_path())
        if (fs::exists(dir / "shaders/paint.frag")) fs::current_path(dir);

    if (opt.image.empty() && !opt.evaluate) opt.image = "images/peak.jpg";  // imagem por omissão

    MonetApp app;
    if (!app.init(opt)) return 1;
    return app.run();
}
