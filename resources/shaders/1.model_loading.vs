#version 330 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNormal;
layout(location=2) in vec2 aTexCoords;
layout(location=7) in vec4 aColor;
uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;
out vec2 TexCoords;
out vec4 VertexColor;
out vec3 ViewNormal;
out vec3 ViewPosition;
void main()
{
    mat4 mv = view * model;
    vec4 pos = mv * vec4(aPos, 1.0);
    ViewPosition = pos.xyz;
    ViewNormal = transpose(inverse(mat3(mv))) * aNormal;
    TexCoords = aTexCoords;
    VertexColor = aColor;
    gl_Position = projection * pos;
}
