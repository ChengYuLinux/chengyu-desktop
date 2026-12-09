/*
    SPDX-FileCopyrightText: 2014 Martin Klapetek <mklapetek@kde.org>
    SPDX-FileCopyrightText: 2026 David Edmundson <davidedmundson@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kde.kirigami as Kirigami

import org.kde.plasma.workspace.osd

OsdWindow {

    LayoutMirroring.enabled: Application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true

    property alias timeout: osd.timeout
    property alias osdValue: osd.osdValue
    property alias osdMaxValue: osd.osdMaxValue
    property alias osdAdditionalText: osd.osdAdditionalText
    property alias icon: osd.icon
    property alias showingProgress: osd.showingProgress

    readonly property int naturalWidth: Math.max(Math.min(Screen.desktopAvailableWidth / 2, mainItem.implicitWidth), Kirigami.Units.gridUnit * 15) + leftPadding + rightPadding
    readonly property int naturalHeight: mainItem.implicitHeight + topPadding + bottomPadding
    property size previewMaximumSize: Qt.size(0, 0)

    width: previewMaximumSize.width > 0 ? Math.min(naturalWidth, previewMaximumSize.width) : naturalWidth
    height: previewMaximumSize.height > 0 ? Math.min(naturalHeight, previewMaximumSize.height) : naturalHeight

    mainItem: OsdItem {
        id: osd
    }
}
