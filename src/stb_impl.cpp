// As bibliotecas stb vêm só em ficheiros .h: o código delas é compilado uma única vez, aqui.
// stb_image lê JPG/PNG; stb_image_write grava os PNG.
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
