/*
    SPDX-FileCopyrightText: 2019 Marco Martin <mart@kde.org>
    SPDX-FileCopyrightText: 2022 ivan tkachenko <me@ratijas.tk>
    SPDX-FileCopyrightText: 2022 Niccolò Venerandi <niccolo@venerandi.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import Qt5Compat.GraphicalEffects
import QtQuick.Effects as Effects

import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.ksvg as KSvg
import org.kde.plasma.components as PlasmaComponents
import org.kde.plasma.private.containmentlayoutmanager as ContainmentLayoutManager
import org.kde.kirigami as Kirigami

ContainmentLayoutManager.AppletContainer {
    id: appletContainer
    editModeCondition: Plasmoid.immutable
        ? ContainmentLayoutManager.ItemContainer.Manual
        : ContainmentLayoutManager.ItemContainer.AfterPressAndHold

    Kirigami.Theme.inherit: false
    Kirigami.Theme.colorSet: (displayBackgroundHints & PlasmaCore.Types.ShadowBackground)
        && !(displayBackgroundHints & PlasmaCore.Types.StandardBackground)
        && !(displayBackgroundHints & PlasmaCore.Types.TranslucentBackground)
            ? Kirigami.Theme.Complementary
            : Kirigami.Theme.Window

    readonly property var glassProfile: applet?.plasmoid?.containment?.corona?.chengyuGlassProfile ?? ({})
    readonly property var solidPalette: applet?.plasmoid?.containment?.corona?.chengyuSolidPalette ?? ({})
    readonly property bool hasWidgetBackground: (displayBackgroundHints & PlasmaCore.Types.StandardBackground) !== 0
        || (displayBackgroundHints & PlasmaCore.Types.TranslucentBackground) !== 0
    readonly property bool sharedGlass: glassProfile.material !== undefined
        && (KSvg.ImageSet.imageSetName === "chengyu-light-glass" || KSvg.ImageSet.imageSetName === "chengyu-dark-glass")
        && hasWidgetBackground
    readonly property var surfaceInk: sharedGlass ? glassProfile.textColor : hasWidgetBackground ? solidPalette.textColor : undefined
    readonly property real glassRadius: Math.min(glassProfile.radius ?? 16, width / 2, height / 2)
    readonly property bool wallpaperBlurAvailable: GraphicsInfo.api !== GraphicsInfo.Software
        && !!layout?.containmentItem?.wallpaper

    Binding {
        target: appletContainer.Kirigami.Theme
        property: "textColor"
        when: !!appletContainer.surfaceInk
        value: appletContainer.surfaceInk ?? "transparent"
        restoreMode: Binding.RestoreBindingOrValue
    }

    ContainmentLayoutManager.WidgetControlColors {
        rootItem: appletContainer.applet
        profile: appletContainer.glassProfile
        active: appletContainer.sharedGlass && appletContainer.visible
    }

    onFocusChanged: {
        if (!focus && !dragActive && !layout?.desktopWidgetEditing) {
            editMode = false;
        }
    }
    Layout.minimumWidth: {
        if (!applet) {
            return leftPadding + rightPadding;
        }

        if (applet.preferredRepresentation !== applet.fullRepresentation
            && applet.compactRepresentationItem
        ) {
            return applet.compactRepresentationItem.Layout.minimumWidth + leftPadding + rightPadding;
        } else {
            return applet.Layout.minimumWidth + leftPadding + rightPadding;
        }
    }
    Layout.minimumHeight: {
        if (!applet) {
            return topPadding + bottomPadding;
        }

        if (applet.preferredRepresentation !== applet.fullRepresentation
            && applet.compactRepresentationItem
        ) {
            return applet.compactRepresentationItem.Layout.minimumHeight + topPadding + bottomPadding;
        } else {
            return applet.Layout.minimumHeight + topPadding + bottomPadding;
        }
    }

    Layout.preferredWidth: desktopWidgetPreferredSize.width
    Layout.preferredHeight: desktopWidgetPreferredSize.height

    Layout.maximumWidth: desktopWidgetMaximumSize.width
    Layout.maximumHeight: desktopWidgetMaximumSize.height

    // The widget library uses padded hints to reserve cells for a new applet.
    readonly property Item desktopWidgetSizeHintItem: applet && applet.preferredRepresentation !== applet.fullRepresentation && applet.compactRepresentationItem
        ? applet.compactRepresentationItem : applet
    readonly property size desktopWidgetPreferredSize: Qt.size(
        Math.max(desktopWidgetSizeHintItem?.Layout.minimumWidth ?? 0, desktopWidgetSizeHintItem?.Layout.preferredWidth ?? 0) + leftPadding + rightPadding,
        Math.max(desktopWidgetSizeHintItem?.Layout.minimumHeight ?? 0, desktopWidgetSizeHintItem?.Layout.preferredHeight ?? 0) + topPadding + bottomPadding)
    readonly property size desktopWidgetMaximumSize: Qt.size(
        (desktopWidgetSizeHintItem?.Layout.maximumWidth ?? Infinity) + leftPadding + rightPadding,
        (desktopWidgetSizeHintItem?.Layout.maximumHeight ?? Infinity) + topPadding + bottomPadding)

    leftPadding: background.margins.left
    topPadding: background.margins.top
    rightPadding: background.margins.right
    bottomPadding: background.margins.bottom

    // render via a layer if we're at an angle
    // resize handles are rendered outside this item, so also disable when they're showing to avoid clipping
    layer.enabled: (rotation % 90 !== 0) && !(configOverlayItem && configOverlayItem.visible)
    layer.smooth: true

    initialSize.width: applet.switchWidth + leftPadding + rightPadding
    initialSize.height: applet.switchHeight + topPadding + bottomPadding

    background: Item {
        KSvg.FrameSvgItem {
            id: background

            property bool blurEnabled: false
            property Item maskItem: null

            anchors.fill: parent
            visible: !appletContainer.sharedGlass
            prefix: blurEnabled && !appletContainer.sharedGlass ? "blurred" : ""

            imagePath: {
                if (!appletContainer.applet) {
                    return "";
                }
                if (appletContainer.displayBackgroundHints & PlasmaCore.Types.TranslucentBackground) {
                    return "widgets/translucentbackground";
                } else if (appletContainer.displayBackgroundHints & PlasmaCore.Types.StandardBackground) {
                    return "widgets/background";
                } else {
                    return "";
                }
            }

            function bindBlurEnabled() {
                // bind to api and hints automatically, refresh non-observable prefix manually
                blurEnabled = Qt.binding(() =>
                    appletContainer.wallpaperBlurAvailable && (appletContainer.sharedGlass
                        ? appletContainer.glassProfile.material !== 3 && appletContainer.glassProfile.blur > 0
                        : (appletContainer.displayBackgroundHints & PlasmaCore.Types.StandardBackground) && hasElementPrefix("blurred"))
                );
            }

            Component.onCompleted: bindBlurEnabled()
            onRepaintNeeded: bindBlurEnabled()

            onBlurEnabledChanged: {
                if (blurEnabled) {
                    if (maskItem === null) {
                        maskItem = maskComponent.createObject(this);
                    }
                } else {
                    if (maskItem !== null) {
                        maskItem.destroy();
                        maskItem = null;
                    }
                }
            }

            DropShadow {
                anchors {
                    fill: parent
                    leftMargin: appletContainer.leftPadding
                    topMargin: appletContainer.topPadding
                    rightMargin: appletContainer.rightPadding
                    bottomMargin: appletContainer.bottomPadding
                }
                z: -1
                horizontalOffset: 0
                verticalOffset: 1

                radius: 4
                samples: 9
                spread: 0.35

                color: Qt.rgba(0, 0, 0, 0.5)
                opacity: 1

                source: appletContainer.applet && (appletContainer.displayBackgroundHints & PlasmaCore.Types.ShadowBackground)
                    ? appletContainer.applet : null
                visible: source !== null
            }
        }

        ContainmentLayoutManager.ChengyuGlassSurface {
            anchors.fill: parent
            visible: appletContainer.sharedGlass
            material: appletContainer.glassProfile
            fallbackTint: Kirigami.Theme.backgroundColor
            radius: appletContainer.glassRadius
            backdropAvailable: appletContainer.wallpaperBlurAvailable
            contentSurface: true
            readonly property color foreground: material.textColor ?? Kirigami.Theme.textColor
            readonly property bool guard: material.automaticContrast === 1 && !solid
            // Wallpaper is rendered in this scene, outside KWin's blur pass.
            // Adjust only the area behind this widget, not the wallpaper itself.
            Rectangle {
                anchors.fill: parent
                radius: parent.radius
                visible: parent.guard && parent.fillAlpha < 0.5
                color: parent.foreground.hslLightness > 0.55 ? "black" : "white"
                opacity: 0.50 - Math.min(0.50, parent.fillAlpha)
            }

            layer.enabled: visible && appletContainer.glassProfile.shadow === 1
                && appletContainer.wallpaperBlurAvailable
            layer.effect: Effects.MultiEffect {
                shadowEnabled: true
                shadowVerticalOffset: 3
                shadowBlur: 0.25
                shadowOpacity: 0.27
            }
        }
    }

    Component {
        id: maskComponent

        Effects.MultiEffect {
            id: backgroundEffect

            readonly property rect appletContainerScreenRect: {
                const win = appletContainer.Window.window;
                let sceneSize = Qt.size(appletContainer.width, appletContainer.height)
                if (win) {
                    sceneSize = Qt.size(win.width, win.height)
                }
                const position = appletContainer.Kirigami.ScenePosition;
                return clipRect(
                    boundsForTransformedRect(
                        Qt.rect(
                            position.x - parent.Kirigami.ScenePosition.x,
                            position.y - parent.Kirigami.ScenePosition.y,
                            appletContainer.width,
                            appletContainer.height),
                        appletContainer.rotation,
                        appletContainer.scale),
                    sceneSize);
            }

            /** Apply geometry transformations, and return a bounding rectangle for a resulting shape. */
            // Note: It's basically a custom QMatrix::mapRect implementation, and for
            // simplicity's sake should be replaced when/if mapRect becomes available in QML.
            function boundsForTransformedRect(rect: rect, angle: real, scale: real): rect {
                if (angle === 0 && scale === 1) {
                    return rect; // hot path optimization
                }
                let cosa = Math.abs(Math.cos(angle * (Math.PI / 180))) * scale;
                let sina = Math.abs(Math.sin(angle * (Math.PI / 180))) * scale;
                let newSize = Qt.size(
                    rect.width * cosa + rect.height * sina,
                    rect.width * sina + rect.height * cosa);
                return Qt.rect(
                    rect.left + (rect.width - newSize.width) / 2,
                    rect.top + (rect.height - newSize.height) / 2,
                    newSize.width,
                    newSize.height);
            }

            /** Clip given rectangle to the bounds of given size, assuming bounds position {0,0}.
             * This is a pure library function, similar to QRect::intersected,
             * which Qt should've exposed in QML stdlib.
             */
            function clipRect(rect: rect, bounds: size): rect {
                return Qt.rect(
                    Math.max(0, Math.min(bounds.width, rect.x)),
                    Math.max(0, Math.min(bounds.height, rect.y)),
                    Math.max(0, rect.width
                                + Math.min(0, rect.x)
                                + Math.min(0, bounds.width - (rect.x + rect.width))),
                    Math.max(0, rect.height
                                + Math.min(0, rect.y)
                                + Math.min(0, bounds.height - (rect.y + rect.height))),
                );
            }

            parent: appletContainer.layout.containmentItem
            x: appletContainerScreenRect.x
            y: appletContainerScreenRect.y
            width: appletContainerScreenRect.width
            height: appletContainerScreenRect.height
            visible: appletContainer.visible

            z: -2

            maskEnabled: true
            maskSource: mask
            // In the config they are more or less from 0 to 2, here from -1 to 1
            contrast: appletContainer.sharedGlass ? 0 : ContainmentLayoutManager.PlasmaBackground.backgroundContrast - 1.0
            saturation: appletContainer.sharedGlass ? 0 : ContainmentLayoutManager.PlasmaBackground.backgroundSaturation - 1.0

            Item {
                id: mask
                // optimized (clipped) blurred-mask

                layer.enabled: true
                width: backgroundEffect.appletContainerScreenRect.width
                height: backgroundEffect.appletContainerScreenRect.height

                clip: true

                Item {
                    x: appletContainer.Kirigami.ScenePosition.x - backgroundEffect.appletContainerScreenRect.x - appletContainer.layout.containmentItem.Kirigami.ScenePosition.x
                    y: appletContainer.Kirigami.ScenePosition.y - backgroundEffect.appletContainerScreenRect.y - appletContainer.layout.containmentItem.Kirigami.ScenePosition.y
                    width: background.width
                    height: background.height
                    rotation: appletContainer.rotation
                    scale: appletContainer.scale

                    Rectangle {
                        anchors.fill: parent
                        visible: appletContainer.sharedGlass
                        radius: appletContainer.glassRadius
                        antialiasing: true
                    }
                    KSvg.FrameSvgItem {
                        anchors.fill: parent
                        visible: !appletContainer.sharedGlass
                        imagePath: "widgets/background"
                        prefix: "blurred-mask"
                    }
                }
            }

            source: Effects.MultiEffect {
                // Blur needs to be a separate MultiEffect because otherwise it blurs
                // the mask as well
                width: backgroundEffect.appletContainerScreenRect.width
                height: backgroundEffect.appletContainerScreenRect.height
                autoPaddingEnabled: false

                blurEnabled: true
                blur: appletContainer.sharedGlass ? appletContainer.glassProfile.blur / 15 : 1
                blurMax: appletContainer.sharedGlass ? 56 : 128

                source: ShaderEffectSource {
                    width: backgroundEffect.appletContainerScreenRect.width
                    height: backgroundEffect.appletContainerScreenRect.height
                    sourceRect: backgroundEffect.appletContainerScreenRect
                    sourceItem: appletContainer.layout.containmentItem.wallpaper
                }
            }
        }
    }

    PlasmaComponents.Label {
        anchors.centerIn: parent
        width: Math.max(1, (parent?.width ?? appletContainer.width) - appletContainer.leftPadding - appletContainer.rightPadding)
        visible: appletContainer.launchError.length > 0
        z: 1000
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        maximumLineCount: 3
        elide: Text.ElideRight
        text: appletContainer.launchError
        Accessible.name: text
    }

    busyIndicatorComponent: Item {
        id: loading
        anchors.fill: parent
        visible: appletContainer.applet.plasmoid.busy && appletContainer.launchError.length === 0

        Timer {
            id: loadingNotice
            interval: 6000
            running: loading.visible
        }

        PlasmaComponents.BusyIndicator {
            anchors.centerIn: parent
            visible: loadingNotice.running
            running: visible
        }

        PlasmaComponents.Label {
            anchors.centerIn: parent
            width: Math.max(1, parent.width - appletContainer.leftPadding - appletContainer.rightPadding)
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            visible: !loadingNotice.running
            text: Qt.locale().name.startsWith("zh") ? "小部件仍在加载"
                : i18nd("plasmashellprivateplugin", "This widget is taking a while to load.")
        }
    }
    configurationRequiredComponent: PlasmaComponents.Button {
        id: configureButton
        anchors.centerIn: parent
        text: i18nd("plasmashellprivateplugin", "Configure…")
        icon.name: "configure"
        display: configureMetrics.width + Kirigami.Units.gridUnit * 3 > appletContainer.width ? PlasmaComponents.Button.IconOnly : PlasmaComponents.Button.TextBesideIcon
        visible: appletContainer.applet.plasmoid.configurationRequired
        onClicked: appletContainer.applet.plasmoid.internalAction("configure").trigger();

        PlasmaComponents.ToolTip.visible: (hovered || activeFocus) && configureButton.display === PlasmaComponents.Button.IconOnly
        PlasmaComponents.ToolTip.text: configureButton.text
        PlasmaComponents.ToolTip.delay: Kirigami.Units.toolTipDelay

        TextMetrics {
            id: configureMetrics
            text: configureButton.text
        }
    }
}
