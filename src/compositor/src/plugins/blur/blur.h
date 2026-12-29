/*
    SPDX-FileCopyrightText: 2010 Fredrik Höglund <fredrik@kde.org>
    SPDX-FileCopyrightText: 2018 Alex Nemeth <alex.nemeth329@gmail.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include "scene/borderradius.h"

#include "effect/effect.h"
#include "opengl/glutils.h"
#include "scene/item.h"

#include <QList>
#include <QTimer>

#include <unordered_map>

namespace KWin
{

class BackgroundEffectItem;
class Window;

struct BlurRenderData
{
    /// Temporary render targets needed for the Dual Kawase algorithm, the first texture
    /// contains not blurred background behind the window, it's cached.
    std::vector<std::unique_ptr<GLTexture>> textures;
    std::vector<std::unique_ptr<GLFramebuffer>> framebuffers;
    std::unique_ptr<GLTexture> contrastBackdrop;
    QByteArrayView terminalContrastStatus;
    Rect liquidCaptureRect;
    Region liquidSourceCoverage;
    Region liquidDestinationCoverage;
    bool liquidCaptureComplete = false;

    void resetLiquidCapture(const Rect &capture = {})
    {
        liquidCaptureRect = capture;
        liquidSourceCoverage = {};
        liquidDestinationCoverage = {};
        liquidCaptureComplete = false;
    }

    void recordLiquidBlit(const Rect &source, const Rect &destination, bool copied)
    {
        if (copied) {
            liquidSourceCoverage |= source;
            liquidDestinationCoverage |= destination;
        } else {
            liquidSourceCoverage -= source;
            liquidDestinationCoverage -= destination;
            liquidCaptureComplete = false;
        }
    }

    bool hasLiquidCapture(const Rect &destination)
    {
        if (!liquidCaptureComplete) {
            liquidCaptureComplete = liquidSourceCoverage.contains(liquidCaptureRect)
                && liquidDestinationCoverage.contains(destination);
        }
        return liquidCaptureComplete;
    }
};

struct BlurEffectData
{
    /// The region that should be blurred behind the window
    std::optional<RegionF> content;

    /// The region that should be blurred behind the frame
    std::optional<RegionF> frame;

    /**
     * The render data per render view, as they can have different
     *  color spaces and even different windows on them
     */
    std::unordered_map<RenderView *, BlurRenderData> render;
    std::unique_ptr<QTimer> minimizedRenderCacheTimer;

    std::unique_ptr<BackgroundEffectItem> blurItem;
    RegionF liquidMask;
    std::optional<BorderRadius> liquidMaskCorners;
    bool liquidPassReported = false;
};

class BlurEffect : public KWin::Effect
{
    Q_OBJECT

public:
    BlurEffect();
    ~BlurEffect() override;

    static bool supported();
    static bool enabledByDefault();

    void reconfigure(ReconfigureFlags flags) override;
    void prePaintScreen(ScreenPrePaintData &data) override;
    bool drawWindow(const RenderTarget &renderTarget, const RenderViewport &viewport, EffectWindow *w, int mask, const Region &deviceRegion, WindowPaintData &data) override;

    bool provides(Feature feature) override;
    bool isActive() const override;

    int requestedEffectChainPosition() const override
    {
        return 20;
    }

    bool eventFilter(QObject *watched, QEvent *event) override;

    bool blocksDirectScanout() const override;

public Q_SLOTS:
    void slotWindowAdded(KWin::EffectWindow *w);
    void slotWindowDeleted(KWin::EffectWindow *w);
    void slotViewRemoved(KWin::RenderView *view);
#if KWIN_BUILD_X11
    void slotPropertyNotify(KWin::EffectWindow *w, long atom);
#endif
    void setupDecorationConnections(EffectWindow *w);

private Q_SLOTS:
    void setLiquidThemePreview(const QString &theme);
    void setPanelAppearance(const QByteArray &appearance);

private:
    struct PanelBlur {
        int strength = 5;
        int material = 0;
        int refraction = 50;
        int highlight = 50;
        bool operator==(const PanelBlur &) const = default;
    };

    void watchPanelAppearance();
    const PanelBlur *panelBlur(const Window *window) const;
    const PanelBlur *appearanceBlur(const Window *window) const;
    int repaintPadding(const Window *window) const;
    void initBlurStrengthValues();
    RegionF blurRegion(EffectWindow *w) const;
    RegionF decorationBlurRegion(const EffectWindow *w) const;
    bool decorationSupportsBlurBehind(const EffectWindow *w) const;
    bool shouldBlur(const EffectWindow *w, int mask, const WindowPaintData &data) const;
    void updateBlurRegion(EffectWindow *w);
    void scheduleMinimizedRenderCacheRelease(EffectWindow *w, BlurEffectData &data);
    void updateGlassMode();
    void watchLiquidThemePreview();
    void fetchLiquidThemePreview(const QString &owner);
    bool usesLightGlassBlur(const Window *window) const;
    void blur(const RenderTarget &renderTarget, const RenderViewport &viewport, EffectWindow *w, int mask, const Region &deviceRegion, WindowPaintData &data);
    GLTexture *ensureNoiseTexture();

private:
    struct
    {
        std::unique_ptr<GLShader> shader;
        int mvpMatrixLocation;
        int colorMatrixLocation;
        int offsetLocation;
        int halfpixelLocation;
    } m_onscreenPass;

    struct RoundedOnscreenPass
    {
        std::unique_ptr<GLShader> shader;
        int mvpMatrixLocation;
        int colorMatrixLocation;
        int offsetLocation;
        int halfpixelLocation;
        int boxLocation;
        int cornerRadiusLocation;
        int lensLocation;
        int sampleStepLocation;
        int clipCornersLocation;
        int opacityLocation;
    };
    RoundedOnscreenPass m_roundedOnscreenPass;
    RoundedOnscreenPass m_liquidOnscreenPass;

    struct
    {
        std::unique_ptr<GLShader> shader;
        int mvpMatrixLocation;
        int offsetLocation;
        int halfpixelLocation;
    } m_downsamplePass;

    struct
    {
        std::unique_ptr<GLShader> shader;
        int mvpMatrixLocation;
        int offsetLocation;
        int halfpixelLocation;
    } m_upsamplePass;

    struct
    {
        std::unique_ptr<GLShader> shader;
        int mvpMatrixLocation;
        int noiseTextureSizeLocation;

        std::unique_ptr<GLTexture> noiseTexture;
        qreal noiseTextureScale = 1.0;
        int noiseTextureStength = 0;
    } m_noisePass;

    bool m_valid = false;
    bool m_chengyuGlass = false;
    bool m_macTahoeGlass = false;
    bool m_suppressRoundedLens = false;
    bool m_liquidEdge = false;
    bool m_liquidThemePreview = false;
    quint64 m_liquidPreviewRevision = 0;
#if KWIN_BUILD_X11
    long net_wm_blur_region = 0;
#endif
    RenderView *m_currentView = nullptr;

    QMatrix4x4 m_colorMatrix;
    size_t m_iterationCount; // number of times the texture will be downsized to half size
    int m_offset;
    int m_expandSize;
    int m_noiseStrength;

    struct OffsetStruct
    {
        float minOffset;
        float maxOffset;
        int expandSize;
    };

    QList<OffsetStruct> blurOffsets;

    struct BlurValuesStruct
    {
        int iteration;
        float offset;
    };

    QList<BlurValuesStruct> blurStrengthValues;
    PanelBlur m_topBarBlur;
    PanelBlur m_dockBlur;
    PanelBlur m_sharedBlur;

    QMap<EffectWindow *, QMetaObject::Connection> windowBlurChangedConnections;
    std::unordered_map<EffectWindow *, BlurEffectData> m_windows;
};

inline bool BlurEffect::provides(Effect::Feature feature)
{
    if (feature == Blur) {
        return true;
    }
    return KWin::Effect::provides(feature);
}

} // namespace KWin
