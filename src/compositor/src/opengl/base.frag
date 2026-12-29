#version 140

#if TRAIT_MAP_TEXTURE || TRAIT_MAP_MULTI_PLANE_TEXTURE
uniform sampler2D sampler;
in vec2 texcoord0;
#endif

#if TRAIT_MAP_MULTI_PLANE_TEXTURE
uniform sampler2D sampler1;
#endif

#if TRAIT_MAP_EXTERNAL_TEXTURE
uniform samplerExternalOES sampler;
in vec2 texcoord0;
#endif

#if TRAIT_UNIFORM_COLOR
uniform vec4 geometryColor;
#endif

#if TRAIT_BORDER || TRAIT_ROUNDED_CORNERS
#include "sdf.glsl"
uniform vec4 box;
uniform vec4 cornerRadius;
in vec2 position0;
#endif

#if TRAIT_BORDER
uniform vec4 geometryColor;
uniform int thickness;
#endif

#if TRAIT_MODULATE
uniform vec4 modulation;
#endif

#if TRAIT_ADJUST_SATURATION
#include "saturation.glsl"
#endif

#if TRAIT_TRANSFORM_COLORSPACE
#include "colormanagement.glsl"
#endif

#if TRAIT_GLASS_CONTRAST
uniform sampler2D glassBackdrop;
uniform vec4 glassBounds;
uniform vec4 glassInk;
uniform vec2 surfaceTexelSize;
#endif

out vec4 fragColor;

void main(void)
{
    vec4 result;

#if TRAIT_MAP_TEXTURE
    result = texture(sampler, texcoord0);
#if TRAIT_GLASS_CONTRAST
    // Estimate glyph coverage in the premultiplied terminal surface. Only
    // match the default pen adjacent to transparent cells, not ANSI fills.
    vec2 backdropUV = (gl_FragCoord.xy - glassBounds.xy) / glassBounds.zw;
    float coverage = clamp((result.a - glassInk.a) / (1.0 - glassInk.a), 0.0, 1.0);
    if (coverage > 0.01 && all(greaterThanEqual(backdropUV, vec2(0.0))) && all(lessThanEqual(backdropUV, vec2(1.0)))) {
        vec2 d = 3.0 * surfaceTexelSize;
        vec4 nearX = texture(sampler, texcoord0 + vec2(d.x, 0.0));
        vec4 nearY = texture(sampler, texcoord0 + vec2(0.0, d.y));
        vec4 base = nearX.a < nearY.a ? nearX : nearY;
        if (base.a > glassInk.a + 0.08) {
            vec4 left = texture(sampler, texcoord0 - vec2(d.x, 0.0));
            vec4 above = texture(sampler, texcoord0 - vec2(0.0, d.y));
            base = left.a < above.a ? left : above;
        }
        vec3 pen = result.rgb - base.rgb * (1.0 - coverage);
        if (abs(base.a - glassInk.a) < 0.08 && distance(pen, glassInk.rgb * coverage) < 0.09) {
            vec3 paper = base.rgb + texture(glassBackdrop, backdropUV).rgb * (1.0 - base.a);
            vec3 weights = vec3(0.2126, 0.7152, 0.0722);
            float luminance = dot(paper, weights);
            float inkLuminance = dot(glassInk.rgb, weights);
            bool invert = inkLuminance > 0.5 ? luminance > 0.55 : luminance < 0.45;
            if (invert) {
                result.rgb = base.rgb * (1.0 - coverage) + (1.0 - glassInk.rgb) * coverage;
            }
        }
    }
#endif
#endif
#if TRAIT_MAP_MULTI_PLANE_TEXTURE
    result = vec4(texture(sampler, texcoord0).x, texture(sampler1, texcoord0).rg, 1.0);
#endif
#if TRAIT_MAP_EXTERNAL_TEXTURE
    // external textures require texture2D for sampling
    result = texture2D(sampler, texcoord0);
#endif
#if TRAIT_UNIFORM_COLOR
    result = geometryColor;
#endif

#if TRAIT_BORDER
    float distance = sdfRoundedBox(position0, box.xy, box.zw, cornerRadius);
    if (thickness < 0) {
        // An inset outline shares the window clip and uses its gradient for both edges.
        float width = max(fwidth(distance), 0.001);
        float outside = clamp(0.5 - distance / width, 0.0, 1.0);
        float inside = clamp(0.5 - (distance - float(thickness)) / width, 0.0, 1.0);
        result = geometryColor * (outside - inside);
    } else {
        float outer = sdfRoundedBox(position0, box.xy, box.zw + vec2(thickness), cornerRadius + vec4(thickness));
        float f = sdfSubtract(outer, distance);
        result = geometryColor * (1.0 - clamp(0.5 + f / max(fwidth(f), 0.001), 0.0, 1.0));
    }
#endif

#if TRAIT_ROUNDED_CORNERS
    float f = sdfRoundedBox(position0, box.xy, box.zw, cornerRadius);
    float df = fwidth(f);
    result *= 1.0 - clamp(0.5 + f / df, 0.0, 1.0);
#endif

#if TRAIT_TRANSFORM_COLORSPACE
    result = encodingToNits(result, sourceNamedTransferFunction, sourceTransferFunctionParams.x, sourceTransferFunctionParams.y);
    result.rgb = (colorimetryTransform * vec4(result.rgb, 1.0)).rgb;
#endif

#if TRAIT_ADJUST_SATURATION
    result = adjustSaturation(result);
#endif

#if TRAIT_MODULATE
    result *= modulation;
#endif

#if TRAIT_TRANSFORM_COLORSPACE
    result.rgb = doTonemapping(result.rgb);
    result = nitsToDestinationEncoding(result);
#endif

    fragColor = result;
}
