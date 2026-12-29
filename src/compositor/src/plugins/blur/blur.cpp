/*
    SPDX-FileCopyrightText: 2010 Fredrik Höglund <fredrik@kde.org>
    SPDX-FileCopyrightText: 2011 Philipp Knechtges <philipp-dev@knechtges.com>
    SPDX-FileCopyrightText: 2018 Alex Nemeth <alex.nemeth329@gmail.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "blur.h"
// KConfigSkeleton
#include "blurconfig.h"

#include "core/backendoutput.h"
#include "core/rendertarget.h"
#include "core/renderviewport.h"
#include "effect/effecthandler.h"
#include "opengl/glplatform.h"
#include "scene/backgroundeffectitem.h"
#include "scene/decorationitem.h"
#include "scene/scene.h"
#include "scene/glasscontrast.h"
#include <QScopedValueRollback>
#include "scene/surfaceitem.h"
#include "scene/windowitem.h"
#include "wayland/backgroundeffect_v1.h"
#include "wayland/display.h"
#include "wayland/surface.h"
#include "wayland_server.h"
#include "window.h"

#if KWIN_BUILD_X11
#include "utils/xcbutils.h"
#include "x11window.h"
#endif

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QFile>
#include <QGuiApplication>
#include <QMatrix4x4>
#include <QScreen>
#include <QTime>
#include <QTimer>
#include <QWindow>
#include <algorithm>
#include <array>
#include <cmath> // for ceil()
#include <cstdlib>
#include <utility>

#include <KConfigGroup>
#include <KSharedConfig>

#include <KDecoration3/Decoration>

#include "../../../../common/glass/glassprofilewatcher.h"
#include "../../../../common/glass/material.h"
#include "../../../../common/settings/panelappearance.h"

Q_LOGGING_CATEGORY(KWIN_BLUR, "kwin_effect_blur", QtWarningMsg)

static void ensureResources()
{
    // Must initialize resources manually because the effect is a static lib.
    Q_INIT_RESOURCE(blur);
}

namespace KWin
{

static const QByteArray s_blurAtomName = QByteArrayLiteral("_KDE_NET_WM_BLUR_BEHIND_REGION");
static constexpr int glassRepaintPadding = 10;
static constexpr std::chrono::seconds minimizedRenderCacheTimeout{5};

static bool isPlasmaShell(const Window *window)
{
    const QString appId = window->resourceClass();
    return appId == u"plasmashell" || appId == u"org.kde.plasmashell";
}

bool BlurEffect::usesLightGlassBlur(const Window *window) const
{
    if (m_chengyuGlass) {
        return false;
    }
    if (m_macTahoeGlass && (window->isDock() || window->isAppletPopup()) && isPlasmaShell(window)) {
        return true;
    }
    if (window->isNotification() || window->isCriticalNotification()) {
        return true;
    }

    for (auto *owner = window; owner; owner = owner->transientFor()) {
        if (!owner->isPopupWindow()) {
            return owner != window && owner->isDesktop();
        }
    }
    return false;
}

static bool isChengyuSettingsSurface(const Window *window)
{
    const QString appId = window->resourceClass();
    return appId == u"systemsettings" || appId == u"org.kde.systemsettings"
        || isPlasmaShell(window);
}

static bool isKonsoleMainWindow(const Window *window)
{
    const auto app = window->resourceClass();
    return (app == u"konsole" || app == u"org.kde.konsole")
        && window->isNormalWindow() && !window->isPopupWindow() && !window->isDeleted();
}

struct TerminalContrastProfile {
    QColor ink;
    QColor base;
    qreal coverage;

    bool operator==(const TerminalContrastProfile &) const = default;
};

static std::optional<TerminalContrastProfile> terminalContrastProfile()
{
    const auto profile = Chengyu::liveGlassProfile();
    const auto ink = profile.value(QStringLiteral("textColor")).value<QColor>();
    const auto base = profile.value(QStringLiteral("baseColor")).value<QColor>();
    const auto coverage = Chengyu::adjustedGlassOpacity(profile, 0);
    if (!profile.value(QStringLiteral("automaticContrast"), 1).toBool() || coverage >= 0.55 || !ink.isValid() || !base.isValid()) {
        return std::nullopt;
    }
    return TerminalContrastProfile{ink, base, coverage};
}

static bool isChengyuGlassSurface(const Window *window)
{
    const auto *effectWindow = window->effectWindow();
    const auto *internal = effectWindow ? effectWindow->internalWindow() : nullptr;
    if (internal && internal->property("_chengyuGlassWindow").toBool()) {
        return true;
    }
    // The suite style owns these clients' glass, identified by their existing desktop IDs.
    // Wayland popups can have only a parent identity, and X11 often reports a short class.
    constexpr std::array<QStringView, 8> suiteClients{u"dolphin", u"gwenview", u"okular", u"spectacle", u"partitionmanager",
                                                      u"plasma-systemmonitor", u"kup-filedigger", u"kup-purger"};
    const bool popup = window->isPopupWindow();
    for (auto *owner = window; owner; owner = owner->isPopupWindow() ? owner->transientFor() : nullptr) {
        const auto app = owner->resourceClass();
        const auto id = QStringView(app).startsWith(u"org.kde.") ? QStringView(app).sliced(8) : QStringView(app);
        // Konsole's main window uses the active profile's blur request. Its menus use the desktop style.
        if (app == u"org.chengyu.welcome" || app == u"chengyu-welcome" || isChengyuSettingsSurface(owner)
            || std::ranges::find(suiteClients, id) != suiteClients.end() || (popup && id == u"konsole")) {
            return true;
        }
    }
    return false;
}


static std::optional<BorderRadius> liquidMaskCorners(const RegionF &shape)
{
    const RectF bounds = shape.boundingRect();
    const auto missing = RegionF(bounds) - shape;
    if (missing.isEmpty()) {
        return BorderRadius{};
    }
    // A rounded rectangle can lose pixels only in its corner tiles. Each cutout
    // must grow monotonically toward its outer corner, excluding holes and islands.
    const qreal limit = std::min(bounds.width(), bounds.height()) * 0.5;
    if (missing.rects().size() > 128 || limit <= 0) {
        return std::nullopt;
    }
    const std::array anchors{bounds.topLeft(), bounds.topRight(), bounds.bottomRight(), bounds.bottomLeft()};
    const std::array<QPointF, 4> directions{{{1, 1}, {-1, 1}, {-1, -1}, {1, -1}}};
    std::array<qreal, 4> radii{};
    for (const auto &cut : missing.rects()) {
        bool matched = false;
        for (size_t i = 0; i < anchors.size(); ++i) {
            const auto origin = anchors[i];
            const auto direction = directions[i];
            const RectF tile = RectF(origin, origin + direction * limit).normalized();
            if (!tile.contains(cut)) {
                continue;
            }
            const QPointF far(direction.x() > 0 ? cut.right() : cut.left(),
                              direction.y() > 0 ? cut.bottom() : cut.top());
            const RectF anchored = RectF(origin, far).normalized();
            if (!missing.contains(anchored)) {
                return std::nullopt;
            }
            radii[i] = std::max({radii[i], anchored.width(), anchored.height()});
            matched = true;
            break;
        }
        if (!matched) {
            return std::nullopt;
        }
    }
    return BorderRadius(radii[0], radii[1], radii[2], radii[3]);
}

static Region snappedBlitRegion(const RenderViewport &viewport, const Region &damage,
                               const Rect &logicalBounds, const Rect &deviceBounds)
{
    if (damage.contains(deviceBounds)) {
        return Region(logicalBounds);
    }

    // Invert the exact mapping used by blitFromRenderTarget: round(logical * scale)
    // and then apply the untransformed render target offset. Inverting the
    // unsnapped viewport can discard a complete texel column at fractional scale.
    const auto offset = viewport.renderOffset() - viewport.scaledRenderRect().topLeft();
    const qreal scale = viewport.scale();
    // Division can round a half-pixel tie across the logical endpoint.
    const auto lower = [scale](int device) {
        const int edge = std::ceil((device - 0.5) / scale);
        if (std::round((edge - 1) * scale) >= device) {
            return edge - 1;
        }
        return std::round(edge * scale) < device ? edge + 1 : edge;
    };
    const auto upper = [scale](int device) {
        const int edge = std::floor((device + 0.5) / scale);
        if (std::round((edge + 1) * scale) <= device) {
            return edge + 1;
        }
        return std::round(edge * scale) > device ? edge - 1 : edge;
    };

    Region result;
    const auto clipped = damage & deviceBounds;
    for (const Rect &device : clipped.rects()) {
        const Rect local = device.translated(-offset);
        const Rect logical(QPoint(lower(local.left()), lower(local.top())),
                           QPoint(upper(local.right()), upper(local.bottom())));
        if (!logical.isEmpty()) {
            result |= logical & logicalBounds;
        }
    }
    return result;
}

static QMatrix4x4 colorTransformMatrix(qreal saturation, qreal contrast)
{
    QMatrix4x4 saturationMatrix;
    QMatrix4x4 contrastMatrix;

    if (!qFuzzyCompare(saturation, 1.0)) {
        const qreal rval = (1.0 - saturation) * 0.2126;
        const qreal gval = (1.0 - saturation) * 0.7152;
        const qreal bval = (1.0 - saturation) * 0.0722;

        saturationMatrix = QMatrix4x4(rval + saturation, rval, rval, 0.0,
                                      gval, gval + saturation, gval, 0.0,
                                      bval, bval, bval + saturation, 0.0,
                                      0.0, 0.0, 0.0, 1.0);
    }

    if (!qFuzzyCompare(contrast, 1.0)) {
        const float transl = (1.0 - contrast) / 2.0;

        contrastMatrix = QMatrix4x4(contrast, 0.0, 0.0, 0.0,
                                    0.0, contrast, 0.0, 0.0,
                                    0.0, 0.0, contrast, 0.0,
                                    transl, transl, transl, 1.0);
    }

    return contrastMatrix * saturationMatrix;
}

BlurEffect::BlurEffect()
{
    BlurConfig::instance(effects->config());
    ensureResources();

    m_onscreenPass.shader = ShaderManager::instance()->generateShaderFromFile(ShaderTrait::MapTexture,
                                                                              QStringLiteral(":/effects/blur/shaders/vertex.vert"),
                                                                              QStringLiteral(":/effects/blur/shaders/onscreen.frag"));
    if (!m_onscreenPass.shader) {
        qCWarning(KWIN_BLUR) << "Failed to load onscreen pass shader";
        return;
    } else {
        m_onscreenPass.mvpMatrixLocation = m_onscreenPass.shader->uniformLocation("modelViewProjectionMatrix");
        m_onscreenPass.colorMatrixLocation = m_onscreenPass.shader->uniformLocation("colorMatrix");
        m_onscreenPass.offsetLocation = m_onscreenPass.shader->uniformLocation("offset");
        m_onscreenPass.halfpixelLocation = m_onscreenPass.shader->uniformLocation("halfpixel");
    }

    const auto roundedVertex = QStringLiteral(":/effects/blur/shaders/onscreen_rounded.vert");
    const auto roundedFragment = QStringLiteral(":/effects/blur/shaders/onscreen_rounded.frag");
    const auto configureRoundedPass = [](RoundedOnscreenPass &pass, const char *lensUniform) {
        pass.mvpMatrixLocation = pass.shader->uniformLocation("modelViewProjectionMatrix");
        pass.colorMatrixLocation = pass.shader->uniformLocation("colorMatrix");
        pass.offsetLocation = pass.shader->uniformLocation("offset");
        pass.halfpixelLocation = pass.shader->uniformLocation("halfpixel");
        pass.boxLocation = pass.shader->uniformLocation("box");
        pass.cornerRadiusLocation = pass.shader->uniformLocation("cornerRadius");
        pass.lensLocation = pass.shader->uniformLocation(lensUniform);
        pass.opacityLocation = pass.shader->uniformLocation("opacity");
    };
    auto *shaderManager = ShaderManager::instance();
    m_roundedOnscreenPass.shader = shaderManager->generateShaderFromFile(ShaderTrait::MapTexture, roundedVertex, roundedFragment);
    if (!m_roundedOnscreenPass.shader) {
        qCWarning(KWIN_BLUR) << "Failed to load onscreen pass shader";
        return;
    }
    configureRoundedPass(m_roundedOnscreenPass, "lensWidth");

    if (Chengyu::liquidEdgeConfigured() && !effects->openglContext()->isSoftwareRenderer()) {
        QFile vertexFile(roundedVertex);
        QFile fragmentFile(roundedFragment);
        if (vertexFile.open(QIODevice::ReadOnly) && fragmentFile.open(QIODevice::ReadOnly)) {
            m_liquidOnscreenPass.shader = shaderManager->generateCustomShader(
                ShaderTrait::MapTexture, vertexFile.readAll(), "#define CHENGYU_LIQUID_EDGE\n" + fragmentFile.readAll());
        }
        if (m_liquidOnscreenPass.shader) {
            configureRoundedPass(m_liquidOnscreenPass, "lens");
            m_liquidOnscreenPass.sampleStepLocation = m_liquidOnscreenPass.shader->uniformLocation("sampleStep");
            m_liquidOnscreenPass.clipCornersLocation = m_liquidOnscreenPass.shader->uniformLocation("clipCorners");
        } else {
            qCWarning(KWIN_BLUR) << "Failed to load the optional liquid edge shader; using standard blur";
        }
    }

    m_downsamplePass.shader = ShaderManager::instance()->generateShaderFromFile(ShaderTrait::MapTexture,
                                                                                QStringLiteral(":/effects/blur/shaders/vertex.vert"),
                                                                                QStringLiteral(":/effects/blur/shaders/downsample.frag"));
    if (!m_downsamplePass.shader) {
        qCWarning(KWIN_BLUR) << "Failed to load downsampling pass shader";
        return;
    } else {
        m_downsamplePass.mvpMatrixLocation = m_downsamplePass.shader->uniformLocation("modelViewProjectionMatrix");
        m_downsamplePass.offsetLocation = m_downsamplePass.shader->uniformLocation("offset");
        m_downsamplePass.halfpixelLocation = m_downsamplePass.shader->uniformLocation("halfpixel");
    }

    m_upsamplePass.shader = ShaderManager::instance()->generateShaderFromFile(ShaderTrait::MapTexture,
                                                                              QStringLiteral(":/effects/blur/shaders/vertex.vert"),
                                                                              QStringLiteral(":/effects/blur/shaders/upsample.frag"));
    if (!m_upsamplePass.shader) {
        qCWarning(KWIN_BLUR) << "Failed to load upsampling pass shader";
        return;
    } else {
        m_upsamplePass.mvpMatrixLocation = m_upsamplePass.shader->uniformLocation("modelViewProjectionMatrix");
        m_upsamplePass.offsetLocation = m_upsamplePass.shader->uniformLocation("offset");
        m_upsamplePass.halfpixelLocation = m_upsamplePass.shader->uniformLocation("halfpixel");
    }

    m_noisePass.shader = ShaderManager::instance()->generateShaderFromFile(ShaderTrait::MapTexture,
                                                                           QStringLiteral(":/effects/blur/shaders/vertex.vert"),
                                                                           QStringLiteral(":/effects/blur/shaders/noise.frag"));
    if (!m_noisePass.shader) {
        qCWarning(KWIN_BLUR) << "Failed to load noise pass shader";
        return;
    } else {
        m_noisePass.mvpMatrixLocation = m_noisePass.shader->uniformLocation("modelViewProjectionMatrix");
        m_noisePass.noiseTextureSizeLocation = m_noisePass.shader->uniformLocation("noiseTextureSize");
    }

    initBlurStrengthValues();
    reconfigure(ReconfigureAll);

    const auto watcher = KConfigWatcher::create(KSharedConfig::openConfig(QStringLiteral("plasmarc")));
    connect(watcher.get(), &KConfigWatcher::configChanged, this, [this, watcher](const KConfigGroup &group) {
        if (group.name() == u"Theme") {
            updateGlassMode();
            effects->addRepaintFull();
        }
    });

#if KWIN_BUILD_X11
    if (effects->xcbConnection()) {
        net_wm_blur_region = effects->announceSupportProperty(s_blurAtomName, this);
    }
#endif

    waylandServer()->backgroundEffectManager()->addBlurCapability();

    connect(effects, &EffectsHandler::windowAdded, this, &BlurEffect::slotWindowAdded);
    connect(effects, &EffectsHandler::windowDeleted, this, &BlurEffect::slotWindowDeleted);
    connect(effects, &EffectsHandler::viewRemoved, this, &BlurEffect::slotViewRemoved);
#if KWIN_BUILD_X11
    connect(effects, &EffectsHandler::propertyNotify, this, &BlurEffect::slotPropertyNotify);
    connect(effects, &EffectsHandler::xcbConnectionChanged, this, [this]() {
        net_wm_blur_region = effects->announceSupportProperty(s_blurAtomName, this);
    });
#endif

    // Fetch the blur regions for all windows
    const auto stackingOrder = effects->stackingOrder();
    for (EffectWindow *window : stackingOrder) {
        slotWindowAdded(window);
    }

    m_valid = true;
    if (Chengyu::isSession() || Chengyu::liquidEdgeConfigured()) {
        const auto colors = KConfigWatcher::create(KSharedConfig::openConfig(QStringLiteral("kdeglobals")));
        connect(colors.get(), &KConfigWatcher::configChanged, this, [this, colors](const KConfigGroup &group, const QByteArrayList &keys) {
            if (group.name() == u"General" && keys.contains(QByteArrayLiteral("ColorScheme"))) {
                updateGlassMode();
                effects->addRepaintFull();
            }
        });
    }
    if (Chengyu::isSession()) {
        auto *profileWatcher = Chengyu::GlassProfileWatcher::instance();
        connect(profileWatcher, &Chengyu::GlassProfileWatcher::changed, this,
                [this, previous = terminalContrastProfile()]() mutable {
            const auto current = terminalContrastProfile();
            if (std::exchange(previous, current) == current || !m_chengyuGlass || !Chengyu::isGlass(Chengyu::plasmaTheme())) {
                return;
            }
            for (const auto &[window, data] : m_windows) {
                if (isKonsoleMainWindow(window->window())) {
                    window->addRepaintFull();
                }
            }
        });
        watchPanelAppearance();
        if (m_liquidOnscreenPass.shader) {
            watchLiquidThemePreview();
        }
    }
}

BlurEffect::~BlurEffect()
{
    waylandServer()->backgroundEffectManager()->removeBlurCapability();
}

void BlurEffect::initBlurStrengthValues()
{
    // This function creates an array of blur strength values that are evenly distributed

    // The range of the slider on the blur settings UI
    int numOfBlurSteps = 15;
    int remainingSteps = numOfBlurSteps;

    /*
     * Explanation for these numbers:
     *
     * The texture blur amount depends on the downsampling iterations and the offset value.
     * By changing the offset we can alter the blur amount without relying on further downsampling.
     * But there is a minimum and maximum value of offset per downsample iteration before we
     * get artifacts.
     *
     * The minOffset variable is the minimum offset value for an iteration before we
     * get blocky artifacts because of the downsampling.
     *
     * The maxOffset value is the maximum offset value for an iteration before we
     * get diagonal line artifacts because of the nature of the dual kawase blur algorithm.
     *
     * The expandSize value is the minimum value for an iteration before we reach the end
     * of a texture in the shader and sample outside of the area that was copied into the
     * texture from the screen.
     */

    // {minOffset, maxOffset, expandSize}
    blurOffsets.append({1.0, 2.0, 10}); // Down sample size / 2
    blurOffsets.append({2.0, 3.0, 20}); // Down sample size / 4
    blurOffsets.append({2.0, 5.0, 50}); // Down sample size / 8
    blurOffsets.append({3.0, 8.0, 150}); // Down sample size / 16
    // blurOffsets.append({5.0, 10.0, 400}); // Down sample size / 32
    // blurOffsets.append({7.0, ?.0});       // Down sample size / 64

    float offsetSum = 0;

    for (int i = 0; i < blurOffsets.size(); i++) {
        offsetSum += blurOffsets[i].maxOffset - blurOffsets[i].minOffset;
    }

    for (int i = 0; i < blurOffsets.size(); i++) {
        int iterationNumber = std::ceil((blurOffsets[i].maxOffset - blurOffsets[i].minOffset) / offsetSum * numOfBlurSteps);
        remainingSteps -= iterationNumber;

        if (remainingSteps < 0) {
            iterationNumber += remainingSteps;
        }

        float offsetDifference = blurOffsets[i].maxOffset - blurOffsets[i].minOffset;

        for (int j = 1; j <= iterationNumber; j++) {
            // {iteration, offset}
            blurStrengthValues.append({i + 1, blurOffsets[i].minOffset + (offsetDifference / iterationNumber) * j});
        }
    }
}

void BlurEffect::reconfigure(ReconfigureFlags flags)
{
    BlurConfig::self()->read();

    m_noiseStrength = BlurConfig::noiseStrength();
    m_colorMatrix = colorTransformMatrix(BlurConfig::saturation() / 100.0, 1.0);
    updateGlassMode();

    // Update all windows for the blur to take effect
    effects->addRepaintFull();
}

void BlurEffect::updateGlassMode()
{
    const auto theme = Chengyu::plasmaTheme();
    m_chengyuGlass = Chengyu::isSession() && Chengyu::isGlass(theme);
    const auto &strength = blurStrengthValues[BlurConfig::blurStrength() - 1];
    m_iterationCount = strength.iteration;
    m_offset = strength.offset;
    m_expandSize = blurOffsets[m_iterationCount - 1].expandSize;
    m_macTahoeGlass = Chengyu::isMacTahoeGlass(theme);
    m_suppressRoundedLens = Chengyu::isLiquidEdgeTheme(theme) && Chengyu::highContrastColorScheme();
    m_liquidEdge = m_liquidOnscreenPass.shader && !m_liquidThemePreview && Chengyu::isLiquidEdgeTheme(theme) && !m_suppressRoundedLens;
    for (auto &[window, data] : m_windows) {
        data.blurItem->setPixelsToExpandRepaintsBelowOpaqueRegions(repaintPadding(window->window()));
        data.blurItem->setReadsBehindOpaqueRegion(m_chengyuGlass && data.content.has_value() && isChengyuSettingsSurface(window->window()));
    }
}

void BlurEffect::watchPanelAppearance()
{
    auto bus = QDBusConnection::sessionBus();
    const auto service = QStringLiteral("org.kde.plasmashell");
    auto *watcher = new QDBusServiceWatcher(service, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, [this] {
        setPanelAppearance({});
    });
    bus.connect(service, QStringLiteral("/PlasmaShell"), QStringLiteral("org.kde.PlasmaShell"),
                       QStringLiteral("chengyuPanelRenderingChanged"), this, SLOT(setPanelAppearance(QByteArray)));
    setPanelAppearance({});
}

void BlurEffect::setPanelAppearance(const QByteArray &appearance)
{
    if (appearance.isEmpty()) {
        Chengyu::panelAppearanceConfig().config()->reparseConfiguration();
    }
    const auto values = appearance.isEmpty() ? Chengyu::savedPanelAppearances() : Chengyu::decodePanelAppearances(appearance);
    if (values.isEmpty()) {
        return;
    }
    const auto read = [](const QVariantMap &panel) {
        return PanelBlur{panel.value(QStringLiteral("blur")).toInt(), panel.value(QStringLiteral("material")).toInt(),
                         panel.value(QStringLiteral("refraction")).toInt(), panel.value(QStringLiteral("highlight")).toInt()};
    };
    const auto top = read(Chengyu::resolvedPanelAppearance(values, false));
    const auto dock = read(Chengyu::resolvedPanelAppearance(values, true));
    const auto shared = read(values.value(QStringLiteral("glass")).toMap());
    if (top == m_topBarBlur && dock == m_dockBlur && shared == m_sharedBlur) {
        return;
    }
    m_topBarBlur = top;
    m_dockBlur = dock;
    m_sharedBlur = shared;
    for (auto &[window, data] : m_windows) {
        if (appearanceBlur(window->window())) {
            data.blurItem->setPixelsToExpandRepaintsBelowOpaqueRegions(repaintPadding(window->window()));
        }
    }
    effects->addRepaintFull();
}

const BlurEffect::PanelBlur *BlurEffect::panelBlur(const Window *window) const
{
    if ((!m_chengyuGlass && !m_macTahoeGlass) || !window->isDock() || window->isDeleted()) {
        return nullptr;
    }
    const auto role = window->property("chengyuPanelRole").toString();
    if (role == u"topBar") {
        return &m_topBarBlur;
    }
    return role == u"dock" ? &m_dockBlur : nullptr;
}

const BlurEffect::PanelBlur *BlurEffect::appearanceBlur(const Window *window) const
{
    if (const auto *panel = panelBlur(window)) {
        return panel;
    }
    return m_chengyuGlass && isChengyuGlassSurface(window) ? &m_sharedBlur : nullptr;
}

int BlurEffect::repaintPadding(const Window *window) const
{
    if (const auto *panel = appearanceBlur(window); panel && panel->strength > 0) {
        return blurOffsets[blurStrengthValues[panel->strength - 1].iteration - 1].expandSize;
    }
    return usesLightGlassBlur(window) ? glassRepaintPadding : m_expandSize;
}

void BlurEffect::watchLiquidThemePreview()
{
    auto bus = QDBusConnection::sessionBus();
    const QString service = QStringLiteral("org.kde.plasmashell");
    auto *watcher = new QDBusServiceWatcher(service, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, [this](const QString &, const QString &, const QString &owner) {
        setLiquidThemePreview({});
        if (!owner.isEmpty()) {
            fetchLiquidThemePreview(owner);
        }
    });
    bus.connect(service, QStringLiteral("/PlasmaShell"), QStringLiteral("org.kde.PlasmaShell"),
                QStringLiteral("chengyuThemePreviewChanged"), this, SLOT(setLiquidThemePreview(QString)));
    fetchLiquidThemePreview(service);
}

void BlurEffect::fetchLiquidThemePreview(const QString &owner)
{
    auto request = QDBusMessage::createMethodCall(owner, QStringLiteral("/PlasmaShell"), QStringLiteral("org.kde.PlasmaShell"),
                                                  QStringLiteral("chengyuThemePreview"));
    request.setAutoStartService(false);
    auto *pending = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(request, 1500), this);
    connect(pending, &QDBusPendingCallWatcher::finished, this, [this, revision = m_liquidPreviewRevision](QDBusPendingCallWatcher *call) {
        const QDBusPendingReply<QString> reply = *call;
        call->deleteLater();
        if (!reply.isError() && revision == m_liquidPreviewRevision) {
            setLiquidThemePreview(reply.value());
        }
    });
}

void BlurEffect::setLiquidThemePreview(const QString &theme)
{
    ++m_liquidPreviewRevision;
    const bool previewing = Chengyu::isPanelTheme(theme);
    if (m_liquidThemePreview != previewing) {
        m_liquidThemePreview = previewing;
        updateGlassMode();
        effects->addRepaintFull();
    }
}

void BlurEffect::updateBlurRegion(EffectWindow *w)
{
    // The surface request can disappear during close. Keep its last valid mask until the fade ends.
    if (m_liquidEdge && w->window()->isDeleted() && m_windows.contains(w)
        && (!m_chengyuGlass || appearanceBlur(w->window()))) {
        return;
    }

    std::optional<RegionF> content;
    std::optional<RegionF> frame;

#if KWIN_BUILD_X11
    if (net_wm_blur_region != XCB_ATOM_NONE) {
        if (const auto x11Window = qobject_cast<X11Window *>(w->window())) {
            Xcb::Property wmBlurRegionProperty(false, x11Window->window(), net_wm_blur_region, XCB_ATOM_CARDINAL, 0, 32768);
            if (const auto cardinals = wmBlurRegionProperty.array<uint32_t>()) {
                if (cardinals->size() == 0 || cardinals->size() == 1) {
                    // It means blur background behind whole window.
                    content = RegionF();
                } else if (cardinals->size() % 4 == 0) {
                    RegionF region;
                    for (uint i = 0; i < cardinals->size();) {
                        const int x = (*cardinals)[i++];
                        const int y = (*cardinals)[i++];
                        const int w = (*cardinals)[i++];
                        const int h = (*cardinals)[i++];
                        region += Xcb::fromXNative(Rect(x, y, w, h));
                    }
                    content = region;
                }
            }
        }
    }
#endif

    if (SurfaceInterface *surface = w->surface()) {
        if (!surface->blurRegion().isEmpty()) {
            content = surface->blurRegion();
        }
    }

    if (auto internal = w->internalWindow()) {
        const auto property = internal->property("kwin_blur");
        if (property.isValid()) {
            content = property.value<RegionF>();
        }
    }

    if (w->decorationHasAlpha() && decorationSupportsBlurBehind(w)) {
        frame = decorationBlurRegion(w);
    }

    if (content.has_value() || frame.has_value()) {
        BlurEffectData &data = m_windows[w];
        data.content = content;
        data.frame = frame;
        if (!data.blurItem) {
            data.blurItem = std::make_unique<BackgroundEffectItem>(w->windowItem());
        }
        data.blurItem->setPixelsToExpandRepaintsBelowOpaqueRegions(repaintPadding(w->window()));
        // The Qt settings surfaces can still advertise their old opaque region while switching material.
        data.blurItem->setReadsBehindOpaqueRegion(m_chengyuGlass && content.has_value() && isChengyuSettingsSurface(w->window()));
        data.blurItem->setEffectBoundingRect(blurRegion(w).boundingRect());
    } else {
        if (auto it = m_windows.find(w); it != m_windows.end()) {
            effects->makeOpenGLContextCurrent();
            m_windows.erase(it);
        }
    }
}

void BlurEffect::slotWindowAdded(EffectWindow *w)
{
    SurfaceInterface *surf = w->surface();

    if (surf) {
        windowBlurChangedConnections[w] = connect(surf, &SurfaceInterface::blurChanged, this, [this, w]() {
            if (w) {
                updateBlurRegion(w);
            }
        });
    }
    if (m_liquidOnscreenPass.shader) {
        connect(w->window(), &Window::frameGeometryChanged, this, [this, w] {
            if (auto it = m_windows.find(w); it != m_windows.end()) {
                // A window can leave a view and return to the same rect without a draw on that view.
                for (auto &[view, render] : it->second.render) {
                    render.resetLiquidCapture();
                }
            }
        });
    }
    if (auto internal = w->internalWindow()) {
        internal->installEventFilter(this);
    }

    setupDecorationConnections(w);
    connect(w, &EffectWindow::windowDecorationChanged, this, [this, w]() {
        setupDecorationConnections(w);
        updateBlurRegion(w);
    });
    connect(w, &EffectWindow::minimizedChanged, this, [this, w]() {
        const auto it = m_windows.find(w);
        if (it == m_windows.end()) {
            return;
        }
        auto &data = it->second;
        if (w->isMinimized()) {
            if (!data.render.empty()) {
                scheduleMinimizedRenderCacheRelease(w, data);
            }
        } else if (data.minimizedRenderCacheTimer) {
            data.minimizedRenderCacheTimer->stop();
            if (data.render.empty()) {
                // Rebuild the backdrop from a complete repaint after releasing its textures.
                w->addRepaintFull();
            }
        }
    });

    updateBlurRegion(w);
}

void BlurEffect::scheduleMinimizedRenderCacheRelease(EffectWindow *w, BlurEffectData &data)
{
    if (!data.minimizedRenderCacheTimer) {
        data.minimizedRenderCacheTimer = std::make_unique<QTimer>();
        auto *timer = data.minimizedRenderCacheTimer.get();
        timer->setSingleShot(true);
        timer->setInterval(minimizedRenderCacheTimeout);
        connect(timer, &QTimer::timeout, this, [this, w]() {
            const auto it = m_windows.find(w);
            if (it != m_windows.end() && w->isMinimized() && !it->second.render.empty() && effects->makeOpenGLContextCurrent()) {
                qCDebug(KWIN_BLUR) << "Releasing blur render targets for minimized window";
                it->second.render.clear();
            }
        });
    }
    data.minimizedRenderCacheTimer->start();
}

void BlurEffect::slotWindowDeleted(EffectWindow *w)
{
    if (auto it = m_windows.find(w); it != m_windows.end()) {
        effects->makeOpenGLContextCurrent();
        m_windows.erase(it);
    }
    if (auto it = windowBlurChangedConnections.find(w); it != windowBlurChangedConnections.end()) {
        disconnect(*it);
        windowBlurChangedConnections.erase(it);
    }
}

void BlurEffect::slotViewRemoved(KWin::RenderView *view)
{
    for (auto &[window, data] : m_windows) {
        if (auto it = data.render.find(view); it != data.render.end()) {
            effects->makeOpenGLContextCurrent();
            data.render.erase(it);
        }
    }
}

#if KWIN_BUILD_X11
void BlurEffect::slotPropertyNotify(EffectWindow *w, long atom)
{
    if (w && atom == net_wm_blur_region && net_wm_blur_region != XCB_ATOM_NONE) {
        updateBlurRegion(w);
    }
}
#endif

void BlurEffect::setupDecorationConnections(EffectWindow *w)
{
    if (!w->decoration()) {
        return;
    }

    connect(w->decoration(), &KDecoration3::Decoration::blurRegionChanged, this, [this, w]() {
        updateBlurRegion(w);
    });
}

bool BlurEffect::eventFilter(QObject *watched, QEvent *event)
{
    auto internal = qobject_cast<QWindow *>(watched);
    if (internal && event->type() == QEvent::DynamicPropertyChange) {
        QDynamicPropertyChangeEvent *pe = static_cast<QDynamicPropertyChangeEvent *>(event);
        if (pe->propertyName() == "kwin_blur") {
            if (auto w = effects->findWindow(internal)) {
                updateBlurRegion(w);
            }
        }
    }
    return false;
}

bool BlurEffect::enabledByDefault()
{
    const auto context = effects->openglContext();
    if (!context || context->isSoftwareRenderer()) {
        return false;
    }
    GLPlatform *gl = context->glPlatform();

    if (gl->isIntel() && gl->chipClass() < SandyBridge) {
        return false;
    }
    if (gl->isPanfrost() && gl->chipClass() <= MaliT8XX) {
        return false;
    }
    // The blur effect works, but is painfully slow (FPS < 5) on Mali and VideoCore
    if (gl->isLima() || gl->isVideoCore4() || gl->isVideoCore3D()) {
        return false;
    }
    return true;
}

bool BlurEffect::supported()
{
    return effects->isOpenGLCompositing();
}

bool BlurEffect::decorationSupportsBlurBehind(const EffectWindow *w) const
{
    return w->decoration() && !w->decoration()->blurRegion().isNull();
}

RegionF BlurEffect::decorationBlurRegion(const EffectWindow *w) const
{
    if (!decorationSupportsBlurBehind(w)) {
        return RegionF();
    }

    RegionF decorationRegion = RegionF(w->decoration()->rect()) - w->contentsRect();
    //! we return only blurred regions that belong to decoration region
    return decorationRegion.intersected(RegionF(w->decoration()->blurRegion()));
}

RegionF BlurEffect::blurRegion(EffectWindow *w) const
{
    RegionF region;

    if (auto it = m_windows.find(w); it != m_windows.end()) {
        const std::optional<RegionF> &content = it->second.content;
        const std::optional<RegionF> &frame = it->second.frame;
        if (content.has_value()) {
            if (content->isEmpty()) {
                // An empty region means that the blur effect should be enabled
                // for the whole window.
                region = w->contentsRect();
            } else if (w->decoration()) {
                region = content->translated(w->contentsRect().topLeft()) & w->contentsRect();
            } else {
                region = *content & w->contentsRect();
            }
            if (frame.has_value()) {
                region += frame.value();
            }
        } else if (frame.has_value()) {
            region = frame.value();
        }
    }

    return region;
}

void BlurEffect::prePaintScreen(ScreenPrePaintData &data)
{
    m_currentView = data.view;

    effects->prePaintScreen(data);
}

bool BlurEffect::shouldBlur(const EffectWindow *w, int mask, const WindowPaintData &data) const
{
    if (effects->activeFullScreenEffect() && !w->data(WindowForceBlurRole).toBool()) {
        return false;
    }

    if (w->isDesktop()) {
        return false;
    }

    bool scaled = !qFuzzyCompare(data.xScale(), 1.0) && !qFuzzyCompare(data.yScale(), 1.0);
    bool translated = data.xTranslation() || data.yTranslation();

    if ((scaled || (translated || (mask & PAINT_WINDOW_TRANSFORMED))) && !w->data(WindowForceBlurRole).toBool()) {
        return false;
    }

    return true;
}

bool BlurEffect::drawWindow(const RenderTarget &renderTarget, const RenderViewport &viewport, EffectWindow *w, int mask, const Region &deviceRegion, WindowPaintData &data)
{
    QScopedValueRollback<GlassContrast> scope(currentGlassContrast(), GlassContrast{});
    blur(renderTarget, viewport, w, mask, deviceRegion, data);

    // Draw the window over the blurred area
    return effects->drawWindow(renderTarget, viewport, w, mask, deviceRegion, data);
}

GLTexture *BlurEffect::ensureNoiseTexture()
{
    if (m_noiseStrength == 0) {
        return nullptr;
    }

    const qreal scale = std::max(1.0, QGuiApplication::primaryScreen()->logicalDotsPerInch() / 96.0);
    if (!m_noisePass.noiseTexture || m_noisePass.noiseTextureScale != scale || m_noisePass.noiseTextureStength != m_noiseStrength) {
        // Init randomness based on time
        std::srand((uint)QTime::currentTime().msec());

        QImage noiseImage(QSize(256, 256), QImage::Format_Grayscale8);

        for (int y = 0; y < noiseImage.height(); y++) {
            uint8_t *noiseImageLine = (uint8_t *)noiseImage.scanLine(y);

            for (int x = 0; x < noiseImage.width(); x++) {
                noiseImageLine[x] = std::rand() % m_noiseStrength;
            }
        }

        noiseImage = noiseImage.scaled(noiseImage.size() * scale);

        m_noisePass.noiseTexture = GLTexture::upload(noiseImage);
        if (!m_noisePass.noiseTexture) {
            return nullptr;
        }
        m_noisePass.noiseTexture->setFilter(GL_NEAREST);
        m_noisePass.noiseTexture->setWrapMode(GL_REPEAT);
        m_noisePass.noiseTextureScale = scale;
        m_noisePass.noiseTextureStength = m_noiseStrength;
    }

    return m_noisePass.noiseTexture.get();
}

void BlurEffect::blur(const RenderTarget &renderTarget, const RenderViewport &viewport, EffectWindow *w, int mask, const Region &deviceRegion, WindowPaintData &data)
{
    auto it = m_windows.find(w);
    if (it == m_windows.end()) {
        return;
    }

    BlurEffectData &blurInfo = it->second;
    if (!shouldBlur(w, mask, data)) {
        return;
    }

    // Keep the shallow pass for legacy notification and desktop popup paths.
    const auto *panel = appearanceBlur(w->window());
    const bool lightGlass = !panel && usesLightGlassBlur(w->window());
    if (panel && (panel->strength == 0 || panel->material == 3)) {
        return;
    }
    const auto strength = panel ? blurStrengthValues[panel->strength - 1]
                                : BlurValuesStruct{int(lightGlass ? 1 : m_iterationCount), lightGlass ? 0.75f : float(m_offset)};
    const size_t iterations = strength.iteration;
    const float offset = strength.offset;
    const QMatrix4x4 colorMatrix = panel || lightGlass ? QMatrix4x4() : m_colorMatrix;
    const bool allowLens = panel ? m_liquidOnscreenPass.shader && !m_suppressRoundedLens && panel->material == 0
        && (panel->refraction > 0 || panel->highlight > 0) : !m_chengyuGlass && m_liquidEdge;

    // Compute the effective blur shape. Note that if the window is transformed, so will be the blur shape.
    RegionF blurShape = blurRegion(w);
    const BorderRadius cornerRadius = w->window()->borderRadius();
    const bool hasDecorationCorners = !cornerRadius.isNull();
    if (allowLens && !w->window()->isDeleted() && blurInfo.liquidMask != blurShape) {
        blurInfo.liquidMaskCorners = liquidMaskCorners(blurShape);
        blurInfo.liquidMask = blurShape;
    }
    const bool liquidCandidate = allowLens && !blurShape.isEmpty() && blurInfo.liquidMask == blurShape
        && blurInfo.liquidMaskCorners.has_value();
    if (data.xScale() != 1 || data.yScale() != 1) {
        blurShape.scale(data.xScale(), data.yScale());
    }
    if (data.xTranslation() || data.yTranslation()) {
        blurShape.translate(data.xTranslation(), data.yTranslation());
    }

    blurShape.translate(w->pos());

    const RectF blurBounds = blurShape.boundingRect();
    const Rect backgroundRect = blurBounds.rounded();
    const Rect scaledBackgroundRect = backgroundRect.scaled(viewport.scale()).rounded();
    const Rect deviceBackgroundRect = viewport.mapToRenderTargetTexture(backgroundRect);
    const auto opacity = w->opacity() * data.opacity();

    // Get the effective shape that will be actually blurred. It's possible that all of it will be clipped.
    QList<RectF> effectiveShape;
    effectiveShape.reserve(blurShape.rects().size());
    if (deviceRegion != Region::infinite()) {
        const auto clipRects = deviceRegion.rects();
        // A shape rectangle maps to the same device pixels for every damage rectangle.
        for (const RectF &shapeRect : blurShape.rects()) {
            const RectF deviceShapeRect = shapeRect.translated(-backgroundRect.topLeft()).scaled(viewport.scale()).rounded();
            for (const Rect &clipRect : clipRects) {
                const RectF deviceClipRect = clipRect.translated(-deviceBackgroundRect.topLeft());
                if (const RectF intersected = deviceClipRect.intersected(deviceShapeRect); !intersected.isEmpty()) {
                    effectiveShape.append(intersected);
                }
            }
        }
    } else {
        for (const RectF &rect : blurShape.rects()) {
            effectiveShape.append(rect.translated(-backgroundRect.topLeft()).scaled(viewport.scale()).rounded());
        }
    }
    if (effectiveShape.isEmpty()) {
        return;
    }

    if (w->isMinimized()) {
        // Effects may still paint a minimized window during animations or previews.
        scheduleMinimizedRenderCacheRelease(w, blurInfo);
    }
    BlurRenderData &renderInfo = blurInfo.render[m_currentView];

    // Maybe reallocate offscreen render targets. Keep in mind that the first one contains
    // original background behind the window, it's not blurred.
    GLenum textureFormat = GL_RGBA8;
    if (renderTarget.texture()) {
        textureFormat = renderTarget.texture()->internalFormat();
    }

    if (renderInfo.framebuffers.size() != (iterations + 1) || renderInfo.textures[0]->size() != backgroundRect.size() || renderInfo.textures[0]->internalFormat() != textureFormat) {
        renderInfo.framebuffers.clear();
        renderInfo.textures.clear();
        renderInfo.resetLiquidCapture();

        glClearColor(0, 0, 0, 0);
        for (size_t i = 0; i <= iterations; ++i) {
            const QSize size = (backgroundRect.size() / (1 << i)).expandedTo(QSize(1, 1));
            auto texture = GLTexture::allocate(textureFormat, size);
            if (!texture) {
                qCWarning(KWIN_BLUR) << "Failed to allocate an offscreen texture";
                return;
            }
            texture->setFilter(GL_LINEAR);
            texture->setWrapMode(GL_CLAMP_TO_EDGE);

            auto framebuffer = std::make_unique<GLFramebuffer>(texture.get());
            if (!framebuffer->valid()) {
                qCWarning(KWIN_BLUR) << "Failed to create an offscreen framebuffer";
                return;
            }
            EglContext::currentContext()->pushFramebuffer(framebuffer.get());
            glClear(GL_COLOR_BUFFER_BIT);
            EglContext::currentContext()->popFramebuffer();
            renderInfo.textures.push_back(std::move(texture));
            renderInfo.framebuffers.push_back(std::move(framebuffer));
        }
    }

    // Fetch the pixels behind the shape that is going to be blurred.
    // The new lens only samples an initialized capture contained in one output.
    const Rect snappedCapture = liquidCandidate ? viewport.mapToRenderTargetTexture(backgroundRect) : Rect{};
    const bool contained = liquidCandidate && !snappedCapture.isEmpty() && viewport.renderRect().contains(blurBounds)
        && viewport.renderRect().contains(RectF(backgroundRect)) && viewport.deviceRect().contains(deviceBackgroundRect)
        && viewport.deviceRect().contains(snappedCapture);
    const Rect captureRect = contained ? snappedCapture : Rect{};
    if (renderInfo.liquidCaptureRect != captureRect) {
        renderInfo.resetLiquidCapture(captureRect);
    }
    const Region dirtyRegion = contained ? snappedBlitRegion(viewport, deviceRegion, backgroundRect, snappedCapture)
                                         : viewport.mapFromDeviceCoordinatesContained(deviceRegion) & backgroundRect;
    for (const Rect &dirtyRect : dirtyRegion.rects()) {
        if (contained && viewport.scale() < 1 && viewport.mapToRenderTargetTexture(dirtyRect).isEmpty()) {
            continue;
        }
        const bool copied = renderInfo.framebuffers[0]->blitFromRenderTarget(renderTarget, viewport, dirtyRect, dirtyRect.translated(-backgroundRect.topLeft()));
        if (contained && (!copied || !renderInfo.liquidCaptureComplete)) {
            renderInfo.recordLiquidBlit(viewport.mapToRenderTargetTexture(dirtyRect), dirtyRect, copied);
        }
    }
    const bool liquidEdge = contained && renderInfo.hasLiquidCapture(backgroundRect);

    // Upload the geometry: the first 6 vertices are used when downsampling and upsampling offscreen,
    // the remaining vertices are used when rendering on the screen.
    GLVertexBuffer *vbo = GLVertexBuffer::streamingBuffer();
    vbo->reset();
    vbo->setAttribLayout(std::span(GLVertexBuffer::GLVertex2DLayout), sizeof(GLVertex2D));

    const int vertexCount = effectiveShape.size() * 6;
    if (auto result = vbo->map<GLVertex2D>(6 + vertexCount)) {
        auto map = *result;

        size_t vboIndex = 0;

        // The geometry that will be blurred offscreen, in logical pixels.
        {
            const RectF localRect = RectF(0, 0, backgroundRect.width(), backgroundRect.height());

            const float x0 = localRect.left();
            const float y0 = localRect.top();
            const float x1 = localRect.right();
            const float y1 = localRect.bottom();

            const float u0 = x0 / backgroundRect.width();
            const float v0 = 1.0f - y0 / backgroundRect.height();
            const float u1 = x1 / backgroundRect.width();
            const float v1 = 1.0f - y1 / backgroundRect.height();

            // first triangle
            map[vboIndex++] = GLVertex2D{
                .position = QVector2D(x0, y0),
                .texcoord = QVector2D(u0, v0),
            };
            map[vboIndex++] = GLVertex2D{
                .position = QVector2D(x1, y1),
                .texcoord = QVector2D(u1, v1),
            };
            map[vboIndex++] = GLVertex2D{
                .position = QVector2D(x0, y1),
                .texcoord = QVector2D(u0, v1),
            };

            // second triangle
            map[vboIndex++] = GLVertex2D{
                .position = QVector2D(x0, y0),
                .texcoord = QVector2D(u0, v0),
            };
            map[vboIndex++] = GLVertex2D{
                .position = QVector2D(x1, y0),
                .texcoord = QVector2D(u1, v0),
            };
            map[vboIndex++] = GLVertex2D{
                .position = QVector2D(x1, y1),
                .texcoord = QVector2D(u1, v1),
            };
        }

        // The geometry that will be painted on screen, in device pixels.
        for (const RectF &rect : effectiveShape) {
            const float x0 = rect.left();
            const float y0 = rect.top();
            const float x1 = rect.right();
            const float y1 = rect.bottom();

            const float u0 = x0 / scaledBackgroundRect.width();
            const float v0 = 1.0f - y0 / scaledBackgroundRect.height();
            const float u1 = x1 / scaledBackgroundRect.width();
            const float v1 = 1.0f - y1 / scaledBackgroundRect.height();

            // first triangle
            map[vboIndex++] = GLVertex2D{
                .position = QVector2D(x0, y0),
                .texcoord = QVector2D(u0, v0),
            };
            map[vboIndex++] = GLVertex2D{
                .position = QVector2D(x1, y1),
                .texcoord = QVector2D(u1, v1),
            };
            map[vboIndex++] = GLVertex2D{
                .position = QVector2D(x0, y1),
                .texcoord = QVector2D(u0, v1),
            };

            // second triangle
            map[vboIndex++] = GLVertex2D{
                .position = QVector2D(x0, y0),
                .texcoord = QVector2D(u0, v0),
            };
            map[vboIndex++] = GLVertex2D{
                .position = QVector2D(x1, y0),
                .texcoord = QVector2D(u1, v0),
            };
            map[vboIndex++] = GLVertex2D{
                .position = QVector2D(x1, y1),
                .texcoord = QVector2D(u1, v1),
            };
        }

        vbo->unmap();
    } else {
        qCWarning(KWIN_BLUR) << "Failed to map vertex buffer";
        return;
    }

    vbo->bindArrays();

    // The downsample pass of the dual Kawase algorithm: the background will be scaled down 50% every iteration.
    {
        ShaderManager::instance()->pushShader(m_downsamplePass.shader.get());

        QMatrix4x4 projectionMatrix;
        projectionMatrix.ortho(QRectF(0.0, 0.0, backgroundRect.width(), backgroundRect.height()));

        m_downsamplePass.shader->setUniform(m_downsamplePass.mvpMatrixLocation, projectionMatrix);
        m_downsamplePass.shader->setUniform(m_downsamplePass.offsetLocation, offset);

        for (size_t i = 1; i < renderInfo.framebuffers.size(); ++i) {
            const auto &read = renderInfo.framebuffers[i - 1];
            const auto &draw = renderInfo.framebuffers[i];

            const QVector2D halfpixel(0.5 / read->colorAttachment()->width(),
                                      0.5 / read->colorAttachment()->height());
            m_downsamplePass.shader->setUniform(m_downsamplePass.halfpixelLocation, halfpixel);

            read->colorAttachment()->bind();

            GLFramebuffer::pushFramebuffer(draw.get());
            vbo->draw(GL_TRIANGLES, 0, 6);
        }

        ShaderManager::instance()->popShader();
    }

    // The upsample pass of the dual Kawase algorithm: the background will be scaled up 200% every iteration.
    {
        ShaderManager::instance()->pushShader(m_upsamplePass.shader.get());

        QMatrix4x4 projectionMatrix;
        projectionMatrix.ortho(QRectF(0.0, 0.0, backgroundRect.width(), backgroundRect.height()));

        m_upsamplePass.shader->setUniform(m_upsamplePass.mvpMatrixLocation, projectionMatrix);
        m_upsamplePass.shader->setUniform(m_upsamplePass.offsetLocation, offset);

        for (size_t i = renderInfo.framebuffers.size() - 1; i > 1; --i) {
            GLFramebuffer::popFramebuffer();
            const auto &read = renderInfo.framebuffers[i];

            const QVector2D halfpixel(0.5 / read->colorAttachment()->width(),
                                      0.5 / read->colorAttachment()->height());
            m_upsamplePass.shader->setUniform(m_upsamplePass.halfpixelLocation, halfpixel);

            read->colorAttachment()->bind();

            vbo->draw(GL_TRIANGLES, 0, 6);
        }

        ShaderManager::instance()->popShader();
    }

    const float modulation = opacity * opacity;

    if (liquidEdge || hasDecorationCorners) {
        const auto &pass = liquidEdge ? m_liquidOnscreenPass : m_roundedOnscreenPass;
        ShaderManager::instance()->pushShader(pass.shader.get());

        QMatrix4x4 projectionMatrix = viewport.projectionMatrix();
        projectionMatrix.translate(scaledBackgroundRect.x(), scaledBackgroundRect.y());

        GLFramebuffer::popFramebuffer();
        const auto &read = renderInfo.framebuffers[1];

        const QVector2D halfpixel(0.5 / read->colorAttachment()->width(),
                                  0.5 / read->colorAttachment()->height());

        const RectF transformedRect = RectF{
            w->frameGeometry().x() + data.xTranslation(),
            w->frameGeometry().y() + data.yTranslation(),
            w->frameGeometry().width() * data.xScale(),
            w->frameGeometry().height() * data.yScale(),
        };
        const bool useMaskCorners = liquidEdge && !hasDecorationCorners;
        const RectF nativeBox = (useMaskCorners ? blurShape.boundingRect() : transformedRect)
                                    .scaled(viewport.scale())
                                    .rounded()
                                    .translated(-scaledBackgroundRect.topLeft());
        const BorderRadius radius = useMaskCorners ? blurInfo.liquidMaskCorners->scaled(std::min(data.xScale(), data.yScale())) : cornerRadius;
        const BorderRadius nativeCornerRadius = radius.scaled(viewport.scale()).rounded();
        const float scale = float(viewport.scale());
        pass.shader->setUniform(pass.mvpMatrixLocation, projectionMatrix);
        pass.shader->setUniform(pass.colorMatrixLocation, colorMatrix);
        pass.shader->setUniform(pass.halfpixelLocation, halfpixel);
        pass.shader->setUniform(pass.offsetLocation, offset);
        pass.shader->setUniform(pass.boxLocation, QVector4D(nativeBox.horizontalCenter(), nativeBox.verticalCenter(), nativeBox.width() * 0.5, nativeBox.height() * 0.5));
        pass.shader->setUniform(pass.cornerRadiusLocation, nativeCornerRadius.toVector());
        pass.shader->setUniform(pass.opacityLocation, modulation);
        if (liquidEdge) {
            const auto &chrome = Chengyu::chromeMaterial();
            const float band = std::min(float(chrome.liquidEdgeWidth) * scale, float(std::min(nativeBox.width(), nativeBox.height())) * 0.25f);
            const float refraction = panel ? panel->refraction / 50.0f : 1.0f;
            const float sheen = panel ? panel->highlight / 50.0f : 1.0f;
            const float displacement = std::min(float(chrome.liquidEdgeDisplacement) * scale * refraction, band * (panel ? 0.35f : 0.25f));
            pass.shader->setUniform(pass.lensLocation, QVector3D(band, displacement, chrome.liquidEdgeHighlight * sheen));
            pass.shader->setUniform(pass.sampleStepLocation, QVector2D(1.0 / scaledBackgroundRect.width(), -1.0 / scaledBackgroundRect.height()));
            pass.shader->setUniform(pass.clipCornersLocation, hasDecorationCorners);
            if (!blurInfo.liquidPassReported && KWIN_BLUR().isDebugEnabled()) {
                qCDebug(KWIN_BLUR) << "Liquid edge drawn" << int(w->window()->windowType())
                                   << w->window()->resourceClass() << backgroundRect;
                blurInfo.liquidPassReported = true;
            }
        } else {
            pass.shader->setUniform(pass.lensLocation, m_suppressRoundedLens ? 0.0f : 8 * scale);
        }

        read->colorAttachment()->bind();

        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

        vbo->draw(GL_TRIANGLES, 6, vertexCount);

        glDisable(GL_BLEND);

        ShaderManager::instance()->popShader();
    } else {
        ShaderManager::instance()->pushShader(m_onscreenPass.shader.get());

        QMatrix4x4 projectionMatrix = viewport.projectionMatrix();
        projectionMatrix.translate(scaledBackgroundRect.x(), scaledBackgroundRect.y());

        GLFramebuffer::popFramebuffer();
        const auto &read = renderInfo.framebuffers[1];

        const QVector2D halfpixel(0.5 / read->colorAttachment()->width(),
                                  0.5 / read->colorAttachment()->height());

        m_onscreenPass.shader->setUniform(m_onscreenPass.mvpMatrixLocation, projectionMatrix);
        m_onscreenPass.shader->setUniform(m_onscreenPass.colorMatrixLocation, colorMatrix);
        m_onscreenPass.shader->setUniform(m_onscreenPass.halfpixelLocation, halfpixel);
        m_onscreenPass.shader->setUniform(m_onscreenPass.offsetLocation, offset);

        read->colorAttachment()->bind();

        if (modulation < 1.0) {
            glEnable(GL_BLEND);
            glBlendColor(0, 0, 0, modulation);
            glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA);
        }

        vbo->draw(GL_TRIANGLES, 6, vertexCount);

        if (modulation < 1.0) {
            glDisable(GL_BLEND);
        }

        ShaderManager::instance()->popShader();
    }

    if (!lightGlass && !panel && m_noiseStrength > 0) {
        // Apply an additive noise onto the blurred image. The noise is useful to mask banding
        // artifacts, which often happens due to the smooth color transitions in the blurred image.

        glEnable(GL_BLEND);
        if (opacity < 1.0) {
            glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE);
        } else {
            glBlendFunc(GL_ONE, GL_ONE);
        }

        if (GLTexture *noiseTexture = ensureNoiseTexture()) {
            ShaderManager::instance()->pushShader(m_noisePass.shader.get());

            QMatrix4x4 projectionMatrix = viewport.projectionMatrix();
            projectionMatrix.translate(scaledBackgroundRect.x(), scaledBackgroundRect.y());

            m_noisePass.shader->setUniform(m_noisePass.mvpMatrixLocation, projectionMatrix);
            m_noisePass.shader->setUniform(m_noisePass.noiseTextureSizeLocation, QVector2D(noiseTexture->width(), noiseTexture->height()));

            noiseTexture->bind();

            vbo->draw(GL_TRIANGLES, 6, vertexCount);

            ShaderManager::instance()->popShader();
        }

        glDisable(GL_BLEND);
    }

    vbo->unbindArrays();
    if (!m_chengyuGlass || w->window()->isDeleted()) {
        return;
    }
    const bool terminal = isKonsoleMainWindow(w->window());
    const auto *windowItem = w->window()->windowItem();
    const auto *decoration = windowItem->decorationItem();
    if (!blurInfo.frame || blurInfo.frame->isEmpty() || !decoration || !decoration->contrastForeground().isValid()) {
        decoration = nullptr;
    }
    const auto profile = terminal ? terminalContrastProfile() : std::nullopt;
    const auto report = [&](QByteArrayView status) {
        if (terminal && renderInfo.terminalContrastStatus != status) {
            renderInfo.terminalContrastStatus = status;
            qCDebug(KWIN_BLUR) << "Terminal contrast" << w->window()->resourceClass() << status;
        }
    };
    if (!profile) {
        report("inactive: profile or opacity");
    }
    const auto encodesHdr = [](const ColorDescription &description) {
        const auto transfer = description.transferFunction().type;
        return transfer == TransferFunction::PerceptualQuantizer || transfer == TransferFunction::HLG
            || (transfer == TransferFunction::linear && description.maxHdrLuminance().value_or(0) > description.referenceLuminance());
    };
    const auto *output = m_currentView ? m_currentView->backendOutput() : nullptr;
    const bool hdrTarget = (output && output->highDynamicRange()) || encodesHdr(*renderTarget.colorDescription());
    const auto *surface = profile && opacity == 1 && !hdrTarget ? windowItem->surfaceItem() : nullptr;
    if (surface && (!surface->hasAlphaChannel() || surface->colorDescription()->yuvCoefficients() != YUVMatrixCoefficients::Identity
                    || encodesHdr(*surface->colorDescription()))) {
        report("inactive: unsupported client surface");
        surface = nullptr;
    }
    if (!surface && !decoration) {
        return;
    }
    // effectiveShape is already in the onscreen pass's device pixels, relative to its quad origin.
    Rect paintedBounds;
    for (const RectF &rect : effectiveShape) {
        paintedBounds |= rect.roundedOut();
    }
    const Rect targetBounds(QPoint(), renderTarget.size());
    const Rect sourceBounds = surface ? backgroundRect : blurInfo.frame->boundingRect().translated(w->pos()).roundedOut();
    const Rect visibleBounds = viewport.mapToRenderTarget(sourceBounds) & targetBounds;
    Rect capture = viewport.transform().map(paintedBounds.translated(deviceBackgroundRect.topLeft()), renderTarget.transformedSize()) & targetBounds;
    if (!surface) {
        capture &= visibleBounds;
    }
    if (capture.isEmpty() || opacity <= 0 || (mask & PAINT_WINDOW_TRANSFORMED)) {
        report("inactive: empty capture or animated window");
        return;
    }
    auto &backdrop = renderInfo.contrastBackdrop;
    const auto textureSize = (visibleBounds | capture).size();
    if (!backdrop || backdrop->size() != textureSize || backdrop->internalFormat() != textureFormat) {
        backdrop = GLTexture::allocate(textureFormat, textureSize);
        if (!backdrop) {
            report("inactive: backdrop texture allocation failed");
            return;
        }
        backdrop->setFilter(GL_NEAREST);
        backdrop->setWrapMode(GL_CLAMP_TO_EDGE);
    }

    // The current framebuffer now contains the final blur, noise and color transform.
    // Copy only the painted area. Reuse the full-size texture across partial repaints.
    const int bottom = renderTarget.size().height() - capture.bottom();
    backdrop->bind();
    glCopyTexSubImage2D(backdrop->target(), 0, 0, 0, capture.x(), bottom, capture.width(), capture.height());
    backdrop->unbind();

    auto &contrast = currentGlassContrast();
    contrast.paint = &data;
    contrast.surface = surface;
    contrast.decoration = decoration;
    contrast.texture = backdrop.get();
    contrast.bounds = QVector4D(capture.x(), bottom, capture.width(), capture.height());
    if (surface) {
        const auto &[ink, base, coverage] = *profile;
        contrast.ink = QVector3D(ink.redF(), ink.greenF(), ink.blueF());
        contrast.paper = QVector4D(base.redF() * coverage, base.greenF() * coverage, base.blueF() * coverage, coverage);
        report("using visible backdrop");
    }
}

bool BlurEffect::isActive() const
{
    return m_valid && !effects->isScreenLocked();
}

bool BlurEffect::blocksDirectScanout() const
{
    return false;
}

} // namespace KWin

#include "moc_blur.cpp"
