#version 450

// 全局帧 UBO（set0/binding0）
layout(set = 0, binding = 0) uniform GlobalFrameUBO {
    mat4 viewProj;
    mat4 view;
    mat4 proj;
    vec4 cameraPosDayTime;
    vec4 sunDirGamma;
    vec4 fogColorFactor;
    vec4 torchColorDist;
};

// 逐 draw UBO（set0/binding1）
layout(set = 0, binding = 1) uniform DrawFrameUBO {
    mat4 model;
    vec4 drawParams;
};

// 顶点输入
layout(location = 0) in vec2 a_texCoord;
layout(location = 1) in float a_tile;
layout(location = 2) in vec3 a_normal;
layout(location = 3) in vec3 a_realnormal;
layout(location = 4) in vec3 a_skyLight;
layout(location = 5) in vec4 a_modelpos;
layout(location = 6) in float a_emission;
layout(location = 7) in float a_distance;
layout(location = 8) in float a_fog;
layout(location = 9) in vec3 a_dir;
layout(location = 10) in vec4 a_torchLight;

// 方块图集纹理数组（set1/binding0）
layout(set = 1, binding = 0) uniform sampler2DArray u_texture0;

// 输出
layout(location = 0) out vec4 f_color;

void main() {
    vec4 texColor = texture(u_texture0, vec3(a_texCoord, a_tile));
    float alpha = texColor.a;

    if (drawParams.w > 0.5) {
        if (alpha < 0.2) discard;
        alpha = 1.0;
    } else {
        if (alpha < 0.002) discard;
    }

    // 半透明光照：取火把光和天光的最小值（与 GL translucent 着色器一致）
    f_color = texColor;
    f_color.rgb *= min(vec3(1.0), a_torchLight.rgb + a_skyLight);

    vec3 fogColor = fogColorFactor.rgb;
    f_color = mix(f_color, vec4(fogColor, 1.0), a_fog);
    f_color.a = alpha;
}