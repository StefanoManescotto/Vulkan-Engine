#version 460

#extension GL_EXT_buffer_reference : require
#extension GL_EXT_scalar_block_layout : require
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_debug_printf : enable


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

struct GPULights {
    vec3 position;
    float range;
    vec3 color;
    float intensity;
    vec3 direction; 
    uint type;
    float innerConeCos;
    float outerConeCos;
};

layout(buffer_reference, scalar) readonly buffer LightsPtr {
    GPULights lights[];
};

// layout(location = 0) in vec3 inColor;
// layout(location = 4) in flat vec4 inMaterialBaseColor;

layout (location = 0) in vec3 inNormal;
layout (location = 1) in vec2 inUV;
layout (location = 2) in vec4 inTangent;
layout (location = 3) in flat uint64_t vMaterialPtr;
layout (location = 4 ) in flat uint vMaterialIndex;
layout (location = 5) in vec3 vWorldPos;
layout (location = 6) in flat uint64_t vLightsPtr;
layout (location = 7) in flat uint64_t vLightsCount;

layout (location = 0) out vec4 fragColor;

layout (set = 0, binding = 0) uniform sampler2D textures[];

layout (set = 1, binding = 0) uniform CameraUniform {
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
    vec4 baseSample = vec4(1.0);
    // if (mat.colorTextureIndex >= 0) {
    baseSample = texture(textures[nonuniformEXT(mat.colorTextureIndex)], uv);
    // baseSample.rgb = srgbToLinear(baseSample.rgb);
    // }

    vec4 baseColor = mat.baseColor * baseSample;
    albedo = baseColor.rgb;
    alpha  = baseColor.a;

    if (mat.metRoughTexIndex > 0) {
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
    // debugPrintfEXT("Tangent: %f . %f . %f", inTangent.x, inTangent.y, inTangent.z);
    
    // vec3 nNormal = normalize(inNormal);
    vec3 N = normalize(inNormal);

    if (mat.normalTexIndex > 0 && length(inTangent.xyz) > 1e-4) {
        vec3 T = normalize(inTangent.xyz);
        T = normalize(T - dot(T, N) * N);
        vec3 B = cross(N, T) * inTangent.w;
        vec3 tn = texture(textures[nonuniformEXT(mat.normalTexIndex)], inUV).rgb * 2.0 - 1.0;
        N = normalize(mat3(T, B, N) * tn);
    }

    // Gram-Schmidt orthogonalization
    // T = normalize(T - dot(T, N) * N);
    // vec3 B = cross(N, T) * inTangent.w;
    // mat3 TBN = mat3(T, B, N);
    
    // vec3 tangentNormal = normalize(texture(textures[nonuniformEXT(mat.normalTexIndex)], inUV).rgb * 2.0 - 1.0);
    // // tangentNormal.y = -tangentNormal.y;
    // N = normalize(TBN * tangentNormal);

    // pbr
    float roughness = mat.roughnessFactor;
    float metallic = mat.metallicFactor;
    vec3 lightColor = vec3(4.0);
    vec3 lightPos = vec3(2,2,2);

    vec3 albedo;
    float alpha;
    resolveMaterial(mat, inUV, albedo, alpha, metallic, roughness);

    // Optional alpha mask / blend handling
    // float uAlphaCutoff = .5;
    // if (alpha < uAlphaCutoff) discard;

    // vec3 N = normalize(nNormal);
    vec3 V = normalize(uCamera.cameraPos - vWorldPos);
    // vec3 L = normalize(lightPos - vWorldPos);
    // N = normalize(inNormal);

    vec3 Lo = vec3(0);

    LightsPtr lightsPtr = LightsPtr(vLightsPtr);
    for (int i = 0; i < vLightsCount; i++) {
        GPULights light = lightsPtr.lights[i];
        vec3 L;
        vec3 radiance = light.color * light.intensity;

        if (light.type == 0) {
            // Directional light
            L = normalize(-light.direction);
        } else {
            // Point (or Spot) light
            vec3 toLight = light.position - vWorldPos;
            float dist = length(toLight);
            L = toLight / max(dist, 1e-4);

            // attenuation
            float attenuation = 1.0 / max(dist * dist, 1e-4);
            if (light.range > 0.0) {
                float factor = clamp(1.0 - pow(dist / light.range, 4.0), 0.0, 1.0);
                attenuation *= factor * factor;
            }
            radiance *= attenuation;
        }

        Lo += evalDirectPBR(N, V, L, radiance, albedo, metallic, roughness);
    }
    // vec3 Lo = evalDirectPBR(N, V, L, lightColor, albedo, metallic, roughness);
    vec3 ambient = vec3(.03) * albedo; // Placeholder until IBL / ambient is added


    vec3 emissive = vec3(0);
    if(mat.emissiveTexIndex > 0) {
        emissive = texture(textures[nonuniformEXT(mat.emissiveTexIndex)], inUV).rgb * mat.emissiveFactor;
    }
    if(mat.aoTexIndex > 0) {
        ambient *= texture(textures[nonuniformEXT(mat.aoTexIndex)], inUV).r;
    }
    fragColor = vec4(ambient + Lo + emissive, alpha);
    // fragColor = vec4(vec3(inTangent.w * 0.5 + 0.5), 1.0);
    // fragColor = vec4(albedo, 1.0);
}
