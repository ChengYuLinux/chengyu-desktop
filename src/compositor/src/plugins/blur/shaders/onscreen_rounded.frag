#version 140

#include "sdf.glsl"

uniform sampler2D texUnit;
uniform mat4 colorMatrix;
uniform float contrastGuard;
uniform float offset;
uniform vec2 halfpixel;
uniform vec4 box;
uniform vec4 cornerRadius;
#ifdef CHENGYU_LIQUID_EDGE
// Width and displacement in device pixels, followed by highlight strength.
uniform vec3 lens;
// Normalized texture coordinates per device pixel along the local window axes.
uniform vec2 sampleStep;
uniform bool clipCorners;
#else
uniform float lensWidth;
#endif
uniform float opacity;

in vec2 uv;
in vec2 vertex;

out vec4 fragColor;

// Preserve already contrasting backdrops and limit only the opposite end
// of the luminance range. Client content is composited after this pass.
vec4 readableBackdrop(vec4 glass)
{
    if (contrastGuard == 0.0) {
        return glass;
    }
    float luma = dot(glass.rgb, vec3(0.2126, 0.7152, 0.0722));
    if (contrastGuard < 0.0 && luma > 0.29) {
        glass.rgb *= 0.29 / luma;
    } else if (contrastGuard > 0.0 && luma < 0.72) {
        glass.rgb = mix(glass.rgb, vec3(glass.a), (0.72 - luma) / (1.0 - luma));
    }
    return glass;
}

void main(void)
{
    vec2 samplePoint = uv;
    float coverage = 1.0;
    float sheen = 0.0;
#ifdef CHENGYU_LIQUID_EDGE
    vec2 p = vertex - box.xy;
    float radius = p.x > 0.0
        ? (p.y < 0.0 ? cornerRadius.y : cornerRadius.w)
        : (p.y < 0.0 ? cornerRadius.x : cornerRadius.z);
    vec2 q = abs(p) - box.zw + radius;
    vec2 corner = max(q, 0.0);
    float cornerLength = length(corner);
    float distance = min(max(q.x, q.y), 0.0) + cornerLength - radius;
    // The mask is already the clip for shell/client frames. Keep the existing AA
    // for compositor decorations, evaluating derivatives before the edge branch.
    if (clipCorners) {
        float aa = max(fwidth(distance), 0.001);
        coverage = 1.0 - clamp(0.5 + distance / aa, 0.0, 1.0);
    }

    if (lens.x > 0.0 && distance > -lens.x) {
        // Analytic SDF normal in window coordinates. The local UV scale is
        // independent of fragment derivatives and safe in mixed edge/interior quads.
        vec2 axis = q.x > q.y ? vec2(1.0, 0.0) : vec2(0.0, 1.0);
        vec2 normal = (cornerLength > 0.001 ? corner / cornerLength : axis) * sign(p);
        float edge = smoothstep(-lens.x, 0.0, distance);
        samplePoint = clamp(uv - normal * sampleStep * edge * lens.y, halfpixel, vec2(1.0) - halfpixel);
        sheen = edge * edge * max(dot(normal, vec2(-0.6, -0.8)), 0.0) * lens.z;
    }
#else
    float distance = sdfRoundedBox(vertex, box.xy, box.zw, cornerRadius);
    float aa = max(fwidth(distance), 0.001);
    coverage = 1.0 - clamp(0.5 + distance / aa, 0.0, 1.0);
    if (lensWidth > 0.0) {
        vec2 screenGradient = vec2(dFdx(distance), dFdy(distance));
        vec2 normal = screenGradient / max(length(screenGradient), 0.001);
        vec2 inward = normal.x * dFdx(uv) + normal.y * dFdy(uv);
        float edge = smoothstep(-lensWidth, 0.0, distance);
        samplePoint = clamp(uv - inward * edge * (0.25 * lensWidth), halfpixel, vec2(1.0) - halfpixel);
        sheen = edge * edge * max(dot(normal, vec2(-0.6, 0.8)), 0.0) * 0.10;
    }
#endif

    vec4 sum = texture(texUnit, samplePoint + vec2(-halfpixel.x * 2.0, 0.0) * offset);
    sum += texture(texUnit, samplePoint + vec2(-halfpixel.x, halfpixel.y) * offset) * 2.0;
    sum += texture(texUnit, samplePoint + vec2(0.0, halfpixel.y * 2.0) * offset);
    sum += texture(texUnit, samplePoint + vec2(halfpixel.x, halfpixel.y) * offset) * 2.0;
    sum += texture(texUnit, samplePoint + vec2(halfpixel.x * 2.0, 0.0) * offset);
    sum += texture(texUnit, samplePoint + vec2(halfpixel.x, -halfpixel.y) * offset) * 2.0;
    sum += texture(texUnit, samplePoint + vec2(0.0, -halfpixel.y * 2.0) * offset);
    sum += texture(texUnit, samplePoint + vec2(-halfpixel.x, -halfpixel.y) * offset) * 2.0;

    vec4 glass = (sum / 12.0) * colorMatrix;
    glass.rgb = mix(glass.rgb, vec3(glass.a), sheen);
    fragColor = readableBackdrop(glass) * (opacity * coverage);
}
