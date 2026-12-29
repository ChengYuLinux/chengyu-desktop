#version 140

uniform sampler2D texUnit;
uniform mat4 colorMatrix;
uniform float contrastGuard;
uniform float offset;
uniform vec2 halfpixel;

in vec2 uv;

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
    vec4 sum = texture(texUnit, uv + vec2(-halfpixel.x * 2.0, 0.0) * offset);
    sum += texture(texUnit, uv + vec2(-halfpixel.x, halfpixel.y) * offset) * 2.0;
    sum += texture(texUnit, uv + vec2(0.0, halfpixel.y * 2.0) * offset);
    sum += texture(texUnit, uv + vec2(halfpixel.x, halfpixel.y) * offset) * 2.0;
    sum += texture(texUnit, uv + vec2(halfpixel.x * 2.0, 0.0) * offset);
    sum += texture(texUnit, uv + vec2(halfpixel.x, -halfpixel.y) * offset) * 2.0;
    sum += texture(texUnit, uv + vec2(0.0, -halfpixel.y * 2.0) * offset);
    sum += texture(texUnit, uv + vec2(-halfpixel.x, -halfpixel.y) * offset) * 2.0;

    fragColor = readableBackdrop((sum / 12.0) * colorMatrix);
}
