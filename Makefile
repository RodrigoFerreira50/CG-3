# Makefile do pintor ao estilo de Monet: compila src/*.cpp para obj/*.o e liga tudo em bin/monet.
# Comandos: make (compilar), make run (compilar e executar), make clean (apagar o que foi compilado).
# Dependências: Windows (MSYS2 UCRT64) pacman -S mingw-w64-ucrt-x86_64-{gcc,glfw,glew,glm} make
#               macOS brew install glfw glew glm
#               Linux sudo apt install libglfw3-dev libglew-dev libglm-dev (Fedora: glfw-devel glew-devel glm-devel)
SHELL = /bin/sh
CXX := g++ -std=c++17
CXXFLAGS := -O2 -Wall -MMD
SRC_DIR := src
OBJ_DIR := obj
BIN_DIR := bin
# headers do projeto e das bibliotecas stb (ler e gravar imagens)
INC := -I$(SRC_DIR) -Iexternal/stb

EXE := $(BIN_DIR)/monet
SRC := $(wildcard $(SRC_DIR)/*.cpp)
OBJ := $(SRC:$(SRC_DIR)/%.cpp=$(OBJ_DIR)/%.o)
# imagem do make run (outra: make run IMG=images/beach.jpg)
IMG := images/peak.jpg

# ver o sistema operativo (Windows com MSYS2, macOS ou Linux) para escolher as bibliotecas a ligar
UNAME := $(shell uname -s)
ifeq ($(OS),Windows_NT)
	EXE := $(BIN_DIR)/monet.exe
	LDLIBS := -lglfw3 -lglew32 -lopengl32
else ifeq ($(UNAME),Darwin)
	BREW := $(shell brew --prefix 2>/dev/null || echo /opt/homebrew)
	CXXFLAGS += -I$(BREW)/include -DGL_SILENCE_DEPRECATION
	LDLIBS := -L$(BREW)/lib -lglfw -lGLEW -framework OpenGL
else
	LDLIBS := -lm -lGL -lGLEW -lglfw
endif

# entrega: make zip -> 53584-Rodrigo-Ferreira-PL1.zip, com a pasta 53584-Rodrigo-Ferreira-PL1/ lá dentro
NUM  := 53584
NOME := Rodrigo-Ferreira
PL   := 1
ENTREGA := $(NUM)-$(NOME)-PL$(PL)

# alvos: all (compilar), run (compilar e executar), evaluate (testes), figures (figuras do README),
# zip (entrega) e clean
.PHONY: all run evaluate figures zip clean

all: $(EXE)

run: $(EXE)
	./$(EXE) $(IMG)

evaluate: $(EXE)
	./$(EXE) --evaluate

# volta a gerar todas as imagens e tabelas do README (precisa de Python com Pillow)
figures: $(EXE)
	./$(EXE) --evaluate > output/evaluation_log.txt
	./$(EXE) $(IMG) --phong-study output/phong_study > output/phong_study_log.txt
	./$(EXE) $(IMG) --gallery output/gallery > /dev/null
	python3 tools/make_figures.py $(IMG)

$(EXE): $(OBJ) | $(BIN_DIR)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.cpp | $(OBJ_DIR)
	$(CXX) $(CXXFLAGS) $(INC) -c $< -o $@

$(BIN_DIR) $(OBJ_DIR):
	mkdir -p $@

# o zip leva o código, os shaders, as imagens, as figuras e os resultados dos testes; não leva o que é
# compilado (bin/, obj/, build/)
zip:
	rm -rf $(ENTREGA) $(ENTREGA).zip
	mkdir -p $(ENTREGA)/output
	cp -R Makefile CMakeLists.txt README.md src shaders assets external images tools docs $(ENTREGA)/
	cp output/*.csv output/*.txt $(ENTREGA)/output/
	zip -rq $(ENTREGA).zip $(ENTREGA) -x '*.DS_Store' '*__pycache__*'
	rm -rf $(ENTREGA)
	@echo "Criado $(ENTREGA).zip"

clean:
	@$(RM) -rv $(BIN_DIR) $(OBJ_DIR) build

# dependências dos .h geradas pelo compilador (-MMD)
-include $(OBJ:.o=.d)
