#version 330 core
out vec4 FragColor;
in vec2 TexCoords;
in vec4 VertexColor;
in vec3 ViewNormal;
in vec3 ViewPosition;
uniform sampler2D texture_diffuse1;
uniform bool hasDiffuseTexture;
uniform vec4 materialDiffuse;
uniform vec3 materialSpecular;
uniform vec3 materialEmission;
uniform float materialShininess;
uniform sampler2D texture_mask1;
uniform bool hasMaterialMask;
uniform vec3 materialMaskColor;
void main()
{
    vec4 texel = hasDiffuseTexture ? texture(texture_diffuse1, TexCoords) : vec4(1.0);
    vec4 color = texel * materialDiffuse * VertexColor;
    if(hasMaterialMask)
    {
        vec3 mask = pow(texture(texture_mask1, TexCoords).rgb, vec3(2.2));
        float factor = dot(mask, vec3(0.2126, 0.7152, 0.0722));
        color.rgb = mix(color.rgb, materialMaskColor * VertexColor.rgb, factor);
    }
    if(color.a <= 0.01) discard;
    vec3 n = normalize(ViewNormal);
    if(!gl_FrontFacing) n = -n;
    vec3 light = normalize(vec3(0.45, 0.8, 1.0));
    vec3 eye = normalize(-ViewPosition);
    vec3 halfway = normalize(light + eye);
    float diffuse = max(dot(n, light), 0.0);
    float specular = diffuse > 0.0 ? pow(max(dot(n, halfway), 0.0), max(materialShininess, 1.0)) : 0.0;
    vec3 lit = color.rgb * (0.40 + 0.60 * diffuse) + materialSpecular * specular + materialEmission;
    FragColor = vec4(lit, color.a);
}
