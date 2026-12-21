#version 450

// 全局帧 UBO（set0/binding0）——每帧更新一次
layout(set = 0, binding = 0) uniform GlobalFrameUBO {
    mat4 viewProj;
    mat4 view;
    mat4 proj;
    vec4 cameraPosDayTime;   // xyz 相机位置, w dayTime
    vec4 sunDirGamma;        // xyz 太阳方向, w gamma
    vec4 fogColorFactor;     // rgb 雾色, w fogFactor
    vec4 torchColorDist;     // xyz 火把光颜色, w 火把光衰减距离
};

// 逐 draw UBO（set0/binding1）——每个 draw 调用前更新
layout(set = 0, binding = 1) uniform DrawFrameUBO {
    mat4 model;
    vec4 drawParams;         // x minSkyLight, y opacity, z fogCurve, w alphaClip
};

// 顶点输入（与 ChunkVertex 的 ATTRIBUTES 对应）
layout(location = 0) in vec3 v_position;
layout(location = 1) in vec2 v_texCoord;
layout(location = 2) in vec4 v_light;      // RGB 火把光 + A 天光
layout(location = 3) in vec4 v_normal;      // xyz 法线(*2-1) + w 自发光
layout(location = 4) in float v_tile;       // sampler2DArray 层号

// 顶点到片段的传递
layout(location = 0) out vec2 a_texCoord;
layout(location = 1) out float a_tile;
layout(location = 2) out vec3 a_normal;
layout(location = 3) out vec3 a_realnormal;
layout(location = 4) out vec3 a_skyLight;
layout(location = 5) out vec4 a_modelpos;
layout(location = 6) out float a_emission;
layout(location = 7) out float a_distance;
layout(location = 8) out float a_fog;
layout(location = 9) out vec3 a_dir;
layout(location = 10) out vec4 a_torchLight;

// 常量定义（与 shared/constants.glsl 对应）
#define PI 3.1415926535897932384626433832795
#define PI2 (PI * 2.0)
#define CURVATURE_FACTOR 0.002
#define SKY_LIGHT_MUL 2.5
#define SKY_LIGHT_TINT (vec3(1.0, 0.75, 0.6) * 2.0)
#define FOG_POS_SCALE vec3(1.0, 0.2, 1.0)

// 火把光计算（与 shared/lighting.glsl 对应）
float calc_torch_light(vec3 normal, vec3 modelpos) {
    return max(0.0, 1.0 - distance(cameraPosDayTime.xyz, modelpos) / torchColorDist.w)
         * max(0.0, -dot(normal, normalize(modelpos - cameraPosDayTime.xyz)));
}

vec3 calc_torch_light(vec3 light, vec3 normal, vec3 modelpos) {
    float torchlight = calc_torch_light(normal, modelpos);
    return pow(light + torchlight * torchColorDist.xyz, vec3(sunDirGamma.w));
}

// 雾气计算（与 shared/fog.glsl 对应）
float calc_fog(float depth) {
    return min(1.0, max(pow(depth * fogColorFactor.w, drawParams.z), 0.0));
}

void main() {
    a_modelpos = model * vec4(v_position, 1.0);
    vec3 pos3d = a_modelpos.xyz - cameraPosDayTime.xyz;

    a_realnormal = v_normal.xyz * 2.0 - 1.0;
    a_normal = transpose(inverse(mat3(view * model))) * a_realnormal;

    a_torchLight = vec4(calc_torch_light(
        v_light.rgb, a_realnormal, a_modelpos.xyz
    ), 1.0);
    a_texCoord = v_texCoord;
    a_tile = v_tile;

    a_dir = a_modelpos.xyz - cameraPosDayTime.xyz;

    // 简化天空光：使用 dayTime 计算天光强度（不从 cubemap 采样）
    float dayTime = cameraPosDayTime.w;
    float elevation = sin(dayTime * PI2) * 0.2;
    vec3 skyLightColor = vec3(max(0.0, elevation + 0.3)) * SKY_LIGHT_TINT;
    skyLightColor = min(vec3(1.0), skyLightColor * SKY_LIGHT_MUL);
    skyLightColor = max(vec3(drawParams.x), skyLightColor);
    a_skyLight = skyLightColor * v_light.a;

    mat4 viewmodel = view * model;
    a_distance = length(viewmodel * vec4(pos3d, 0.0));
    a_fog = calc_fog(length(viewmodel * vec4(pos3d * FOG_POS_SCALE, 0.0)) / 256.0);

    a_emission = v_normal.w;

    vec4 viewmodelpos = view * a_modelpos;
    gl_Position = proj * viewmodelpos;
    // Vulkan NDC 的 Y 轴向下，需要翻转
    gl_Position.y = -gl_Position.y;
}