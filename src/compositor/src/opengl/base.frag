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

#if TRAIT_TRANSFORM_COLORSPACE || TRAIT_GLASS_CONTRAST
#include "colormanagement.glsl"
#endif

#if TRAIT_GLASS_CONTRAST
uniform sampler2D glassBackdrop;
uniform sampler2D glassBacking;
uniform int glassDecoration;
uniform vec4 glassBounds;
uniform vec2 glassBackdropTexelSize;
uniform vec3 glassInk;
uniform float glassInkAlpha;
uniform vec4 glassPaper;
uniform vec3 glassTargetLuminance;
uniform vec2 surfaceTexelSize;

vec4 glassInTargetEncoding(vec4 source)
{
#if TRAIT_TRANSFORM_COLORSPACE
    return nitsToDestinationEncoding(sourceEncodingToNitsInDestinationColorspace(source));
#else
    return source;
#endif
}

float glassLuminance(vec3 targetRgb)
{
    vec3 nits = encodingToNits(vec4(targetRgb, 1.0), destinationNamedTransferFunction,
                               destinationTransferFunctionParams.x, destinationTransferFunctionParams.y).rgb;
    return max(dot(nits, glassTargetLuminance) / destinationReferenceLuminance, 0.0) + 0.05;
}

float glassContrastRatio(float first, float second)
{
    return max(first, second) / min(first, second);
}

vec3 glassChooseInk(float paperLuminance, float whiteLuminance, float blackLuminance)
{
    return vec3(glassContrastRatio(paperLuminance, whiteLuminance) > glassContrastRatio(paperLuminance, blackLuminance) ? 1.0 : 0.0);
}

vec3 glassReadableInk(vec4 base, vec3 backdrop)
{
    vec3 paper = glassInTargetEncoding(base).rgb + backdrop * (1.0 - base.a);
    float paperLuminance = glassLuminance(paper);
    float inkLuminance = glassLuminance(glassInTargetEncoding(vec4(glassInk, 1.0)).rgb);
    if (glassContrastRatio(paperLuminance, inkLuminance) >= 4.5) {
        return glassInk;
    }
    return glassChooseInk(paperLuminance,
                          glassLuminance(glassInTargetEncoding(vec4(1.0)).rgb),
                          glassLuminance(glassInTargetEncoding(vec4(0.0, 0.0, 0.0, 1.0)).rgb));
}

// Simulate the same operations as the rendering path below before GL's
// premultiplied source-over blend. In particular modulation precedes tone
// mapping when the destination is HDR or otherwise changes color space.
vec3 glassDecorationPixel(vec4 source, vec3 backdrop)
{
#if TRAIT_TRANSFORM_COLORSPACE
    source = encodingToNits(source, sourceNamedTransferFunction, sourceTransferFunctionParams.x, sourceTransferFunctionParams.y);
    source.rgb = (colorimetryTransform * vec4(source.rgb, 1.0)).rgb;
#endif
#if TRAIT_ADJUST_SATURATION
    source = adjustSaturation(source);
#endif
#if TRAIT_MODULATE
    source *= modulation;
#endif
#if TRAIT_TRANSFORM_COLORSPACE
    source.rgb = doTonemapping(source.rgb);
    source = nitsToDestinationEncoding(source);
#endif
    return source.rgb + backdrop * (1.0 - source.a);
}

float glassDecorationPenLuminance(vec3 pen, vec4 base, vec3 backdrop)
{
    vec4 fullPen = vec4(pen * glassInkAlpha + base.rgb * (1.0 - glassInkAlpha),
                        glassInkAlpha + base.a * (1.0 - glassInkAlpha));
    return glassLuminance(glassDecorationPixel(fullPen, backdrop));
}

vec3 glassDecorationReadableInk(vec4 base, vec3 backdrop)
{
    float paperLuminance = glassLuminance(glassDecorationPixel(base, backdrop));
    float inkLuminance = glassDecorationPenLuminance(glassInk, base, backdrop);
    if (glassContrastRatio(paperLuminance, inkLuminance) >= 4.5) {
        return glassInk;
    }
    return glassChooseInk(paperLuminance,
                          glassDecorationPenLuminance(vec3(1.0), base, backdrop),
                          glassDecorationPenLuminance(vec3(0.0), base, backdrop));
}
#endif

out vec4 fragColor;

void main(void)
{
    vec4 result;

#if TRAIT_MAP_TEXTURE
    result = texture(sampler, texcoord0);
#if TRAIT_GLASS_CONTRAST
    vec2 backdropPixel = gl_FragCoord.xy - glassBounds.xy;
    if (all(greaterThanEqual(backdropPixel, vec2(0.0))) && all(lessThan(backdropPixel, glassBounds.zw))) {
        if (glassDecoration != 0) {
            // Both atlases use the same geometry and filtering. The alpha difference
            // isolates ink coverage even over a translucent hover or pressed fill.
            vec4 base = texture(glassBacking, texcoord0);
            float coverage = clamp((result.a - base.a) / max(1.0 - base.a, 0.001), 0.0, 1.0);
            if (coverage > 0.0 && base.a < 0.999) {
                vec3 ink = glassDecorationReadableInk(base, texture(glassBackdrop, backdropPixel * glassBackdropTexelSize).rgb);
                if (any(notEqual(ink, glassInk))) {
                    result.rgb = clamp(result.rgb + (ink - glassInk) * coverage, vec3(0.0), vec3(result.a));
                }
            }
        } else if (result.a > glassPaper.a + 0.06) {
            // Match the configured terminal pen over a nearby cell of its paper.
            vec2 d = 3.0 * surfaceTexelSize;
            vec4 horizontal = texture(sampler, texcoord0 + vec2(d.x, 0.0));
            vec4 vertical = texture(sampler, texcoord0 + vec2(0.0, d.y));
            vec4 base = distance(horizontal, glassPaper) < distance(vertical, glassPaper) ? horizontal : vertical;
            if (distance(base, glassPaper) >= 0.04) {
                horizontal = texture(sampler, texcoord0 - vec2(d.x, 0.0));
                vertical = texture(sampler, texcoord0 - vec2(0.0, d.y));
                base = distance(horizontal, glassPaper) < distance(vertical, glassPaper) ? horizontal : vertical;
            }
            float coverage = clamp((result.a - base.a) / max(1.0 - base.a, 0.001), 0.0, 1.0);
            vec3 cellFill = base.rgb * (1.0 - coverage);
            if (distance(base, glassPaper) < 0.04 && coverage > 0.08
                && distance(result.rgb, cellFill + glassInk * coverage) < 0.012 + 0.025 * coverage) {
                vec3 ink = glassReadableInk(base, texture(glassBackdrop, backdropPixel * glassBackdropTexelSize).rgb);
                if (any(notEqual(ink, glassInk))) {
                    result.rgb = cellFill + ink * coverage;
                }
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
