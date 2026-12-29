/*
    SPDX-FileCopyrightText: 2024 Marco Martin <mart@kde.org>
    SPDX-FileCopyrightText: 2014 David Edmundson <davidedmundson@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Effects
import QtQuick.Layouts

import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.components as PC
import org.kde.kirigami as Kirigami
import org.kde.ksvg as KSvg

import org.kde.kcmutils as KCM

Item {
    id: editModeItem
    required property bool widgetEditor
    readonly property real centerX: Math.round(editModeUi.x + editModeUi.width / 2)
    readonly property real centerY: Math.round(editModeUi.y + editModeUi.height / 2)
    readonly property real roundedRootWidth: Math.round(root.width)
    readonly property real roundedRootHeight: Math.round(root.height)
    readonly property bool chengyuTheme: KSvg.ImageSet.imageSetName.startsWith("chengyu-")
    readonly property bool glass: chengyuTheme && KSvg.ImageSet.imageSetName.endsWith("-glass")

    readonly property bool open: widgetEditor ? desktop.editingDesktopWidgets : root.standardDesktopEditMode
    readonly property rect canvasBounds: widgetEditor ? root.widgetCanvasBounds : root.desktopEditBounds
    readonly property real canvasScale: root.width > 0 && root.height > 0
        ? Math.min(canvasBounds.width / root.width, Math.max(0, canvasBounds.height - (stackedInspector ? headerExtent : 0)) / root.height)
            * (widgetEditor || desktop.configuredPanel || sidePanel.visible ? 0.95 : 0.9)
        : 1
    readonly property real displayedCanvasScale: widgetEditor ? canvasScale : root.width > 0 ? editModeUi.width / root.width : 1
    readonly property real widgetChromeOpacity: Math.max(0, (root.widgetEditProgress - 0.30) / 0.70)
    readonly property bool joinedInspector: widgetEditor && !root.widgetInspectorBelow && root.widgetInspectorRect.width > 0
    readonly property bool stackedInspector: widgetEditor && root.widgetInspectorBelow && root.widgetInspectorRect.height > 0
    readonly property bool inspectorOnLeft: Application.layoutDirection === Qt.RightToLeft
    readonly property int frameRadius: widgetEditor ? Math.max(Kirigami.Units.cornerRadius, Kirigami.Units.largeSpacing) : Kirigami.Units.cornerRadius
    readonly property int toolbarInset: widgetEditor ? Kirigami.Units.largeSpacing * (stackedInspector ? 1 : 2) : Kirigami.Units.smallSpacing
    readonly property int headerPadding: widgetEditor && !stackedInspector ? Kirigami.Units.smallSpacing * 2 : Kirigami.Units.smallSpacing
    readonly property real headerExtent: toolBar.height + (widgetEditor ? headerPadding * 2 : Kirigami.Units.largeSpacing)
    readonly property bool darkPalette: Kirigami.Theme.backgroundColor.hslLightness < 0.5
    readonly property var profile: root.containment?.plasmoid?.corona?.chengyuGlassProfile ?? ({})
    readonly property bool useGlass: widgetEditor && glass && profile.material !== undefined
    readonly property color ink: profile.textColor ?? Kirigami.Theme.textColor
    readonly property color glassBase: profile.baseColor ?? (ink.hslLightness > 0.55 ? "#172331" : "#f4f7fa")
    readonly property real coverage: profile.material === 3 ? 1 : 1 - (1 - (profile.tint ?? 28) / 100) * (1 - (profile.backing ?? 48) / 100)
    Binding {
        target: editModeItem.Kirigami.Theme
        property: "textColor"
        when: editModeItem.useGlass && !!editModeItem.profile.textColor
        value: editModeItem.profile.textColor ?? "transparent"
        restoreMode: Binding.RestoreBindingOrValue
    }
    readonly property color editorSurface: useGlass ? glassBase : Qt.tint(Kirigami.Theme.backgroundColor, Qt.alpha(Kirigami.Theme.highlightColor, darkPalette ? 0.045 : 0.025))
    readonly property color dividerColor: Qt.alpha(Kirigami.Theme.textColor, darkPalette ? 0.18 : 0.12)
    readonly property color primaryColor: Kirigami.Theme.highlightColor
    readonly property string widgetLibraryMimeType: "application/x-chengyu-desktop-widget"

    // Share the live containment capture between the overview blur and the rounded preview.
    Loader {
        id: overviewTexture
        anchors.fill: parent
        active: !editModeItem.widgetEditor && !root.widgetEditorVisible
        sourceComponent: ShaderEffectSource {
            sourceItem: containment
            visible: false
        }
    }

    Loader {
        anchors.fill: parent
        active: overviewTexture.active
        sourceComponent: MultiEffect {
            source: overviewTexture.item
            blurEnabled: true
            blurMax: 64
            blur: 1.0
        }
    }
    Loader {
        parent: widgetEditorBackdrop
        anchors.fill: parent
        active: editModeItem.useGlass && editModeItem.open
        sourceComponent: MultiEffect {
            source: ShaderEffectSource {
                sourceItem: root.chengyuWallpaper
                visible: false
            }
            blurEnabled: editModeItem.profile.blur > 0
            blurMax: 64
            blur: (editModeItem.profile.blur ?? 5) / 15
            autoPaddingEnabled: false
        }
    }
    Rectangle {
        parent: editModeItem.widgetEditor ? widgetEditorBackdrop : editModeItem
        anchors.fill: parent
        visible: editModeItem.widgetEditor || !editModeItem.glass
        color: editModeItem.useGlass ? editModeItem.glassBase : editModeItem.widgetEditor ? Qt.tint(Kirigami.Theme.backgroundColor, Qt.rgba(0.03, 0.05, 0.08, editModeItem.darkPalette ? 0.36 : 0.23))
            : Kirigami.Theme.backgroundColor
        opacity: editModeItem.useGlass ? Math.max(editModeItem.coverage, editModeItem.profile.automaticContrast === 1 ? 0.34 : 0)
            : editModeItem.widgetEditor ? (editModeItem.darkPalette ? 0.82 : 0.91) : 0.7
    }
    KSvg.FrameSvgItem {
        anchors.fill: parent
        visible: editModeItem.glass && !editModeItem.widgetEditor
        imagePath: "widgets/background"
        enabledBorders: KSvg.FrameSvg.NoBorder
    }

    Item {
        id: editModeUi
        readonly property bool useTargetBounds: editModeItem.widgetEditor || editModeItem.open
        visible: editModeItem.widgetEditor || editModeItem.open || root.standardEditProgress > 0
        x: Math.round(useTargetBounds ? editModeItem.canvasBounds.x + (editModeItem.canvasBounds.width - zoomedWidth) / 2 : 0)
        y: Math.round(useTargetBounds
            ? editModeItem.canvasBounds.y + (editModeItem.canvasBounds.height - zoomedHeight + (editModeItem.stackedInspector ? editModeItem.headerExtent : toolBar.height)) / 2
            : 0)
        width: useTargetBounds ? zoomedWidth : editModeItem.roundedRootWidth
        height: useTargetBounds ? zoomedHeight : editModeItem.roundedRootHeight
        readonly property real zoomedWidth: Math.round(root.width * editModeItem.canvasScale)
        readonly property real zoomedHeight: Math.round(root.height * editModeItem.canvasScale)

        Kirigami.ShadowedRectangle {
            id: editorFrame
            parent: editModeItem.widgetEditor ? widgetEditorBackdrop : editModeUi
            z: editModeItem.widgetEditor ? 1 : 0
            opacity: editModeItem.widgetEditor ? editModeItem.widgetChromeOpacity : 1
            readonly property real leftEdge: {
                if (editModeItem.stackedInspector) {
                    return root.widgetInspectorRect.x
                }
                return editModeItem.joinedInspector ? Math.min(editModeUi.x, root.widgetInspectorRect.x) : editModeUi.x
            }
            readonly property real rightEdge: {
                const canvasRight = editModeUi.x + editModeUi.width
                const inspectorRight = root.widgetInspectorRect.x + root.widgetInspectorRect.width
                if (editModeItem.stackedInspector) {
                    return inspectorRight
                }
                return editModeItem.joinedInspector ? Math.max(canvasRight, inspectorRight) : canvasRight
            }
            readonly property real bottomEdge: editModeItem.stackedInspector ? root.widgetInspectorRect.y + root.widgetInspectorRect.height : editModeUi.y + editModeUi.height
            color: editModeItem.widgetEditor ? Qt.alpha(editModeItem.editorSurface, editModeItem.useGlass ? 0 : 1)
                : editModeItem.chengyuTheme ? "transparent" : Kirigami.Theme.backgroundColor
            border.width: editModeItem.widgetEditor ? 1 : 0
            border.color: editModeItem.dividerColor
            x: editModeItem.widgetEditor ? leftEdge : leftEdge - editModeUi.x
            width: Math.round(rightEdge - leftEdge)
            height: Math.round(bottomEdge - editModeUi.y + editModeItem.headerExtent)
            y: (editModeItem.widgetEditor ? editModeUi.y : 0) - editModeItem.headerExtent

            KSvg.FrameSvgItem {
                anchors.fill: parent
                visible: editModeItem.chengyuTheme && !editModeItem.widgetEditor
                imagePath: "widgets/background"
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 1
                anchors.rightMargin: 1
                y: editModeItem.headerExtent
                height: Math.max(0, root.widgetInspectorRect.y - editModeUi.y)
                color: Qt.tint(editModeItem.editorSurface, Qt.alpha("black", editModeItem.darkPalette ? 0.25 : 0.16))
                visible: editModeItem.stackedInspector
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                y: editModeItem.headerExtent - height
                height: 1
                color: editModeItem.dividerColor
                visible: editModeItem.widgetEditor
            }

            // Needed especially for toolbar since containmentParent MouseArea is not covering it. 
            // Do not fill the parent or it will prevent widget interaction
            MouseArea {
                parent: editModeItem.widgetEditor ? widgetToolbar : editorFrame
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.right: parent.right
                height: editModeItem.widgetEditor ? editModeItem.headerExtent : toolBar.height
                onClicked: {
                    // Transparent MouseArea to consume clicks and taps on the toolbar area
                    // preventing edit mode exit when clicking on the toolbar
                }
            }

            radius: editModeItem.widgetEditor || editModeItem.open ? editModeItem.frameRadius : 0
            Behavior on radius {
                enabled: !editModeItem.widgetEditor
                NumberAnimation {
                    duration: Kirigami.Units.longDuration
                    easing.type: Easing.InOutQuad
                }
            }

            shadow {
                size: Kirigami.Units.gridUnit * (editModeItem.widgetEditor ? 3 : 2)
                color: Qt.rgba(0, 0, 0, editModeItem.widgetEditor ? 0.40 : 0.30)
                yOffset: editModeItem.widgetEditor ? Kirigami.Units.largeSpacing : 3
            }
            RowLayout {
                id: toolBar
                parent: editModeItem.widgetEditor ? widgetToolbar : editorFrame
                z: 1
                LayoutMirroring.enabled: Application.layoutDirection === Qt.RightToLeft
                LayoutMirroring.childrenInherit: true
                spacing: editModeItem.widgetEditor && !editModeItem.stackedInspector ? Kirigami.Units.largeSpacing : Kirigami.Units.smallSpacing
                anchors {
                    left: parent.left
                    top: parent.top
                    right: parent.right
                    leftMargin: editModeItem.toolbarInset
                    rightMargin: editModeItem.toolbarInset
                    topMargin: editModeItem.headerPadding
                }
                Flow {
                    Layout.fillWidth: true
                    Layout.minimumHeight: implicitHeight
                    spacing: Kirigami.Units.smallSpacing
                    visible: !editModeItem.widgetEditor
                    PC.ToolButton {
                        id: addWidgetButton
                        property QtObject qAction: containment?.plasmoid.internalAction("add widgets") || null
                        text: qAction?.text
                        icon.name: "view-group-symbolic"
                        onClicked: qAction.trigger()
                    }

                    PC.ToolButton {
                        id: addPanelButton
                        height: addWidgetButton.height
                        property QtObject qAction: containment?.plasmoid.corona.action("add panel") || null
                        visible: qAction?.visible ?? false
                        text: qAction?.text
                        icon.name: "list-add"
                        Accessible.role: Accessible.ButtonMenu
                        onClicked: containment.plasmoid.corona.showAddPanelContextMenu(mapToGlobal(0, height))
                    }

                    PC.ToolButton {
                        id: manageContainmentsButton
                        property QtObject qAction: containment?.plasmoid.corona.action("manage-containments") || null
                        text: qAction?.text
                        visible: qAction?.visible || false
                        icon.name: "configure-symbolic"
                        onClicked: qAction.trigger()
                    }
                }

                Kirigami.Heading {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    level: editModeItem.stackedInspector ? 4 : 3
                    elide: Text.ElideRight
                    visible: editModeItem.widgetEditor
                    text: i18ndc("plasma_shell_org.kde.plasma.desktop", "@title", "Edit Desktop Widgets")
                }

                PC.ToolButton {
                    Layout.alignment: Qt.AlignTop

                    visible: !editModeItem.widgetEditor && (Kirigami.Settings.hasTransientTouchInput || Kirigami.Settings.tabletMode)

                    icon.name: "overflow-menu"
                    text: i18ndc("plasma_shell_org.kde.plasma.desktop", "@action:button", "More")

                    onClicked: {
                        containment.openContextMenu(mapToGlobal(0, height));
                    }
                }
                PC.ToolButton {
                    Layout.alignment: Qt.AlignTop
                    visible: !editModeItem.widgetEditor
                    icon.name: "dialog-ok-symbolic"
                    text: i18ndc("plasma_shell_org.kde.plasma.desktop", "@action:button", "Exit Edit Mode")
                    onClicked: containment.plasmoid.corona.editMode = false
                }
                PC.Label {
                    Layout.alignment: Qt.AlignVCenter
                    visible: editModeItem.widgetEditor && !editModeItem.stackedInspector && (root.activeWidgetLayout?.desktopWidgetDirty ?? false)
                    opacity: 0.8
                    text: i18ndc("plasma_shell_org.kde.plasma.desktop", "@info:status", "Unapplied changes")
                }

                PC.Button {
                    Layout.alignment: Qt.AlignVCenter
                    visible: editModeItem.widgetEditor
                    enabled: root.activeWidgetLayout?.canUndoDesktopWidgetChange ?? false
                    flat: true
                    icon.name: "edit-undo-symbolic"
                    display: editModeItem.stackedInspector ? QQC2.AbstractButton.IconOnly : QQC2.AbstractButton.TextBesideIcon
                    text: i18ndc("plasma_shell_org.kde.plasma.desktop", "@action:button", "Undo")
                    QQC2.ToolTip.visible: hovered && display === QQC2.AbstractButton.IconOnly
                    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                    QQC2.ToolTip.text: text
                    onClicked: {
                        root.widgetUndoRejected = !root.activeWidgetLayout.undoDesktopWidgetChange()
                    }
                }

                PC.Button {
                    readonly property string exitDescription: i18ndc("plasma_shell_org.kde.plasma.desktop", "@info:tooltip", "Exit desktop widget editing (Esc)")

                    Layout.alignment: Qt.AlignVCenter
                    Layout.minimumHeight: editModeItem.stackedInspector ? 0 : Kirigami.Units.gridUnit * 2
                    visible: editModeItem.widgetEditor
                    flat: true
                    text: i18ndc("plasma_shell_org.kde.plasma.desktop", "@action:button", "Exit")
                    Accessible.description: exitDescription
                    QQC2.ToolTip.visible: hovered
                    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                    QQC2.ToolTip.text: exitDescription
                    onClicked: root.requestDesktopWidgetExit()
                }
                PC.Button {
                    id: applyButton
                    Layout.alignment: Qt.AlignVCenter
                    Layout.minimumHeight: editModeItem.stackedInspector ? 0 : Kirigami.Units.gridUnit * 2
                    visible: editModeItem.widgetEditor
                    enabled: root.activeWidgetLayout?.desktopWidgetEditing ?? false
                    leftPadding: editModeItem.stackedInspector ? Kirigami.Units.largeSpacing : Kirigami.Units.largeSpacing * 2
                    rightPadding: leftPadding
                    topPadding: Kirigami.Units.smallSpacing
                    bottomPadding: topPadding
                    leftInset: 0
                    rightInset: 0
                    topInset: 0
                    bottomInset: 0
                    text: i18ndc("plasma_shell_org.kde.plasma.desktop", "@action:button", "Apply")
                    onClicked: {
                        root.widgetPlacementRejected = false
                        root.widgetUndoRejected = false
                        root.activeWidgetLayout.applyDesktopWidgetChanges()
                    }

                    contentItem: PC.Label {
                        text: applyButton.text
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        font.weight: Font.DemiBold
                        color: applyButton.enabled ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.disabledTextColor
                    }

                    background: Rectangle {
                        radius: Kirigami.Units.cornerRadius
                        color: !applyButton.enabled ? Qt.alpha(Kirigami.Theme.textColor, 0.10)
                            : Qt.tint(editModeItem.primaryColor, Qt.rgba(0, 0, 0, applyButton.down ? 0.17 : applyButton.hovered ? 0.07 : 0))
                        border.width: applyButton.visualFocus ? 2 : 1
                        border.color: applyButton.visualFocus ? Kirigami.Theme.highlightedTextColor : Qt.alpha(Kirigami.Theme.textColor, 0.18)
                    }
                }
            }
        }

        Behavior on x {
            enabled: !editModeItem.widgetEditor
            NumberAnimation {
                duration: Kirigami.Units.longDuration
                easing.type: Easing.InOutQuad
            }
        }
        Behavior on y {
            enabled: !editModeItem.widgetEditor
            NumberAnimation {
                duration: Kirigami.Units.longDuration
                easing.type: Easing.InOutQuad
            }
        }
        Behavior on width {
            enabled: !editModeItem.widgetEditor
            NumberAnimation {
                duration: Kirigami.Units.longDuration
                easing.type: Easing.InOutQuad
            }
        }
        Behavior on height {
            enabled: !editModeItem.widgetEditor
            NumberAnimation {
                duration: Kirigami.Units.longDuration
                easing.type: Easing.InOutQuad
            }
        }

        Loader {
            anchors.fill: parent
            active: overviewTexture.active
            sourceComponent: Kirigami.ShadowedTexture {
                source: overviewTexture.item
                color: "transparent"

                radius: editModeItem.open ? editModeItem.frameRadius : 0
                Behavior on radius {
                    NumberAnimation {
                        duration: Kirigami.Units.longDuration
                        easing.type: Easing.InOutQuad
                    }
                }
            }
        }
    }

    Item {
        id: widgetToolbar
        x: editorFrame.leftEdge
        y: editorFrame.y
        width: editorFrame.width
        height: editModeItem.headerExtent
        visible: editModeItem.widgetEditor
        enabled: editModeItem.open && root.widgetEditorReady
        opacity: editModeItem.widgetChromeOpacity
        Rectangle {
            anchors.fill: parent
            z: -1
            color: Qt.alpha(editModeItem.editorSurface, editModeItem.useGlass ? 0.38 : 1)
            radius: editModeItem.frameRadius
            bottomLeftRadius: 0
            bottomRightRadius: 0
        }
    }

    Rectangle {
        id: canvasOutline
        x: containmentParent.x + (root.width - width) / 2
        y: containmentParent.y + (root.height - height) / 2
        width: root.width * containmentParent.scale
        height: root.height * containmentParent.scale
        visible: editModeItem.widgetEditor
        opacity: editModeItem.widgetChromeOpacity
        color: "transparent"
        radius: editModeItem.frameRadius
        border.width: 1
        border.color: Qt.alpha("white", 0.22)
    }

    Item {
        id: widgetPane
        readonly property bool attachedToCanvas: editModeItem.joinedInspector
        readonly property bool inspectorOnLeft: editModeItem.inspectorOnLeft
        x: attachedToCanvas ? (inspectorOnLeft ? editorFrame.leftEdge : editModeUi.x + editModeUi.width) : root.widgetInspectorRect.x
        y: attachedToCanvas ? editModeUi.y : root.widgetInspectorRect.y
        width: attachedToCanvas ? (inspectorOnLeft ? editModeUi.x - x : editorFrame.rightEdge - x) : root.widgetInspectorRect.width
        height: attachedToCanvas ? editModeUi.height : root.widgetInspectorRect.height
        visible: editModeItem.widgetEditor && width > 0 && height > 0
        enabled: editModeItem.open && root.widgetEditorReady
        opacity: editModeItem.widgetChromeOpacity

        Rectangle {
            anchors.fill: parent
            color: Qt.alpha(editModeItem.editorSurface, editModeItem.useGlass ? 0.38 : 1)
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            PC.TabBar {
                id: paneTabs
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.smallSpacing
                padding: Kirigami.Units.smallSpacing / 2
                spacing: Kirigami.Units.smallSpacing / 2
                currentIndex: root.widgetLibraryShowing ? 0 : 1
                Accessible.name: i18ndc("plasma_shell_org.kde.plasma.desktop", "@title", "Edit Desktop Widgets")
                onCurrentIndexChanged: {
                    if (editModeItem.open && root.widgetEditorReady && currentIndex >= 0) {
                        root.widgetLibraryShowing = currentIndex === 0
                    }
                }

                background: Rectangle {
                    radius: Kirigami.Units.cornerRadius + 2
                    color: Qt.alpha(Kirigami.Theme.textColor, 0.04)
                    border.width: 1
                    border.color: editModeItem.dividerColor
                }

                Repeater {
                    model: [
                        i18ndc("plasma_shell_org.kde.plasma.desktop", "@title:tab", "Widget Library"),
                        i18ndc("plasma_shell_org.kde.plasma.desktop", "@title", "Widget Properties"),
                    ]
                    delegate: PC.TabButton {
                        id: paneTab
                        required property string modelData
                        text: modelData
                        font.weight: checked ? Font.DemiBold : Font.Normal
                        background: Rectangle {
                            radius: Kirigami.Units.cornerRadius
                            color: paneTab.checked ? Qt.alpha(Kirigami.Theme.highlightColor, 0.23)
                                : Qt.alpha(Kirigami.Theme.textColor, paneTab.hovered ? 0.08 : 0)
                            border.color: Qt.alpha(Kirigami.Theme.highlightColor, 0.48)
                            border.width: paneTab.checked || paneTab.visualFocus ? 1 : 0
                        }
                    }
                }
            }

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.smallSpacing
                visible: root.widgetPlacementRejected
                type: Kirigami.MessageType.Warning
                text: i18ndc("plasma_shell_org.kde.plasma.desktop", "@info", "There is no room for this widget at its current size. Move it or remove it before applying.")
            }

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                visible: root.widgetUndoRejected
                type: Kirigami.MessageType.Warning
                text: i18ndc("plasma_shell_org.kde.plasma.desktop", "@info", "This widget's previous space is occupied. Free the space to undo the change.")
                Timer {
                    interval: 4500
                    running: root.widgetUndoRejected
                    onTriggered: root.widgetUndoRejected = false
                }
            }

            Item {
                id: paneContent

                Layout.fillWidth: true
                Layout.fillHeight: true

                NumberAnimation on opacity {
                    id: revealPane

                    running: false
                    from: 0.72
                    to: 1
                    duration: Kirigami.Units.shortDuration
                    easing.type: Easing.OutQuad
                }

                Connections {
                    target: root
                    function onWidgetLibraryShowingChanged() {
                        if (root.widgetEditorReady) {
                            revealPane.restart()
                        }
                    }
                }

                DesktopWidgetInspector {
                    anchors.fill: parent
                    visible: !root.widgetLibraryShowing
                    open: editModeItem.open
                    ready: root.widgetEditorReady && visible
                    widgetLayout: root.activeWidgetLayout
                    glass: editModeItem.glass
                    surfaceColor: editModeItem.editorSurface
                    dividerColor: editModeItem.dividerColor
                    attachedToCanvas: editModeItem.joinedInspector
                    stackedInFrame: editModeItem.stackedInspector
                    inspectorOnLeft: editModeItem.inspectorOnLeft
                }

                Loader {
                    id: widgetLibraryLoader
                    anchors.fill: parent
                    anchors.margins: Kirigami.Units.largeSpacing
                    property bool visited: false
                    visible: root.widgetLibraryShowing
                    asynchronous: true
                    active: visited && editModeItem.widgetEditor && editModeItem.open && root.widgetEditorReady
                    onVisibleChanged: {
                        if (visible && editModeItem.widgetEditor) {
                            visited = true
                            if (item && root.widgetEditorReady) {
                                Qt.callLater(item.focusSearch)
                            }
                        }
                    }
                    onLoaded: {
                        if (visible && root.widgetEditorReady) {
                            Qt.callLater(item.focusSearch)
                        }
                    }
                    sourceComponent: DesktopWidgetLibrary {
                        widgetLayout: root.activeWidgetLayout
                        desktopContainment: containment?.plasmoid ?? null
                        dragMimeType: editModeItem.widgetLibraryMimeType
                    }
                    Connections {
                        target: root
                        function onWidgetEditorReadyChanged() {
                            if (root.widgetEditorReady && widgetLibraryLoader.visible && widgetLibraryLoader.item) {
                                Qt.callLater(widgetLibraryLoader.item.focusSearch)
                            }
                        }
                    }
                }
            }
        }
    }

    DropArea {
        id: widgetDropArea
        x: canvasOutline.x
        y: canvasOutline.y
        width: canvasOutline.width
        height: canvasOutline.height
        enabled: editModeItem.widgetEditor && root.widgetEditorReady && widgetLibraryLoader.visible
        keys: [editModeItem.widgetLibraryMimeType]
        property rect previewRect: Qt.rect(0, 0, 0, 0)

        function previewDrop(drag) {
            const layout = root.activeWidgetLayout
            if (!layout || drag.source?.libraryOwner !== widgetLibraryLoader.item) {
                drag.accepted = false
                return
            }
            const target = layout.desktopWidgetDropRect(layout.mapFromItem(widgetDropArea, drag.x, drag.y))
            if (target.width <= 0 || target.height <= 0) {
                previewRect = Qt.rect(0, 0, 0, 0)
                return
            }
            const topLeft = layout.mapToItem(widgetDropArea, target.x, target.y)
            const bottomRight = layout.mapToItem(widgetDropArea, target.x + target.width, target.y + target.height)
            previewRect = Qt.rect(topLeft.x, topLeft.y, bottomRight.x - topLeft.x, bottomRight.y - topLeft.y)
        }

        onEntered: drag => previewDrop(drag)
        onPositionChanged: drag => previewDrop(drag)
        onExited: previewRect = Qt.rect(0, 0, 0, 0)
        onEnabledChanged: {
            if (!enabled) {
                previewRect = Qt.rect(0, 0, 0, 0)
            }
        }
        onDropped: drop => {
            previewRect = Qt.rect(0, 0, 0, 0)
            const library = widgetLibraryLoader.item
            const layout = root.activeWidgetLayout
            if (enabled && library && layout && drop.source?.libraryOwner === library
                    && library.addWidget(drop.source.widgetPlugin, layout.mapFromItem(widgetDropArea, drop.x, drop.y), true)) {
                drop.acceptProposedAction()
            } else {
                drop.accepted = false
            }
        }

        Canvas {
            anchors.fill: parent
            visible: root.widgetEditorReady && (widgetDropArea.containsDrag || (root.activeWidgetLayout?.desktopWidgetPlacementActive ?? false))
            readonly property color guideColor: Qt.alpha(Kirigami.Theme.textColor, 0.13)

            onVisibleChanged: {
                if (visible) {
                    requestPaint()
                }
            }
            onPaint: {
                const context = getContext("2d")
                context.clearRect(0, 0, width, height)
                const layout = root.activeWidgetLayout
                if (!layout) {
                    return
                }
                const start = layout.mapToItem(widgetDropArea, 0, 0)
                const end = layout.mapToItem(widgetDropArea, layout.width, layout.height)
                const thirdCell = layout.mapToItem(widgetDropArea, layout.cellWidth * 3, layout.cellHeight * 3)
                const guideStepX = thirdCell.x - start.x
                const guideStepY = thirdCell.y - start.y
                if (guideStepX <= 0 || guideStepY <= 0) {
                    return
                }
                context.strokeStyle = guideColor
                context.lineWidth = 1
                context.beginPath()
                for (let x = start.x; x < end.x; x += guideStepX) {
                    context.moveTo(x, start.y)
                    context.lineTo(x, end.y)
                }
                for (let y = start.y; y < end.y; y += guideStepY) {
                    context.moveTo(start.x, y)
                    context.lineTo(end.x, y)
                }
                context.stroke()
            }
        }

        Rectangle {
            x: widgetDropArea.previewRect.x
            y: widgetDropArea.previewRect.y
            width: widgetDropArea.previewRect.width
            height: widgetDropArea.previewRect.height
            visible: widgetDropArea.containsDrag && width > 0 && height > 0
            radius: Kirigami.Units.cornerRadius
            color: Qt.alpha(editModeItem.primaryColor, 0.25)
            border.color: editModeItem.primaryColor
            border.width: 2
        }
    }
}
