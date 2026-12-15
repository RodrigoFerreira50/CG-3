#version 330 core
// A imagem da fonte diz quanto da letra cobre o píxel (canal vermelho); isso multiplica a transparência
// da cor do texto.
in vec2 UV;
in vec4 Color;
layout(location = 0) out vec4 FragColor;

uniform sampler2D Font;  // imagem da fonte (GL_R8)

void main() {
    FragColor = vec4(Color.rgb, Color.a * texture(Font, UV).r);
}
