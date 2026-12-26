#version 330 core
in vec3 ViewNormal;
out vec4 FragColor;
void main()
{
    FragColor = vec4(normalize(ViewNormal) * 0.5 + 0.5, 1.0);
}
