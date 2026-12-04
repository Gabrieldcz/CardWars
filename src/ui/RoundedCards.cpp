#include "ui/RoundedCards.hpp"

#include "raylib.h"

namespace cw::ui {

namespace {

#ifdef __ANDROID__
constexpr const char* kVertex = R"(#version 300 es
precision highp float;
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec4 vertexColor;
out vec2 fragTexCoord;
out vec4 fragColor;
uniform mat4 mvp;
void main() {
    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor;
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
)";

constexpr const char* kFragment = R"(#version 300 es
precision highp float;
in vec2 fragTexCoord;
in vec4 fragColor;
out vec4 finalColor;
uniform sampler2D texture0;
uniform vec4 colDiffuse;
uniform vec4 uRect;
uniform float uAspect;
uniform float uRadius;
void main() {
    vec2 span = uRect.zw - uRect.xy;
    vec2 local = (fragTexCoord - uRect.xy) / span;
    vec2 dims = uAspect >= 1.0 ? vec2(uAspect, 1.0) : vec2(1.0, 1.0 / uAspect);
    vec2 q = abs(local * dims - 0.5 * dims) - (0.5 * dims - vec2(uRadius));
    float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - uRadius;
    float aa = max(fwidth(d) * 0.8, 1e-4);
    float mask = 1.0 - smoothstep(-aa, aa, d);
    vec4 texel = texture(texture0, fragTexCoord) * colDiffuse * fragColor;
    finalColor = vec4(texel.rgb, texel.a * mask);
}
)";
#else
constexpr const char* kVertex = R"(#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec4 vertexColor;
out vec2 fragTexCoord;
out vec4 fragColor;
uniform mat4 mvp;
void main() {
    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor;
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
)";

// local = position inside the card, 0..1 on both axes, recovered from the texture coordinate and the mapped region.
// p/dims are measured with the short side = 1, so uRadius is a fraction of the short side whatever the aspect.
constexpr const char* kFragment = R"(#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
out vec4 finalColor;
uniform sampler2D texture0;
uniform vec4 colDiffuse;
uniform vec4 uRect;
uniform float uAspect;
uniform float uRadius;
void main() {
    vec2 span = uRect.zw - uRect.xy;
    vec2 local = (fragTexCoord - uRect.xy) / span;
    vec2 dims = uAspect >= 1.0 ? vec2(uAspect, 1.0) : vec2(1.0, 1.0 / uAspect);
    vec2 q = abs(local * dims - 0.5 * dims) - (0.5 * dims - vec2(uRadius));
    float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - uRadius;
    float aa = max(fwidth(d) * 0.8, 1e-4);
    float mask = 1.0 - smoothstep(-aa, aa, d);
    vec4 texel = texture(texture0, fragTexCoord) * colDiffuse * fragColor;
    finalColor = vec4(texel.rgb, texel.a * mask);
}
)";
#endif

Shader g_shader{};
bool g_ready = false;
int g_rect = -1, g_aspect = -1, g_radius = -1;
bool g_active = false;

} // namespace

void initRoundedShader() {
    if (g_ready) return;
    g_shader = LoadShaderFromMemory(kVertex, kFragment);
    g_ready = IsShaderValid(g_shader);
    if (!g_ready) return;
    g_rect = GetShaderLocation(g_shader, "uRect");
    g_aspect = GetShaderLocation(g_shader, "uAspect");
    g_radius = GetShaderLocation(g_shader, "uRadius");
}

void unloadRoundedShader() {
    if (g_ready) UnloadShader(g_shader);
    g_ready = false;
}

bool roundedShaderReady() { return g_ready; }

void beginRounded(float aspect, Vector4 uv, float corner) {
    if (!g_ready || g_active || aspect <= 0.0f) return;   // without the shader the callers fall back to the plain (square) draw
    g_active = true;
    BeginShaderMode(g_shader);
    const float rect[4] = {uv.x, uv.y, uv.z, uv.w};
    SetShaderValue(g_shader, g_rect, rect, SHADER_UNIFORM_VEC4);
    SetShaderValue(g_shader, g_aspect, &aspect, SHADER_UNIFORM_FLOAT);
    SetShaderValue(g_shader, g_radius, &corner, SHADER_UNIFORM_FLOAT);
}

void endRounded() {
    if (!g_active) return;
    g_active = false;
    EndShaderMode();
}

} // namespace cw::ui
