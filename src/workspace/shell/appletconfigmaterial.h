// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "../../common/glass/quickwindow.h"
#include <PlasmaQuick/ConfigView>

namespace Chengyu
{
inline void setupAppletConfigMaterial(PlasmaQuick::ConfigView *view)
{
    auto *context = view->rootContext();
    if (isSession()) {
        context->setContextProperty(QStringLiteral("chengyuWallpaperCatalog"), true);
    }
    setupQuickWindowMaterial(view, context, true);
}
}
