#version 460

#extension GL_EXT_buffer_reference : require
#extension GL_EXT_scalar_block_layout : require
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require
#extension GL_EXT_debug_printf : enable

layout(push_constant, scalar) uniform FrameConstants {
    uint64_t vertexBufferAddress;
    uint64_t materialBufferAddress;
    uint64_t lightsBufferAddress;
    uint64_t renderItemBufferAddress;
    uint     lightsCount;
} frameConsts;

struct Light {
    vec3 position;
    vec3 color;
};

struct Vertex {
    vec3 position;
    vec3 color;
    vec3 normal;
    vec2 uv;
    vec4 tangent;
};

layout(buffer_reference, scalar) readonly buffer VertexPtr {
    Vertex vertices[];
};

struct GPUMaterial {
    vec4 baseColor;
    uint colorTextureIndex;
    uint metRoughTexIndex;
    float metallicFactor;
    float roughnessFactor;
    uint normalTexIndex;
    uint emissiveTexIndex;
    float emissiveFactor;
    uint aoTexIndex;
};

layout(buffer_reference, scalar) readonly buffer MaterialPtr {
    GPUMaterial materials[];
};

struct RenderItem {
    mat4x4 wvp;
    mat4x4 worldMatrix;
    uint materialIndex;
};

layout(buffer_reference, scalar) readonly buffer RenderItemPtr {
    RenderItem renderItems[];
};


// layout (location = 0) out vec3 outColor;
// layout (location = 4) out flat vec4 outMaterialBaseColor;

layout (location = 0) out vec3 outNormal;
layout (location = 1) out vec2 outUV;
layout (location = 2) out vec4 outTangent;
layout (location = 3) out flat uint64_t materialPtr;
layout (location = 4) out flat uint outMaterialIndex;
layout (location = 5) out vec3 outWorldPosition;
layout (location = 6) out flat uint64_t outLightsPtr;
layout (location = 7) out flat uint64_t outLightsCount;

void main() {
    VertexPtr vBuffer = VertexPtr(frameConsts.vertexBufferAddress);
    Vertex v = vBuffer.vertices[gl_VertexIndex];

    RenderItemPtr riBuffer = RenderItemPtr(frameConsts.renderItemBufferAddress);
    RenderItem ri = riBuffer.renderItems[gl_InstanceIndex];

    MaterialPtr matBuff = MaterialPtr(frameConsts.materialBufferAddress);
    GPUMaterial material = matBuff.materials[ri.materialIndex];
    

    vec4 worldPos = ri.worldMatrix * vec4(v.position, 1.0);
    outWorldPosition = worldPos.xyz;
    

    gl_Position = ri.wvp * vec4(v.position, 1.0);

    // outColor = v.color;
    // outNormal = mat3x3(transpose(inverse(ri.worldMatrix))) * v.normal; 
    mat3 normalMatrix = transpose(inverse(mat3(ri.worldMatrix)));

    outNormal = normalize(normalMatrix * v.normal);
    outTangent.xyz = normalize(normalMatrix * v.tangent.xyz);
    outTangent.w = v.tangent.w;

    // debugPrintfEXT("Tangent: %f . %f . %f", v.tangent.x, v.tangent.y, v.tangent.z);


    outUV = v.uv;
    // outTextureIndex = material.colorTextureIndex;
    // outMaterialBaseColor = material.baseColor;

    materialPtr = uint64_t(matBuff);
    outMaterialIndex = ri.materialIndex;
    outLightsPtr = frameConsts.lightsBufferAddress;
    outLightsCount = frameConsts.lightsCount;
}
