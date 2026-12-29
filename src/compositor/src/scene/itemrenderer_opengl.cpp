/*
    SPDX-FileCopyrightText: 2022 Vlad Zahorodnii <vlad.zahorodnii@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "scene/itemrenderer_opengl.h"
#include "scene/glasscontrast.h"
#include "core/colorpipeline.h"
#include "core/pixelgrid.h"
#include "core/renderdevice.h"
#include "core/rendertarget.h"
#include "core/renderviewport.h"
#include "core/syncobjtimeline.h"
#include "effect/effect.h"
#include "opengl/eglnativefence.h"
#include "scene/decorationitem.h"
#include "scene/imageitem.h"
#include "scene/opengl/atlas.h"
#include "scene/opengl/ninepatch.h"
#include "scene/opengl/texture.h"
#include "scene/outlinedborderitem.h"
#include "scene/shadowitem.h"
#include "scene/surfaceitem.h"
#include "scene/workspacescene.h"
#include "utils/common.h"

namespace KWin
{

GlassContrast &currentGlassContrast()
{
    static thread_local GlassContrast contrast;
    return contrast;
}

ItemRendererOpenGL::ItemRendererOpenGL(RenderDevice *device)
    : ItemRenderer(device)
    , m_context(device->eglContext())
{
    const QString visualizeOptionsString = qEnvironmentVariable("KWIN_SCENE_VISUALIZE");
    if (!visualizeOptionsString.isEmpty()) {
        const QStringList visualizeOptions = visualizeOptionsString.split(';');
        m_debug.fractionalEnabled = visualizeOptions.contains(QLatin1StringView("fractional"));
    }
}

std::unique_ptr<Texture> ItemRendererOpenGL::createTexture(GraphicsBuffer *buffer, const FileDescriptor &sync,
                                                           const std::shared_ptr<SyncReleasePoint> &releasePoint,
                                                           const std::shared_ptr<ColorDescription> &color)
{
    if (!m_context || m_context->isFailed()) {
        return nullptr;
    }
    return BufferTextureOpenGL::create(m_renderDevice, buffer, sync, releasePoint, color);
}

std::unique_ptr<Texture> ItemRendererOpenGL::createTexture(const QImage &image)
{
    return m_context ? ImageTextureOpenGL::create(m_context, image) : nullptr;
}

std::unique_ptr<NinePatch> ItemRendererOpenGL::createNinePatch(const QImage &image)
{
    return m_context ? NinePatchOpenGL::create(m_context, image) : nullptr;
}

std::unique_ptr<NinePatch> ItemRendererOpenGL::createNinePatch(const QImage &topLeftPatch,
                                                               const QImage &topPatch,
                                                               const QImage &topRightPatch,
                                                               const QImage &rightPatch,
                                                               const QImage &bottomRightPatch,
                                                               const QImage &bottomPatch,
                                                               const QImage &bottomLeftPatch,
                                                               const QImage &leftPatch)
{
    return m_context ? NinePatchOpenGL::create(m_context, topLeftPatch, topPatch, topRightPatch, rightPatch, bottomRightPatch, bottomPatch, bottomLeftPatch, leftPatch)
                     : nullptr;
}

std::unique_ptr<Atlas> ItemRendererOpenGL::createAtlas(const QList<QImage> &sprites)
{
    return m_context ? AtlasOpenGL::create(m_context, sprites) : nullptr;
}

bool ItemRendererOpenGL::beginFrame(const RenderTarget &renderTarget, const RenderViewport &viewport)
{
    if (!m_context) {
        m_context = m_renderDevice->eglContext();
    }
    if (!m_context || !m_context->makeCurrent()) {
        return false;
    }
    GLFramebuffer *fbo = renderTarget.framebuffer();
    m_context->pushFramebuffer(fbo);

    m_context->streamingVbo()->beginFrame();
    return true;
}

void ItemRendererOpenGL::endFrame()
{
    if (EglContext::currentContext() != m_context.get()) {
        // A failed context restore can leave another GPU's context current.
        m_context->popFramebuffer();
        m_releasePoints.clear();
        return;
    }
    m_context->streamingVbo()->endOfFrame();
    m_context->popFramebuffer();

    EGLNativeFence fence(m_renderDevice->eglDisplay());
    if (fence.isValid()) {
        for (const auto &releasePoint : m_releasePoints) {
            releasePoint->addReleaseFence(fence.fileDescriptor());
        }
    }
    m_releasePoints.clear();
}

QVector4D ItemRendererOpenGL::modulate(float opacity, float brightness) const
{
    const float a = opacity;
    const float rgb = opacity * brightness;

    return QVector4D(rgb, rgb, rgb, a);
}

void ItemRendererOpenGL::setBlendEnabled(bool enabled)
{
    if (enabled && !m_blendingEnabled) {
        glEnable(GL_BLEND);
    } else if (!enabled && m_blendingEnabled) {
        glDisable(GL_BLEND);
    }

    m_blendingEnabled = enabled;
}

static RenderGeometry clipQuads(ItemRenderer *renderer, const Item *item, const ItemRendererOpenGL::RenderContext *context)
{
    const WindowQuadList quads = item->quads(renderer);

    const qreal scale = context->renderTargetScale;
    const QPointF itemToDeviceTranslation = context->transformStack.top().map(QPointF(0., 0.))
        - context->viewportOrigin
        + context->renderOffset;

    RenderGeometry geometry;
    geometry.reserve(quads.count() * 6);

    // split all quads in bounding rect with the actual rects in the region
    for (const WindowQuad &quad : std::as_const(quads)) {
        if (context->deviceClip != Region::infinite() && !context->hardwareClipping) {
            // Scale to device coordinates, rounding as needed.
            const RectF deviceBounds = quad.bounds().scaled(scale).rounded();

            for (const Rect &deviceClipRect : context->deviceClip.rects()) {
                const RectF relativeDeviceClipRect = RectF(deviceClipRect).translated(-itemToDeviceTranslation);
                const RectF intersected = relativeDeviceClipRect.intersected(deviceBounds);
                if (intersected.isValid()) {
                    if (deviceBounds == intersected) {
                        // case 1: completely contains, include and do not check other rects
                        geometry.appendWindowQuad(quad, scale);
                        break;
                    }
                    // case 2: intersection
                    geometry.appendSubQuad(quad, intersected, scale);
                }
            }
        } else {
            geometry.appendWindowQuad(quad, scale);
        }
    }

    return geometry;
}

bool ItemRendererOpenGL::createRenderNode(Item *item, RenderContext *context, const std::function<bool(Item *)> &filter, const std::function<bool(Item *)> &holeFilter)
{
    bool hole = false;
    if (filter && filter(item)) {
        if (!holeFilter || !holeFilter(item)) {
            return true;
        }
        hole = true;
    }
    const QList<Item *> sortedChildItems = item->sortedChildItems();

    const auto logicalPosition = QVector2D(item->position().x(), item->position().y());
    const auto scale = context->renderTargetScale;

    QMatrix4x4 matrix;
    matrix.translate(roundVector(logicalPosition * scale).toVector3D());
    if (context->transformStack.size() == 1) {
        matrix *= context->rootTransform;
    }
    if (!item->transform().isIdentity()) {
        matrix.scale(scale, scale);
        matrix *= item->transform();
        matrix.scale(1 / scale, 1 / scale);
    }
    context->transformStack.push(context->transformStack.top() * matrix);

    context->opacityStack.push(context->opacityStack.top() * item->opacity());

    const bool hasInheritedClip = !context->cornerStack.isEmpty();
    if (hasInheritedClip) {
        const auto &parentClip = std::as_const(context->cornerStack).top();
        context->cornerStack.push({
            .box = matrix.inverted().mapRect(parentClip.box),
            .radius = parentClip.radius,
        });
    }

    // Below-surface children share the ancestor's clip in this item's
    // coordinates, even though they are drawn before this item's own shape.
    for (Item *childItem : sortedChildItems) {
        if (childItem->z() >= 0) {
            break;
        }
        if (childItem->explicitVisible()) {
            if (!createRenderNode(childItem, context, filter, holeFilter)) {
                return false;
            }
        }
    }

    if (const BorderRadius radius = item->borderRadius(); !radius.isNull()) {
        const RectF nativeRect = item->rect().scaled(context->renderTargetScale).rounded();
        const BorderRadius nativeRadius = radius.scaled(context->renderTargetScale).rounded();
        if (hasInheritedClip) {
            context->cornerStack.pop();
        }
        context->cornerStack.push({
            .box = nativeRect,
            .radius = nativeRadius,
        });
    }

    // For multi-gpu copies, preprocess may change the active EGL context,
    // and switching back can fail in the case of a GPU reset.
    item->preprocess(this);
    if (EglContext::currentContext() != m_context.get() || m_context->isFailed()) {
        return false;
    }

    RenderGeometry geometry = clipQuads(this, item, context);

    const auto applyRoundedClip = [context](RenderNode &node) {
        const auto &top = std::as_const(context->cornerStack).top();
        node.traits |= ShaderTrait::RoundedCorners;
        node.hasAlpha = true;
        node.box = QVector4D(top.box.x() + top.box.width() * 0.5,
                             top.box.y() + top.box.height() * 0.5,
                             top.box.width() * 0.5,
                             top.box.height() * 0.5);
        node.borderRadius = top.radius.toVector();
    };

    if (auto shadowItem = qobject_cast<ShadowItem *>(item)) {
        if (!geometry.isEmpty()) {
            const auto ninePatch = static_cast<NinePatchOpenGL *>(shadowItem->ninePatch(m_renderDevice));
            if (ninePatch && ninePatch->texture()) {
                RenderNode &renderNode = context->renderNodes.emplace_back(RenderNode{
                    .traits = ShaderTrait::MapTexture,
                    .texture = ninePatch->texture(),
                    .geometry = std::move(geometry),
                    .transformMatrix = context->transformStack.top(),
                    .opacity = context->opacityStack.top(),
                    .hasAlpha = true,
                    .colorDescription = item->colorDescription(),
                    .renderingIntent = item->renderingIntent(),
                    .bufferReleasePoint = nullptr,
                    .paintHole = hole,
                });
                renderNode.geometry.postProcessTextureCoordinates(ninePatch->texture()->matrix(UnnormalizedCoordinates));
            }
        }
    } else if (auto decorationItem = qobject_cast<DecorationItem *>(item)) {
        if (!geometry.isEmpty()) {
            auto atlas = static_cast<const AtlasOpenGL *>(decorationItem->atlas(m_renderDevice));
            if (atlas && atlas->texture()) {
                RenderNode &renderNode = context->renderNodes.emplace_back(RenderNode{
                    .traits = ShaderTrait::MapTexture,
                    .texture = atlas->texture(),
                    .geometry = std::move(geometry),
                    .transformMatrix = context->transformStack.top(),
                    .opacity = context->opacityStack.top(),
                    .hasAlpha = true,
                    .colorDescription = item->colorDescription(),
                    .renderingIntent = item->renderingIntent(),
                    .bufferReleasePoint = nullptr,
                    .paintHole = hole,
                });
                renderNode.geometry.postProcessTextureCoordinates(atlas->texture()->matrix(UnnormalizedCoordinates));
                if (currentGlassContrast().decoration == decorationItem) {
                    const auto backing = static_cast<const AtlasOpenGL *>(decorationItem->contrastBackingAtlas(m_renderDevice));
                    const QColor ink = decorationItem->contrastForeground();
                    bool sameLayout = backing && backing->texture() && backing->texture()->size() == atlas->texture()->size();
                    for (uint i = 0; sameLayout && i < 4; ++i) {
                        sameLayout = backing->sprite(i).geometry == atlas->sprite(i).geometry
                            && backing->sprite(i).rotated == atlas->sprite(i).rotated;
                    }
                    if (sameLayout && ink.isValid()) {
                        renderNode.traits |= ShaderTrait::GlassContrast;
                        renderNode.contrastBacking = backing->texture();
                        renderNode.contrastForeground = ink;
                    }
                }
                if (decorationItem->usesWindowClip() && !context->cornerStack.isEmpty()) {
                    applyRoundedClip(renderNode);
                }
            }
        }
    } else if (auto surfaceItem = qobject_cast<SurfaceItem *>(item)) {
        auto texture = static_cast<TextureOpenGL *>(surfaceItem->texture(m_renderDevice));
        if (texture && texture->texture()) {
            if (!geometry.isEmpty()) {
                RenderNode &renderNode = context->renderNodes.emplace_back(RenderNode{
                    .texture = texture->texture(),
                    .geometry = std::move(geometry),
                    .transformMatrix = context->transformStack.top(),
                    .opacity = context->opacityStack.top(),
                    .hasAlpha = surfaceItem->hasAlphaChannel(),
                    .colorDescription = item->colorDescription(),
                    .renderingIntent = item->renderingIntent(),
                    .bufferReleasePoint = texture->releasePoint(),
                    .paintHole = hole,
                    .hasFloatingPointColor = texture->isFloatingPoint(),
                    .layerDebugBox = m_debug.layerEnabled ? std::optional(item->rect()) : std::nullopt,
                });

                if (texture->texture()->target() == GL_TEXTURE_EXTERNAL_OES) {
                    renderNode.traits = ShaderTrait::MapExternalTexture;
                } else {
                    renderNode.traits = ShaderTrait::MapTexture;
                    if (currentGlassContrast().surface == surfaceItem && renderNode.hasAlpha) {
                        renderNode.traits |= ShaderTrait::GlassContrast;
                    }
                }

                renderNode.geometry.postProcessTextureCoordinates(texture->texture()->matrix(UnnormalizedCoordinates));

                if (!context->cornerStack.isEmpty()) {
                    applyRoundedClip(renderNode);
                }
            }
        }
    } else if (auto imageItem = qobject_cast<ImageItem *>(item)) {
        if (!geometry.isEmpty()) {
            auto texture = static_cast<TextureOpenGL *>(imageItem->texture(m_renderDevice));
            if (texture && texture->texture()) {
                RenderNode &renderNode = context->renderNodes.emplace_back(RenderNode{
                    .traits = ShaderTrait::MapTexture,
                    .texture = texture->texture(),
                    .geometry = std::move(geometry),
                    .transformMatrix = context->transformStack.top(),
                    .opacity = context->opacityStack.top(),
                    .hasAlpha = imageItem->image().hasAlphaChannel(),
                    .colorDescription = item->colorDescription(),
                    .renderingIntent = item->renderingIntent(),
                    .bufferReleasePoint = texture->releasePoint(),
                    .paintHole = hole,
                });
                renderNode.geometry.postProcessTextureCoordinates(texture->texture()->matrix(UnnormalizedCoordinates));
            }
        }
    } else if (auto borderItem = qobject_cast<OutlinedBorderItem *>(item)) {
        if (!geometry.isEmpty()) {
            const BorderOutline outline = borderItem->outline();
            const int thickness = std::round(outline.thickness() * context->renderTargetScale);
            const RectF outerRect = borderItem->rect().scaled(context->renderTargetScale).rounded();
            const bool inset = borderItem->isInset();
            const RectF clipRect = inset ? outerRect : outerRect.adjusted(thickness, thickness, -thickness, -thickness);
            context->renderNodes.append(RenderNode{
                .traits = ShaderTrait::Border,
                .geometry = std::move(geometry),
                .transformMatrix = context->transformStack.top(),
                .opacity = context->opacityStack.top(),
                .hasAlpha = true,
                .colorDescription = borderItem->colorDescription(),
                .renderingIntent = borderItem->renderingIntent(),
                .box = QVector4D(clipRect.x() + clipRect.width() * 0.5,
                                 clipRect.y() + clipRect.height() * 0.5,
                                 clipRect.width() * 0.5,
                                 clipRect.height() * 0.5),
                .borderRadius = outline.radius().scaled(context->renderTargetScale).rounded().toVector(),
                .borderThickness = inset ? -thickness : thickness,
                .borderColor = outline.color(),
                .paintHole = hole,
            });
        }
    }

    for (Item *childItem : sortedChildItems) {
        if (childItem->z() < 0) {
            continue;
        }
        if (childItem->explicitVisible()) {
            if (!createRenderNode(childItem, context, filter, holeFilter)) {
                return false;
            }
        }
    }

    context->transformStack.pop();
    context->opacityStack.pop();
    if (!context->cornerStack.isEmpty()) {
        context->cornerStack.pop();
    }
    return true;
}

void ItemRendererOpenGL::renderBackground(const RenderTarget &renderTarget, const RenderViewport &viewport, const Region &deviceRegion, const QColor &color)
{
    const auto clipped = deviceRegion & renderTarget.transformedRect();
    if (clipped == renderTarget.transformedRect()) {
        glClearColor(color.redF(), color.greenF(), color.blueF(), color.alphaF());
        glClear(GL_COLOR_BUFFER_BIT);
    } else if (!clipped.isEmpty()) {
        glClearColor(color.redF(), color.greenF(), color.blueF(), color.alphaF());
        glEnable(GL_SCISSOR_TEST);

        const auto targetSize = renderTarget.size();
        for (const Rect &deviceRect : clipped.rects()) {
            const auto bufferRect = viewport.transform().map(deviceRect, renderTarget.transformedSize());
            glScissor(bufferRect.x(), targetSize.height() - (bufferRect.y() + bufferRect.height()), bufferRect.width(), bufferRect.height());
            glClear(GL_COLOR_BUFFER_BIT);
        }

        glDisable(GL_SCISSOR_TEST);
    }
}

bool ItemRendererOpenGL::renderItem(const RenderTarget &renderTarget, const RenderViewport &viewport, Item *item, int mask, const Region &deviceRegion, const WindowPaintData &data, const std::function<bool(Item *)> &filter, const std::function<bool(Item *)> &holeFilter)
{
    if (deviceRegion.isEmpty()) {
        return true;
    }

    RenderContext renderContext{
        .projectionMatrix = viewport.projectionMatrix(),
        .rootTransform = data.toMatrix(viewport.scale()), // TODO: unify transforms
        .deviceClip = (deviceRegion & renderTarget.transformedRect()),
        .hardwareClipping = (deviceRegion != Region::infinite() && ((mask & Scene::PAINT_WINDOW_TRANSFORMED) || (mask & Scene::PAINT_SCREEN_TRANSFORMED))) || !viewport.renderOffset().isNull(),
        .renderTargetScale = viewport.scale(),
        .viewportOrigin = viewport.scaledRenderRect().topLeft(),
        .renderOffset = viewport.renderOffset(),
    };

    renderContext.transformStack.push(QMatrix4x4());
    renderContext.opacityStack.push(data.opacity());

    if (!createRenderNode(item, &renderContext, filter, holeFilter)) {
        return false;
    }

    int totalVertexCount = 0;
    for (const RenderNode &node : std::as_const(renderContext.renderNodes)) {
        totalVertexCount += node.geometry.count();
    }
    if (totalVertexCount == 0) {
        return true;
    }

    GLVertexBuffer *vbo = GLVertexBuffer::streamingBuffer();
    vbo->reset();
    vbo->setAttribLayout(std::span(GLVertexBuffer::GLVertex2DLayout), sizeof(GLVertex2D));

    const auto map = vbo->map<GLVertex2D>(totalVertexCount);
    if (!map) {
        EglContext::currentContext()->setFailed();
        return false;
    }

    for (int i = 0, v = 0; i < renderContext.renderNodes.count(); i++) {
        RenderNode &renderNode = renderContext.renderNodes[i];
        renderNode.firstVertex = v;
        renderNode.vertexCount = renderNode.geometry.count();
        renderNode.geometry.copy(map->subspan(v));
        v += renderNode.geometry.count();
    }

    vbo->unmap();
    vbo->bindArrays();

    if (renderContext.hardwareClipping) {
        glEnable(GL_SCISSOR_TEST);
    }

    // Make sure the blend function is set up correctly in case we will be doing blending
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

    // The scissor region must be in the render target local coordinate system.
    const QSize bufferOffset = renderTarget.transform().map(QSize(viewport.renderOffset().x(), viewport.renderOffset().y()));
    Region scissorRegion = Rect(QPoint(bufferOffset.width(), bufferOffset.height()), renderTarget.size() - 2 * bufferOffset);
    if (renderContext.hardwareClipping) {
        scissorRegion &= viewport.transform().map(deviceRegion & renderTarget.transformedRect(), renderTarget.transformedSize());
    }

    ShaderTraits lastRequestedTraits;
    ShaderTraits activeTraits;
    auto *shaderManager = ShaderManager::instance();
    GLShader *shader = nullptr;
    for (int i = 0; i < renderContext.renderNodes.count(); i++) {
        const RenderNode &renderNode = renderContext.renderNodes[i];

        ShaderTraits traits = renderNode.traits;
        const auto &contrast = currentGlassContrast();
        if (contrast.paint != &data) {
            traits.setFlag(ShaderTrait::GlassContrast, false);
        }
        if (renderNode.opacity != 1.0 || data.brightness() != 1.0) {
            traits |= ShaderTrait::Modulate;
        }
        if (data.saturation() != 1.0) {
            traits |= ShaderTrait::AdjustSaturation;
        }
        if (data.brightness() != 1.0 || data.saturation() != 1.0) {
            // make sure that brightness and saturation adjustments are always applied in linear space
            traits |= ShaderTrait::TransformColorspace;
        } else {
            const auto colorTransformation = ColorPipeline::create(renderNode.colorDescription, renderTarget.colorDescription(), renderNode.renderingIntent,
                                                                   renderNode.hasFloatingPointColor ? ColorPipeline::InputType::FloatingPoint : ColorPipeline::InputType::FixedPoint);
            if (!colorTransformation.isIdentity()) {
                traits |= ShaderTrait::TransformColorspace;
            }
        }

        if (renderNode.paintHole) {
            traits = (traits & ShaderTrait::RoundedCorners) | ShaderTrait::UniformColor;
            glBlendFunc(GL_ONE_MINUS_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            setBlendEnabled(true);
        } else {
            glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            setBlendEnabled(renderNode.hasAlpha || renderNode.opacity < 1.0);
        }

        if (!shader || traits != lastRequestedTraits) {
            lastRequestedTraits = traits;
            if (shader) {
                shaderManager->popShader();
            }
            shader = shaderManager->pushShader(traits);
            if (!shader && traits.testFlag(ShaderTrait::GlassContrast)) {
                traits.setFlag(ShaderTrait::GlassContrast, false);
                shader = shaderManager->pushShader(traits);
            }
            if (!shader) {
                continue;
            }
            activeTraits = traits;
            if (traits & ShaderTrait::AdjustSaturation) {
                const auto toXYZ = renderTarget.colorDescription()->containerColorimetry().toXYZ();
                shader->setUniform(GLShader::FloatUniform::Saturation, data.saturation());
                shader->setUniform(GLShader::Vec3Uniform::PrimaryBrightness, QVector3D(toXYZ(1, 0), toXYZ(1, 1), toXYZ(1, 2)));
            }

            if (traits & ShaderTrait::MapTexture) {
                shader->setUniform(GLShader::IntUniform::Sampler, 0);
            } else if (traits & ShaderTrait::MapMultiPlaneTexture) {
                shader->setUniform(GLShader::IntUniform::Sampler, 0);
                shader->setUniform(GLShader::IntUniform::Sampler1, 1);
            }
        }
        traits = activeTraits;
        shader->setUniform(GLShader::Mat4Uniform::ModelViewProjectionMatrix, renderContext.projectionMatrix * renderNode.transformMatrix);
        if (traits & ShaderTrait::Modulate) {
            shader->setUniform(GLShader::Vec4Uniform::ModulationConstant, modulate(renderNode.opacity, data.brightness()));
        }
        if (traits.testAnyFlags(ShaderTrait::TransformColorspace | ShaderTrait::GlassContrast)) {
            shader->setColorspaceUniforms(renderNode.colorDescription, renderTarget.colorDescription(), renderNode.renderingIntent);
        }
        if (traits & ShaderTrait::RoundedCorners) {
            shader->setUniform(GLShader::Vec4Uniform::Box, renderNode.box);
            shader->setUniform(GLShader::Vec4Uniform::CornerRadius, renderNode.borderRadius);
        }
        if (traits & ShaderTrait::Border) {
            shader->setUniform(GLShader::Vec4Uniform::Box, renderNode.box);
            shader->setUniform(GLShader::Vec4Uniform::CornerRadius, renderNode.borderRadius);
            shader->setUniform(GLShader::IntUniform::Thickness, renderNode.borderThickness);
            shader->setUniform(GLShader::ColorUniform::Color, renderNode.borderColor);
        }
        if (renderNode.paintHole) {
            shader->setUniform(GLShader::ColorUniform::Color, QColor(0, 0, 0, 255));
        }

        if (traits & ShaderTrait::GlassContrast) {
            const QSize size = renderNode.texture->size();
            const QSize backdropSize = contrast.texture->size();
            glActiveTexture(GL_TEXTURE1);
            contrast.texture->bind();
            shader->setUniform("glassBackdrop", 1);
            shader->setUniform("glassBounds", contrast.bounds);
            shader->setUniform("glassBackdropTexelSize", QVector2D(1.0f / backdropSize.width(), 1.0f / backdropSize.height()));
            const QColor &foreground = renderNode.contrastForeground;
            shader->setUniform("glassDecoration", renderNode.contrastBacking ? 1 : 0);
            shader->setUniform("glassInk", renderNode.contrastBacking
                                   ? QVector3D(foreground.redF(), foreground.greenF(), foreground.blueF()) : contrast.ink);
            shader->setUniform("glassInkAlpha", renderNode.contrastBacking ? foreground.alphaF() : 1.0f);
            shader->setUniform("glassPaper", contrast.paper);
            shader->setUniform("glassTargetLuminance", renderTarget.colorDescription()->containerColorimetry().toXYZ().row(1).toVector3D());
            shader->setUniform("surfaceTexelSize", QVector2D(1.0f / size.width(), 1.0f / size.height()));
            if (renderNode.contrastBacking) {
                glActiveTexture(GL_TEXTURE2);
                renderNode.contrastBacking->bind();
                shader->setUniform("glassBacking", 2);
            }
            glActiveTexture(GL_TEXTURE0);
        }
        if (renderNode.texture && !renderNode.paintHole) {
            glActiveTexture(GL_TEXTURE0);
            renderNode.texture->bind();
        }

        vbo->draw(scissorRegion, GL_TRIANGLES, renderNode.firstVertex,
                  renderNode.vertexCount, renderContext.hardwareClipping);

        if (renderNode.texture && !renderNode.paintHole) {
            glActiveTexture(GL_TEXTURE0);
            renderNode.texture->unbind();
        }

        if (traits & ShaderTrait::GlassContrast) {
            if (renderNode.contrastBacking) {
                glActiveTexture(GL_TEXTURE2);
                renderNode.contrastBacking->unbind();
            }
            glActiveTexture(GL_TEXTURE1);
            contrast.texture->unbind();
            glActiveTexture(GL_TEXTURE0);
        }
        if (renderNode.bufferReleasePoint) {
            m_releasePoints.insert(renderNode.bufferReleasePoint);
        }

        if (renderNode.layerDebugBox.has_value()) {
            glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            setBlendEnabled(true);
            if (shader) {
                ShaderManager::instance()->popShader();
            }
            lastRequestedTraits = ShaderTrait::Border;
            activeTraits = lastRequestedTraits;
            shader = shaderManager->pushShader(activeTraits);
            if (!shader) {
                continue;
            }
            shader->setUniform(GLShader::Mat4Uniform::ModelViewProjectionMatrix, renderContext.projectionMatrix * renderNode.transformMatrix);

            const RectF box = renderNode.layerDebugBox->scaled(viewport.scale()).adjusted(10, 10, -10, -10);
            shader->setUniform(GLShader::Vec4Uniform::Box, QVector4D(box.horizontalCenter(), box.verticalCenter(), box.width() * 0.5, box.height() * 0.5));
            shader->setUniform(GLShader::Vec4Uniform::CornerRadius, QVector4D(0, 0, 0, 0));
            shader->setUniform(GLShader::IntUniform::Thickness, 10);
            if (renderNode.paintHole) {
                shader->setUniform(GLShader::ColorUniform::Color, QColor(0, 255, 0, 50));
            } else {
                shader->setUniform(GLShader::ColorUniform::Color, QColor(255, 0, 0, 50));
            }
            vbo->draw(scissorRegion, GL_TRIANGLES, renderNode.firstVertex,
                      renderNode.vertexCount, renderContext.hardwareClipping);
        }
    }
    if (shader) {
        // some other code assumes texture 0 is active
        glActiveTexture(GL_TEXTURE0);
        ShaderManager::instance()->popShader();
    }

    if (m_debug.fractionalEnabled) {
        visualizeFractional(viewport, scissorRegion, renderContext);
    }

    vbo->unbindArrays();

    setBlendEnabled(false);

    if (renderContext.hardwareClipping) {
        glDisable(GL_SCISSOR_TEST);
    }
    return true;
}

void ItemRendererOpenGL::visualizeFractional(const RenderViewport &viewport, const Region &logicalRegion, const RenderContext &renderContext)
{
    if (!m_debug.fractionalShader) {
        m_debug.fractionalShader = ShaderManager::instance()->generateShaderFromFile(
            ShaderTrait::MapTexture,
            QStringLiteral(":/scene/opengl/shaders/debug_fractional.vert"),
            QStringLiteral(":/scene/opengl/shaders/debug_fractional.frag"));
    }

    if (!m_debug.fractionalShader) {
        return;
    }

    ShaderBinder debugShaderBinder(m_debug.fractionalShader.get());
    m_debug.fractionalShader->setUniform("fractionalPrecision", 0.01f);

    auto screenSize = viewport.renderRect().size() * viewport.scale();
    m_debug.fractionalShader->setUniform("screenSize", QVector2D(float(screenSize.width()), float(screenSize.height())));

    GLVertexBuffer *vbo = GLVertexBuffer::streamingBuffer();

    for (int i = 0; i < renderContext.renderNodes.count(); i++) {
        const RenderNode &renderNode = renderContext.renderNodes[i];

        setBlendEnabled(true);

        QVector2D size;
        if (renderNode.texture) {
            size = QVector2D(renderNode.texture->width(), renderNode.texture->height());
        }

        m_debug.fractionalShader->setUniform("geometrySize", size);
        m_debug.fractionalShader->setUniform(GLShader::Mat4Uniform::ModelViewProjectionMatrix, renderContext.projectionMatrix * renderNode.transformMatrix);

        vbo->draw(logicalRegion, GL_TRIANGLES, renderNode.firstVertex,
                  renderNode.vertexCount, renderContext.hardwareClipping);
    }
}

void ItemRendererOpenGL::setLayerDebugging(bool enable)
{
    m_debug.layerEnabled = enable;
}

EglContext *ItemRendererOpenGL::context() const
{
    return m_context.get();
}

} // namespace KWin
