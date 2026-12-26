#version 330 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNormal;
layout(location=2) in vec2 aTexCoords;
layout(location=5) in ivec4 boneIds;
layout(location=6) in vec4 weights;
layout(location=7) in vec4 aColor;
layout(location=8) in int rigidBoneId;
uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;
uniform mat4 rigidTransform;
uniform bool useRigidParts;
uniform bool useDualQuaternionSkinning;
uniform samplerBuffer boneMatrixBuffer;
uniform int boneMatrixCount;
mat4 boneMatrix(int id)
{
    int first = id * 4;
    return mat4(texelFetch(boneMatrixBuffer, first),
                texelFetch(boneMatrixBuffer, first + 1),
                texelFetch(boneMatrixBuffer, first + 2),
                texelFetch(boneMatrixBuffer, first + 3));
}
out vec2 TexCoords;
out vec4 VertexColor;
out vec3 ViewNormal;
out vec3 ViewPosition;
vec4 qmul(vec4 a, vec4 b)
{
    return vec4(a.w*b.xyz + b.w*a.xyz + cross(a.xyz,b.xyz),
                a.w*b.w - dot(a.xyz,b.xyz));
}
vec4 rotationQuat(mat3 m)
{
    float t = m[0][0]+m[1][1]+m[2][2];
    vec4 q;
    if(t > 0.0) {
        float s = sqrt(t+1.0)*2.0;
        q = vec4((m[1][2]-m[2][1])/s, (m[2][0]-m[0][2])/s,
                 (m[0][1]-m[1][0])/s, 0.25*s);
    } else if(m[0][0] > m[1][1] && m[0][0] > m[2][2]) {
        float s = sqrt(max(0.000001,1.0+m[0][0]-m[1][1]-m[2][2]))*2.0;
        q = vec4(0.25*s, (m[1][0]+m[0][1])/s, (m[2][0]+m[0][2])/s, (m[1][2]-m[2][1])/s);
    } else if(m[1][1] > m[2][2]) {
        float s = sqrt(max(0.000001,1.0+m[1][1]-m[0][0]-m[2][2]))*2.0;
        q = vec4((m[1][0]+m[0][1])/s, 0.25*s, (m[2][1]+m[1][2])/s, (m[2][0]-m[0][2])/s);
    } else {
        float s = sqrt(max(0.000001,1.0+m[2][2]-m[0][0]-m[1][1]))*2.0;
        q = vec4((m[2][0]+m[0][2])/s, (m[2][1]+m[1][2])/s, 0.25*s, (m[0][1]-m[1][0])/s);
    }
    return normalize(q);
}
vec3 qrotate(vec4 q, vec3 p)
{
    return p + 2.0*cross(q.xyz, cross(q.xyz,p)+q.w*p);
}
void main()
{
    mat4 skin = mat4(0.0);
    float totalWeight = 0.0;
    vec4 realPart = vec4(0.0), dualPart = vec4(0.0), reference = vec4(0.0);
    bool rigidOnly = true;
    if(useRigidParts && rigidBoneId >= 0 && rigidBoneId < boneMatrixCount)
    {
        skin = boneMatrix(rigidBoneId);
        totalWeight = 1.0;
    }
    else for(int i=0; i<4; ++i)
    {
        if(boneIds[i] < 0 || boneIds[i] >= boneMatrixCount || weights[i] <= 0.0) continue;
        mat4 bone = boneMatrix(boneIds[i]);
        skin += bone * weights[i];
        if(useDualQuaternionSkinning) {
            mat3 r = mat3(bone);
            mat3 metric = transpose(r)*r;
            if(abs(determinant(r)-1.0)>0.01 ||
               length(metric[0]-vec3(1,0,0))+length(metric[1]-vec3(0,1,0))+length(metric[2]-vec3(0,0,1))>0.02)
                rigidOnly = false;
            if(rigidOnly) {
                vec4 q = rotationQuat(r);
                vec4 d = 0.5*qmul(vec4(bone[3].xyz,0.0),q);
                if(totalWeight == 0.0) reference = q;
                float signQ = dot(reference,q)<0.0 ? -1.0 : 1.0;
                realPart += weights[i]*signQ*q;
                dualPart += weights[i]*signQ*d;
            }
        }
        totalWeight += weights[i];
    }
    if(totalWeight > 0.00001) skin /= totalWeight;
    else skin = rigidTransform;
    mat4 mv = view * model * skin;
    vec4 pos;
    vec3 normal;
    if(useDualQuaternionSkinning && !useRigidParts && rigidOnly && totalWeight>0.00001 && length(realPart)>0.00001) {
        float n = length(realPart);
        vec4 q = realPart/n, d = dualPart/n;
        d -= q*dot(q,d);
        vec3 translation = 2.0*qmul(d,vec4(-q.xyz,q.w)).xyz;
        pos = view*model*vec4(qrotate(q,aPos)+translation,1.0);
        mv = view*model;
        normal = qrotate(q,aNormal);
    } else {
        pos = mv*vec4(aPos,1.0);
        normal = aNormal;
    }
    ViewPosition = pos.xyz;
    mat3 normalMatrix = mat3(mv);
    if(abs(determinant(normalMatrix)) > 0.000001)
        normalMatrix = transpose(inverse(normalMatrix));
    ViewNormal = normalMatrix * normal;
    TexCoords = aTexCoords;
    VertexColor = aColor;
    gl_Position = projection * pos;
}
