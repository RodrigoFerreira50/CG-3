# Impressionismo Digital: renderização não-fotorrealista ao estilo de Monet

**Aluno:** Rodrigo Ferreira · **N.º** 53584 · **PL1**

**14350 Computação Gráfica, Trabalho 3** (Supervisor: Prof. Abel Gomes).
Número de aluno 53584: último dígito **4**, logo **variante 4: iluminação Phong do impasto com espátula
(*Palette-Knife Impasto Lighting*)**. Ao contrário dos trabalhos 1 e 2 (dígito ímpar/par), o
enunciado deste trabalho atribui uma variante a cada dígito (0–9).

Aplicação C++ / **OpenGL 3.3 core** com `#version 330 core` (**GLFW, GLEW, GLM, stb_image**) que transforma uma fotografia numa
pintura impressionista ao estilo de Claude Monet. Todo o processamento é feito em *screen space*:
cada etapa é um *full-screen quad* texturado, processado por um *fragment shader* GLSL e escrito num
**Framebuffer Object (FBO)** à resolução total da imagem. O resultado final é exportado em `.png`
diretamente do FBO, à resolução original e independentemente do tamanho da janela.

A arquitetura segue o capítulo 6 do *OpenGL 4 Shading Language Cookbook*, *"Image Processing and
Screen Space Techniques"* (`chapter06/sceneedge.cpp`, `sceneblur.cpp`): FBO com textura como
*render target*, quad de ecrã inteiro, vários passes encadeados e um filtro de arestas Sobel.

![visão geral](docs/figures/overview.png)

---

## Índice
1. [Compilação e execução](#1-compilação-e-execução)
2. [Pipeline (núcleo obrigatório)](#2-pipeline-núcleo-obrigatório)
3. [**Variante 4: Phong no impasto com espátula**](#3-variante-4-iluminação-phong-do-impasto-com-espátula)
4. [**Avaliação da variante 4**](#4-avaliação-da-variante-4)
5. [Outras variantes (extra)](#5-outras-variantes-extra)
6. [Estrutura do projeto e referências](#6-estrutura-do-projeto)

---

## 1. Compilação e execução

### Executar (Windows, terminal MSYS2 UCRT64)

Abrir o terminal **MSYS2 UCRT64**: no menu Iniciar procurar "MSYS2 UCRT64", ou executar `C:\msys64\ucrt64.exe`.

Ir para a pasta do projeto (os discos do Windows ficam em `/c/`, `/d/`, …) e correr:

```bash
cd /c/Users/<utilizador>/Desktop/53584-Rodrigo-Ferreira-PL1
make run
```

Instalar as dependências (só uma vez):

```bash
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-glfw mingw-w64-ucrt-x86_64-glew mingw-w64-ucrt-x86_64-glm make
```

macOS: `brew install glfw glew glm` · Linux: `sudo apt install libglfw3-dev libglew-dev libglm-dev`
(Fedora: `sudo dnf install glfw-devel glew-devel glm-devel`) · depois `make run`.

Com CMake (em qualquer sistema; as bibliotecas que faltarem são descarregadas):

```bash
cmake -S . -B build
cmake --build build
./build/monet
```

### Makefile

O Makefile compila `src/*.cpp` para `obj/*.o` e liga tudo em `bin/monet`, como no trabalho 2.

| Comando | Efeito |
|---|---|
| `make` | compila |
| `make run` | compila e abre `images/peak.jpg` (outra imagem: `make run IMG=images/beach.jpg`) |
| `make evaluate` | testes sintéticos |
| `make figures` | volta a gerar todas as tabelas e figuras deste README |
| `make zip` | cria `53584-Rodrigo-Ferreira-PL1.zip` (com a pasta `53584-Rodrigo-Ferreira-PL1/`, sem `bin/`, `obj/` nem `build/`) |
| `make clean` | apaga o que foi compilado (`bin/`, `obj/`, `build/`) |

O contexto pedido é OpenGL 3.3 core com `GLFW_OPENGL_FORWARD_COMPAT` (necessário no macOS), e a
janela usa `glfwGetFramebufferSize` (ecrãs Retina). Funciona nas máquinas Linux do DI e no Mac.

O executável encontra sozinho a pasta do projeto (lê `shaders/` e `images/` e escreve em `output/`), por
isso também pode ser lançado de outra pasta, por exemplo `./bin/monet` ou `./build/monet`.
O título da janela é "Rodrigo Ferreira 53584 - Trabalho 3 (Monet)", seguido do estado atual.
Por omissão arranca **com a variante 4 ativa**. Use `--core` para ver só o núcleo.

| Opção | Efeito |
|---|---|
| `<imagem>` | fotografia de entrada (jpg/png/bmp/tga…) |
| `--core` | só o núcleo obrigatório, sem variante |
| `--variant N` | ativa outra variante (0–9); por omissão 4 |
| `--brush S` / `--broken X` | tamanho do pincel (px) / intensidade da cor partida [0,1] |
| `--out f.png` | renderiza sem janela e grava o PNG |
| `--gallery dir` | renderiza todas as variantes e vistas de diagnóstico |
| `--phong-study dir` | **estudo da variante 4 na fotografia** (figuras, tempos, estatísticas) |
| `--evaluate` | **benchmarks sintéticos** (normais e destaque de Phong; operadores de gradiente) |

Para regenerar todas as figuras deste relatório (precisa de Python com Pillow):

```bash
make figures
```

### Controlos interativos

| Tecla | Ação |
|---|---|
| `ESPAÇO` / `O` | **alterna fotografia original ↔ pintura** |
| `+` / `-` (↑ / ↓) | **tamanho do pincel** |
| `]` / `[` (→ / ←) | **intensidade da cor partida** |
| `S` | **grava o FBO final** em `output/monet_AAAAMMDD_HHMMSS.png` (resolução total) |
| `V` | vista: pintura → *split* original/pintura → fluxo (LIC) → arestas → pré-filtro → altura → **normais** → **termo especular** → **termo difuso** |
| `C` | grão da tela de linho: ligado / meio / desligado |
| **Variante 4** | |
| `I` | iluminação Phong ligada/desligada |
| `J` | perfil de espátula ↔ pincel de cerdas |
| arrastar o rato | move a luz (direção = azimute, distância ao centro = elevação) |
| `Y` | a luz orbita a tela (mostra os reflexos a correr pelas cristas) |
| `X` / `Z` | expoente de brilho *n* ×1.5 / ÷1.5 |
| `E` / `D` | coeficiente especular *k_s* +0.1 / −0.1 |
| `Q` | derivadas da altura: Sobel ↔ diferenças centrais |
| **Outras** | `0`–`9` presets de variante, `K G L P W F T` (ver §5), `R` recarrega shaders, `H` mostra/esconde a lista de teclas na janela, `ESC` sai |

No canto inferior esquerdo da janela aparece, muito apagado, `H · teclas`. A tecla `H` mostra a
lista de teclas nesse canto, só texto com uma sombra leve e sem painel por cima da pintura. É
desenhada apenas na janela, depois da imagem: não entra no PNG gravado com `S`.

O título da janela mostra, depois do nome, o estado (n, k_s, direção da luz…) e o tempo do pipeline.

---

## 2. Pipeline (núcleo obrigatório)

```
Foto ─► [1] prefilter.frag ─► Pre ─► [2] tensor.frag ─► Tensor ─► [3] tensor_blur.frag (H)
                                                                    └► [4] tensor_blur.frag (V + eigen) ─► Flow
Pre + Flow ─► [5] paint.frag ─► Paint (MRT: cor + altura) ─► [6a] height.frag ─► Altura (R32F)
Paint + Altura ─► [6b] composite.frag ─► Final (RGBA8) ─► PNG
                  (relevo + tela + Phong V4)  └► display.frag ─► janela
```

Todos os passes usam o mesmo `quad.vert` com `gl_Position = MVP * vec4(vertexPosition, 0, 1)`.
Nos passes para FBO `MVP` é a identidade, porque o quad já está em coordenadas de recorte [−1,1]. Na
janela, `MVP = glm::scale(...)` encolhe o quad para manter a proporção da imagem (*letterbox*). Não
há `GL_DEPTH_TEST`, porque é tudo 2D: cada passe só desenha um quad.

Texturas intermédias em `RGBA16F` (sem *banding*). O pipeline só volta a correr quando um parâmetro
muda. Mudar a luz, o brilho ou a tela volta a correr apenas o passe 6 (6a + 6b, ~2–5 ms).

O passe 6 está dividido em dois: `height.frag` (6a) calcula uma vez por píxel a altura total
(tinta + trama do linho) numa textura `R32F`, e `composite.frag` (6b) lê os 8 vizinhos dessa
textura para as normais. Antes, a trama (3 chamadas de ruído) era recalculada 8 vezes por píxel.

### Etapa 1: Campo de fluxo que segue os contornos (Sobel) · `tensor.frag`, `tensor_blur.frag`
1. Luminância `L = 0.299R + 0.587G + 0.114B`; gradiente Sobel 3×3
   `gₓ = [(tr+2mr+br) − (tl+2ml+bl)]/8` (e análogo para g_y).
2. Tensor de estrutura `(E,F,G) = (gₓ², gₓg_y, g_y²)` suavizado com uma gaussiana separável
   (σ = 2 + 0.15·pincel). Suaviza-se o **tensor** e não o gradiente porque, numa linha fina, os
   gradientes dos dois lados têm sinais opostos e anular-se-iam. Os tensores somam-se.
3. Valores próprios `λ₁,₂ = (E+G ± √((E−G)²+4F²))/2`. O vetor próprio principal **g** é a direção
   dominante do gradiente, e **t = (−g_y, gₓ)** é a tangente que as pinceladas seguem.
   A anisotropia é `A = (λ₁−λ₂)/(λ₁+λ₂)`.
4. Em zonas sem estrutura (céu) a direção é só ruído. Mistura-se com um campo de ruído suave, com
   peso dado pela confiança (`A` e `√λ₁`).

![diagnóstico](docs/figures/core_diagnostics.png)

### Etapa 2: Kuwahara anisotrópico em pinceladas · `paint.frag` (`findDab`, `kuwahara`)
* **Quantização em pinceladas**: células de lado `S` (pincel), cada uma com uma pincelada de centro
  deslocado (*jitter* `hash22(célula)`), elíptica, orientada por **t**, de contorno irregular. Cada
  píxel escolhe, nas 5×5 células vizinhas, a pincelada de maior prioridade aleatória que o cobre
  (sobreposição, ordem do pintor).
* **Quatro setores orientados e alongados**: quadrantes de uma elipse de semi-eixos `a = R(1+A)`
  em **t** e `b = R/(1+A)` em **n** (9×9 amostras). Escolhe-se a média do setor de **menor
  variância** `σ² = E[c²] − E[c]²`, o que dá pinceladas planas com arestas nítidas.

### Etapa 3: Cor partida e mistura ótica (HSV) · `brokenColor`
Desvios de matiz determinísticos por pincelada (±0.05·B) e por micropincelada (±0.03·B), reforço
pastel da saturação `s' = min(s(1+0.6B)+0.04B, 0.85)`, pretos luminosos `v' = 0.16 + 0.84v`, e as
sombras rodam para azul-violeta (Monet não usava preto).

![cor partida](docs/figures/core_broken_color.png)

### Etapa 4: Gradação atmosférica · `grade`
*Split-toning* por luminância com tintas que preservam a luminância (`tinta/luma(tinta)`): sombras
(`1−smoothstep(0,0.55,L)`) para ultramarino/violeta, luzes (`smoothstep(0.45,1,L)`) para dourado,
mais uma névoa leve.

### Etapa 5: Impasto, tela de linho e controlos · `strokeHeight`, `composite.frag`
A altura da tinta é escrita numa 2.ª *color attachment* (MRT): perfil arredondado, pontas afiladas e
**sulcos de cerdas orientados ao longo de n** (a fase varia com `v`, por isso os sulcos são paralelos
à pincelada; espaçamento ≥ 3 px para não haver *aliasing*). A **tela de linho** é um tafetá
procedural, com fios de espessura irregular (*slubs*), que só aparece onde a tinta é fina. Os
controlos de teclado e a exportação do FBO estão descritos em §1.

![tamanho do pincel](docs/figures/core_brush_size.png)

---

## 3. Variante 4: iluminação Phong do impasto com espátula

> *"Add directional Phong specular lighting computed from the height-field derivatives of the brush
> ridges."*

O núcleo já tem relevo, mas só difuso, e por isso a tinta parece mate. A variante 4 trata a pintura
como uma superfície de óleo **húmido e brilhante**, iluminada por uma luz **direcional**, e
acrescenta o modo **espátula**, cuja geometria (facetas planas e cristas vivas) é a que faz os
reflexos especulares "faiscar".

### 3.1 Campo de altura
`h(x,y) = Relief·paint(x,y) + Canvas·0.22·linen(x,y)·(1 − 0.8·smoothstep(0, 0.6, paint))`

**Perfil de espátula** (`paint.frag`, `Knife = 1`). Uma espátula não deixa sulcos de cerdas: deixa
um planalto liso com paredes abruptas, tinta espremida nas bordas e uma crista onde a lâmina sai.
Com `x = u/halfL` e `y = v/halfW` (coordenadas na pincelada):

| componente | expressão | significado físico |
|---|---|---|
| planalto | `1 − smoothstep(0.72, 1, \|y\|)` | lâmina plana, paredes verticais |
| inclinação | `(0.65 + 0.35·x·dir)(1 − 0.6y²)` | mais pressão num extremo e lâmina ligeiramente curva, o que cria uma faixa de brilho |
| rebordo | `0.32·exp(−((\|y\|−0.8)/0.11)²)` | tinta espremida pelas bordas da lâmina |
| crista final | `0.45·smoothstep(0.55,0.9,x·dir)·smoothstep(1,0.9,x·dir)` | acumulação onde a espátula levanta |
| estrias | `0.08·ridges` | marcas finas da lâmina |

### 3.2 Normais a partir das derivadas da altura
`N = normalize(−k·∂h/∂x, −k·∂h/∂y, 1)`, com `k = 2.2` px por unidade de altura (exagero do relevo).

As derivadas são calculadas com um **kernel de Sobel 3×3 aplicado ao campo de altura** (por omissão),
ou por **diferenças centrais** `(h(x+1)−h(x−1))/2` (tecla `Q`). Os dois foram comparados em §4.

### 3.3 Modelo de Phong direcional
Luz direcional `L = (cos e·cos a, cos e·sin a, sin e)` (azimute *a*, elevação *e*), observador
ortográfico à frente da tela `V = (0,0,1)`, `R = reflect(−L, N) = 2(N·L)N − L`:

```
I = C · (k_a + k_d·max(N·L, 0)) / (k_a + k_d·L_z)  +  k_s·(0.15 + 0.85g)·(R·V)^(n·g') · C_luz   (se N·L > 0)
```

No `composite.frag` os coeficientes estão organizados como nas aulas teóricas (T10) e na P05, com
`struct Material` e `struct Light`:

```glsl
struct Material { float ambient; float diffuse; float specular; float shininess; };  // k_a k_d k_s n
struct Light    { vec3 direction; vec3 color; };                                     // luz direcional
uniform Material material;
uniform Light light;
```

Diferença em relação ao Phong da T10: aí a luz é **pontual** (`lightDir = normalize(lightPos − FragPos)`)
e as normais vêm da malha (`mat3(transpose(inverse(model)))·aNormal`). Aqui a luz é **direcional** (o
mesmo `L` em todos os píxeis) e as normais vêm das **derivadas do campo de altura**, por píxel. É
*Phong shading* (iluminação por fragmento) e não *Gouraud*, porque não há vértices a interpolar: o
quad só tem 4 cantos.

* **Normalização difusa**: divide-se pelo valor numa tela plana (`N = (0,0,1)`, logo `N·L = L_z`).
  Uma zona plana mantém exatamente a cor pintada, e o relevo só acrescenta luz e sombra. A
  luminância média muda menos de 2 % (§4.3).
* **Brilho de óleo húmido** `g = smoothstep(0.05, 0.5, paint)·(0.5 + 0.5·gloss_pincelada)`: tinta
  espessa brilha mais e tem reflexo mais concentrado (`n·g'`, com `g' ∈ [0.5, 1.5]`); a tela nua
  quase não brilha.
* Coeficientes por omissão: `k_a = 0.35`, `k_d = 0.65`, `k_s = 0.6`, `n = 20`, luz quente
  `(1, 0.97, 0.9)` a azimute 135° (canto superior esquerdo) e elevação 55°. Tudo é interativo.
* O termo especular só existe com `N·L > 0` (sem reflexos em faces de costas para a luz).

![passos da variante 4](docs/figures/v4_steps.png)
![termos de Phong](docs/figures/v4_terms.png)

### 3.4 Interação
Arrastar o rato move a luz em tempo real (só o passe 6 volta a correr). `Y` faz a luz orbitar,
`X/Z` e `E/D` mudam *n* e *k_s*, `J` troca espátula ↔ cerdas, `Q` troca o operador das derivadas,
e `V` mostra separadamente as **normais**, o **termo especular** e o **termo difuso**.

---

## 4. Avaliação da variante 4

Todos os números foram obtidos com **o mesmo shader** do programa (`composite.frag`), lido de volta
da GPU. Reproduzem-se com `./bin/monet --evaluate` e `--phong-study`. Os CSV ficam em
`output/phong_evaluation.csv` e `output/phong_study/phong_study.csv`.

### 4.1 Exatidão das normais (verdade analítica)
Campo de altura sintético `h = A·sin(2πx/λ)·sin(2πy/λ)` (512×512, declive máximo `k·A·2π/λ = 0.8`),
com gradiente exato conhecido. Erro angular (°) entre a normal calculada e a analítica, com ruído
gaussiano na altura (em fração da amplitude).

| λ (px) | ruído | dif. centrais: média | p95 | **Sobel**: média | p95 |
|---|---|---|---|---|---|
| 8 | 0 | **2.38** | **2.76** | 5.70 | 6.68 |
| 8 | 5 % | **3.17** | **5.70** | 5.84 | 8.07 |
| 16 | 0 | **0.59** | **0.71** | 1.46 | 1.78 |
| 16 | 2 % | 1.80 | 3.55 | **1.78** | **3.03** |
| 16 | 5 % | 4.32 | 8.60 | **3.00** | **5.81** |
| 32 | 0 | **0.15** | **0.18** | 0.37 | 0.44 |
| 32 | 2 % | 3.40 | 6.76 | **2.12** | **4.21** |
| 32 | 5 % | 8.47 | 16.78 | **5.25** | **10.43** |

**Leitura:** em dados **limpos**, as diferenças centrais são ~2.4× mais exatas. O Sobel suaviza na
direção perpendicular (pesos 1-2-1), o que atenua detalhes de alta frequência e subestima o
declive. Com **ruído**, a situação inverte-se: o Sobel faz média de 6 amostras em vez de 2 e reduz
o erro **até 30–40 %** quando λ ≥ 16 px (estruturas com a largura de uma pincelada). Em
λ = 8 a atenuação continua a dominar. A altura real da pintura é "ruidosa" (estrias, tela, fronteiras entre
pinceladas), e por isso o Sobel é o operador por omissão. A §4.3 confirma-o na fotografia.

### 4.2 Posição do reflexo especular (validação do modelo de Phong)
Cúpula hemisférica `k·h = √(R²−r²)` (R = 120 px). Numa esfera `N = (x, y, k·h)/R`. O máximo de
Phong (`R·V = 1`) ocorre onde `N = H = normalize(L+V)`, ou seja em **`(x,y) = R·(H_x, H_y)`**.
Mediu-se o centróide do reflexo (n = 400) para 9 direções de luz.

| azimute | elevação | posição analítica | dif. centrais (erro px) | Sobel (erro px) |
|---|---|---|---|---|
| 0° | 30° | (60.00, 0.00) | 0.09 | 0.09 |
| 0° | 70° | (20.84, 0.00) | 0.09 | 0.09 |
| 135° | 30° | (−42.43, 42.43) | 0.04 | 3.65 |
| 135° | 50° | (−29.02, 29.02) | 0.03 | 2.22 |
| 135° | 70° | (−14.73, 14.73) | 0.09 | 0.09 |
| 250° | 30° | (−20.52, −56.38) | 0.09 | 0.09 |
| 250° | 50° | (−14.04, −38.57) | 0.06 | 0.06 |

(tabela completa no CSV)

**Leitura:** o reflexo cai onde a teoria prevê, com erro **< 0.12 px** (o modelo de Phong e a
convenção de eixos estão corretos). O Sobel desvia até 3.6 px **nas diagonais** de uma superfície
muito curva. O erro de truncatura do Sobel inclui um termo `¼·∂³h/∂x∂y²`, que só é significativo
com terceiras derivadas grandes (cúpula de declive forte). Numa pintura as superfícies são planaltos
e cristas, e este efeito não se nota.

### 4.3 Estudo na fotografia (1600×1600, `images/peak.jpg`)
*Contraste local* = RMS do Laplaciano da luminância (quanto relevo se percebe); *clip* = % de
píxeis saturados; *spec* = % de píxeis com termo especular > 0.05.

| configuração | lum. média | contraste local | clip % | spec % |
|---|---|---|---|---|
| a) sem relevo | 0.609 | 0.061 | 0.17 | 0 |
| b) núcleo: relevo difuso | 0.599 | 0.079 | 0.39 | 0 |
| c) Phong + cerdas | 0.617 | 0.218 | 4.46 | 13.8 |
| **d) Phong + espátula (V4)** | **0.611** | **0.185** | **2.89** | **9.2** |
| d) com normais por dif. centrais | 0.608 | 0.239 | 3.03 | 9.5 |
| luz rasante, elevação 20° | 0.598 | 0.194 | 4.32 | 0.6 |
| elevação 45° | 0.601 | 0.165 | 2.22 | 3.6 |
| elevação 70° | 0.668 | 0.260 | 10.39 | 46.7 |
| n = 8 | 0.658 | 0.238 | 8.72 | 46.1 |
| n = 80 | 0.597 | 0.132 | 1.01 | 1.4 |

* **O Phong triplica o relevo percebido** (contraste local 0.061 → 0.185) e mantém a luminância
  média (0.609 → 0.611, +0.3 %), graças à normalização difusa. A pintura ganha volume sem mudar de
  tons.
* **Espátula vs cerdas:** a espátula tem menos micro-contraste (facetas planas em vez de sulcos)
  e menos saturação (2.9 % vs 4.5 %), com reflexos concentrados nas cristas e rebordos. É
  exatamente o aspeto de faca de pintor.
* **Elevação da luz:** luz rasante (20°) realça a textura mas quase não produz reflexos (0.6 %).
  A 70° a luz fica quase atrás do observador e as facetas planas refletem diretamente para ele:
  46.7 % de brilho e 10 % de saturação (encandeamento). 55° é o compromisso escolhido.
* **Expoente n:** n = 8 dá um lobo largo, que espalha brilho por quase metade da imagem (aspeto
  de plástico). n = 80 dá reflexos de verniz quase pontuais. Com n = 20 o brilho fica em ~9 % dos
  píxeis, nas cristas.
* **Estabilidade das normais na pintura real:** ângulo médio entre normais vizinhas
  **9.29° (dif. centrais) vs 6.73° (Sobel)**, 28 % menos cintilação. É isto que justifica o Sobel
  por omissão (§4.1). As diferenças centrais também aumentam o micro-contraste (0.239), sobretudo
  por ruído.
* **Custo na GPU** (Apple M3, 1600×1600, melhor de 3 lotes, passes 6a + 6b): **1.7 ms sem
  Phong → 3.9 ms com Phong + Sobel** (3.7 ms com diferenças centrais). Com a altura já numa
  textura, ler 9 ou 5 vizinhos custa quase o mesmo; na versão anterior, que recalculava a trama
  em cada vizinho, eram 3.8 → 9.6 ms (6.8 ms com diferenças centrais). Os tempos variam ±1–2 ms
  entre execuções. Mover a luz só volta a correr este passe, por isso a interação é em tempo
  real. O pipeline completo demora ~60–90 ms.

| direção da luz (azimute) |
|---|
| ![azimute](docs/figures/v4_light_azimuth.png) |

| elevação | expoente de brilho n |
|---|---|
| ![elevação](docs/figures/v4_light_elevation.png) | ![brilho](docs/figures/v4_shininess.png) |

![operador das normais](docs/figures/v4_normal_operator.png)

### 4.4 Limitações
* É um modelo **local**: não há sombras projetadas entre pinceladas nem oclusão ambiente. Uma
  crista alta não sombreia a vizinha. Um *horizon mapping* ou *ray-marching* curto no campo de
  altura resolveria isto, com custo maior.
* O Phong clássico não conserva energia. Com n baixo e luz alta há saturação (ver o estudo).
  Blinn-Phong ou um modelo com Fresnel seria mais físico.
* O exagero `k` é estético e não uma medida real de espessura da tinta.

---

## 5. Outras variantes (extra)

Foram também implementadas as restantes nove variantes, para comparação. Todas se podem ligar ao
mesmo tempo que a variante 4.

| # | Variante | Implementação | Tecla |
|---|---|---|---|
| 0 | Kuwahara isotrópico vs anisotrópico | setores quadrados alinhados aos eixos + pinceladas redondas vs setores elípticos alinhados com o tensor | `K` |
| 1 | Scharr | pesos (3,10,3)/32 | `G` |
| 2 | Camadas | passe grosso (pincel ×2.4) para o FBO `Under`; pinceladas finas só onde `√λ₁` é alto | `L` |
| 3 | Pontilhismo | duas grelhas de pontos com *jitter* sobre fundo claro, divisão de matiz em HSV | `P` |
| 5 | Água (Giverny) | ondulação sinusoidal horizontal com perspetiva + *blur* vertical em riscas + pinceladas horizontais | `W` `A` `N/M` |
| 6 | Bilateral | 7×7, σ_s = 2.5, σ_r = 0.1 | `F` |
| 7 | Prewitt | pesos (1,1,1)/6 | `G` |
| 8 | Hora do dia | presets Alvorada / Meio-dia / Pôr do sol | `T` |
| 9 | Mediana 3×3 | rede min/max de McGuire, por canal | `F` |

![todas as variantes](docs/figures/all_variants.png)

**Operadores de gradiente** (`--evaluate`, anéis concêntricos 512×512, erro de orientação em °):
o Scharr é o mais exato (0.16° vs Sobel 0.87° vs Prewitt 1.85° em λ = 6 sem ruído). Depois da
suavização do tensor, o erro com ruído desce 6–8×. Ver `output/gradient_evaluation.csv`.

---

## 6. Estrutura do projeto

```
Makefile                           src/*.cpp -> obj/*.o -> bin/monet (Windows MSYS2, macOS e Linux)
CMakeLists.txt                     alternativa com CMake (descarrega as bibliotecas em falta)
src/      main.cpp                 argumentos, pasta do projeto
          app.{h,cpp}              janela, FBOs, passes, teclado/rato, PNG
          render_target.{h,cpp}    FBO com MRT
          overlay.{h,cpp}          lista de teclas discreta na janela (tecla H)
          shader.{h,cpp}           compilação GLSL com #include
          evaluation.cpp           benchmark dos operadores de gradiente
          evaluation_phong.cpp     avaliação da variante 4
          stb_impl.cpp             stb_image / stb_image_write
shaders/  quad.vert common.glsl prefilter.frag tensor.frag tensor_blur.frag
          paint.frag height.frag composite.frag (Phong, V4) display.frag
          overlay.vert overlay.frag (texto da lista de teclas)
assets/   font.png                 atlas da fonte DejaVu Sans Mono (licença Bitstream Vera)
tools/    make_figures.py          figuras do relatório (Pillow)
          make_font.py             gera assets/font.png
docs/figures/                      figuras do relatório
external/stb/                      stb_image.h, stb_image_write.h (repositório do Cookbook)
images/   fotografias de teste
output/   PNG, galerias, CSV e logs das avaliações
```

## Referências
1. D. Wolff, *OpenGL 4 Shading Language Cookbook*, 3.ª ed., cap. 6.
   https://github.com/PacktPublishing/OpenGL-4-Shading-Language-Cookbook-Third-Edition
2. J. E. Kyprianidis, H. Kang, J. Döllner, "Image and Video Abstraction by Anisotropic Kuwahara
   Filtering", *Computer Graphics Forum* 28(7):1955–1963, 2009.
3. B. T. Phong, "Illumination for computer generated pictures", *Communications of the ACM*
   18(6):311–317, 1975.
4. J. F. Blinn, "Simulation of wrinkled surfaces" (*bump mapping*), SIGGRAPH 1978.
5. Impasto. https://en.wikipedia.org/wiki/Impasto
6. C. Tomasi, R. Manduchi, "Bilateral filtering for gray and color images", ICCV 1998.
7. M. McGuire, "A fast, small-radius GPU median filter", *ShaderX6*, 2008.
8. B. Cabral, L. Leedom, "Imaging vector fields using line integral convolution", SIGGRAPH 1993.
9. A. Hertzmann, "Painterly rendering with curved brush strokes of multiple sizes", SIGGRAPH 1998.
10. D. Shreiner et al., *OpenGL Programming Guide*, 8.ª ed., Addison-Wesley, 2013.
