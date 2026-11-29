#version 460

#extension GL_EXT_buffer_reference : require
#extension GL_EXT_scalar_block_layout : require
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_debug_printf : enable


struct GPUMaterial {
    vec4 baseColor;
    uint textureIndex;
    uint metRoughTexIndex;
    float metallicFactor;
    float roughnessFactor;
};

layout(buffer_reference, scalar) readonly buffer MaterialPtr {
    GPUMaterial materials[];
};

layout(location = 0) in vec3 inColor;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;
layout(location = 3) in flat uint inTextureIndex;
layout(location = 4) in flat vec4 inMaterialBaseColor;

layout(location = 5) in flat uint64_t vMaterialPtr;
layout(location = 6 ) in flat uint vMaterialIndex;
layout(location = 7) in vec3 vWorldPos;

layout(location = 0) out vec4 fragColor;

layout(set = 0, binding = 0) uniform sampler2D textures[];
// layout(set = 0, binding = 1) uniform Camera {
//     mat4 viewProj;
//     vec3 cameraPos;
// } camera;

layout(set = 1, binding = 0) uniform CameraUniform {
    vec3 cameraPos;
} uCamera;

const float PI = 3.14159265359;

float distributionGGX(vec3 N, vec3 H, float roughness) {
    float a  = roughness * roughness;
    float a2 = a * a;
    float NdotH  = max(dot(N, H), 0.0);
    float NdotH2 = NdotH * NdotH;

    float denom = (NdotH2 * (a2 - 1.0) + 1.0);
    return a2 / (PI * denom * denom);
}

float geometrySchlickGGX(float NdotV, float roughness) {
    float r = roughness + 1.0;
    float k = (r * r) / 8.0; // Direct lighting k
    return NdotV / (NdotV * (1.0 - k) + k);
}

float geometrySmith(vec3 N, vec3 V, vec3 L, float roughness) {
    float NdotV = max(dot(N, V), 0.0);
    float NdotL = max(dot(N, L), 0.0);
    return geometrySchlickGGX(NdotV, roughness) * geometrySchlickGGX(NdotL, roughness);
}

vec3 fresnelSchlick(float cosTheta, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

vec3 srgbToLinear(vec3 c) {
    return pow(c, vec3(2.2));
}

void resolveMaterial(GPUMaterial mat, vec2 uv, out vec3 albedo, out float alpha, inout float metallic, inout float roughness) {
    // 1. Base color & alpha from texture (if index is valid) and material baseColor
    vec4 baseSample = vec4(1.0);
    if (mat.textureIndex >= 0) {
        baseSample = texture(textures[nonuniformEXT(mat.textureIndex)], uv);
        baseSample.rgb = srgbToLinear(baseSample.rgb);
    }

    vec4 baseColor = mat.baseColor * baseSample;
    albedo = baseColor.rgb;
    alpha  = baseColor.a;

    // 2. Metallic and roughness from packed texture (G = roughness, B = metallic)
    //    If you already apply metRoughTex before calling resolveMaterial,
    //    only multiply by mat.metallicFactor / mat.roughnessFactor here if not yet applied.
    if (mat.metRoughTexIndex >= 0) {
        vec4 mrSample = texture(textures[nonuniformEXT(mat.metRoughTexIndex)], uv);
        roughness = mat.roughnessFactor * mrSample.g;
        metallic  = mat.metallicFactor  * mrSample.b;
    } else {
        roughness = mat.roughnessFactor;
        metallic  = mat.metallicFactor;
    }

    metallic  = clamp(metallic, 0.0, 1.0);
    roughness = clamp(roughness, 0.04, 1.0);
}

vec3 evalDirectPBR(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedo, float metallic, float roughness) {
    vec3 H = normalize(V + L);

    // Base reflectivity: 0.04 for dielectrics, albedo for metals
    vec3 F0 = mix(vec3(0.04), albedo, metallic);

    float NDF = distributionGGX(N, H, roughness);
    float G   = geometrySmith(N, V, L, roughness);
    vec3  F   = fresnelSchlick(max(dot(H, V), 0.0), F0);

    vec3 numerator    = NDF * G * F;
    float denominator = 4.0 * max(dot(N, V), 0.0) * max(dot(N, L), 0.0) + 0.0001;
    vec3 specular     = numerator / denominator;

    // Energy conservation: specular + diffuse cannot exceed incoming light
    vec3 kS = F;
    vec3 kD = (vec3(1.0) - kS) * (1.0 - metallic);

    float NdotL = max(dot(N, L), 0.0);
    return (kD * albedo / PI + specular) * radiance * NdotL;
}


void main() {
    MaterialPtr matBuff = MaterialPtr(vMaterialPtr);
    GPUMaterial mat = matBuff.materials[vMaterialIndex];
    // debugPrintfEXT("My float is %f and texture is: %f", uCamera.cameraPos.x, uCamera.cameraPos.y);
    
    vec3 nNormal = normalize(inNormal);
    // vec3 lightDirection = normalize(vec3(0, -1, -1));
    // float d = max(dot(nNormal, -lightDirection), 0);
    // vec4 texColor = texture(textures[inTextureIndex], inUV);
    // // vec4 texColor = (mat.textureIndex >= 0)
    // //     ? texture(textures[mat.textureIndex], inUV)
    // //     : vec4(1.0);

    // // two-tone ambient light
	// vec3 skyColor = vec3(0.15, 0.18, 0.25);
	// vec3 groundColor = vec3(0.05, 0.03, 0.02);
	// float t = nNormal.y * 0.5 + 0.5;
	// vec3 hemiAmbient = mix(groundColor, skyColor, t);

    // vec3 finalColor = texColor.rgb;
	// vec3 litColor = finalColor * d + finalColor * hemiAmbient;
	// fragColor = vec4(litColor, texColor.a);



    // pbr
    float roughness = mat.roughnessFactor;
    float metallic = mat.metallicFactor;
    vec3 lightColor = vec3(1,1,1);
    vec3 lightPos = vec3(2,2,2);

    vec4 metRoughTex = texture(textures[mat.metRoughTexIndex], inUV);
    roughness *= metRoughTex.g;
    metallic *= metRoughTex.b;

    metallic  = clamp(metallic, 0.0, 1.0);
    roughness = clamp(roughness, 0.04, 1.0);

    vec3 albedo;
    float alpha;
    resolveMaterial(mat, inUV, albedo, alpha, metallic, roughness);

    // Optional alpha mask / blend handling
    // if (alpha < uAlphaCutoff) discard;

    vec3 N = normalize(nNormal);
    vec3 V = normalize(uCamera.cameraPos - vWorldPos);
    vec3 L = normalize(lightPos - vWorldPos);

    vec3 Lo = evalDirectPBR(N, V, L, lightColor, albedo, metallic, roughness);
    vec3 ambient = vec3(0.03) * albedo; // Placeholder until IBL / ambient is added

    fragColor = vec4(ambient + Lo, alpha);
}
