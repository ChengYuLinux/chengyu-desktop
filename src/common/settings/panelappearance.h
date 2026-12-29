// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <KConfigGroup>
#include <KSharedConfig>
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QVariantMap>

#include <algorithm>
#include <array>

namespace Chengyu
{
using namespace Qt::StringLiterals;

inline QVariantMap defaultPanelAppearance(bool dock)
{
    return {{u"shape"_s, dock ? 1 : 2},
            {u"material"_s, 0},
            {u"height"_s, dock ? 66 : 32},
            {u"tint"_s, dock ? 28 : 24},
            {u"blur"_s, 5},
            {u"refraction"_s, 50},
            {u"highlight"_s, 50},
            {u"border"_s, 1},
            {u"shadow"_s, 1},
            {u"inheritGlass"_s, 1},
            {u"radius"_s, dock ? 33 : 14},
            {u"gap"_s, dock ? 9 : 8},
            {u"visibility"_s, dock ? 1 : 0},
            {u"zoom"_s, dock ? 119 : 100},
            {u"showTasks"_s, dock ? 1 : 0}};
}

inline QVariantMap normalizedPanelAppearance(const QVariantMap &values, bool dock)
{
    auto result = defaultPanelAppearance(dock);
    const auto read = [&](const QString &key, int low, int high) {
        bool ok = false;
        const int value = values.value(key).toInt(&ok);
        if (ok) {
            result[key] = std::clamp(value, low, high);
        }
    };
    read(u"shape"_s, 0, 2);
    read(u"material"_s, 0, 3);
    read(u"height"_s, dock ? 36 : 24, dock ? 100 : 56);
    read(u"tint"_s, 0, 100);
    read(u"blur"_s, 0, 15);
    read(u"refraction"_s, 0, 100);
    read(u"highlight"_s, 0, 100);
    read(u"border"_s, 0, 3);
    read(u"shadow"_s, 0, 1);
    read(u"inheritGlass"_s, 0, 1);
    read(u"radius"_s, 0, 50);
    read(u"gap"_s, 0, 24);
    read(u"visibility"_s, 0, 2);
    if (dock) {
        read(u"zoom"_s, 100, 130);
    } else {
        read(u"showTasks"_s, 0, 1);
    }
    return result;
}

inline constexpr std::array materialKeys{u"material", u"tint", u"blur", u"refraction", u"highlight", u"border", u"shadow"};

inline QVariantMap normalizedGlassAppearance(const QVariantMap &values)
{
    QVariantMap glass{
        {u"material"_s, 0},
        {u"tint"_s, 0},
        {u"blur"_s, 1},
        {u"refraction"_s, 52},
        {u"highlight"_s, 51},
        {u"border"_s, 0},
        {u"shadow"_s, 1},
    };
    if (values.isEmpty()) {
        glass.insert(u"baseColor"_s, u"#ffffff"_s);
    }
    const auto panel = normalizedPanelAppearance(values, true);
    for (const auto *key : materialKeys) {
        const QString name(QString::fromUtf16(key));
        if (values.contains(name)) {
            glass.insert(name, panel.value(name));
        }
    }
    bool ok = false;
    const int radius = values.value(u"radius"_s).toInt(&ok);
    glass.insert(u"radius"_s, ok ? std::clamp(radius, 0, 32) : 4);
    const int backing = values.value(u"backing"_s).toInt(&ok);
    glass.insert(u"backing"_s, ok ? std::clamp(backing, 0, 100) : 9);
    for (const auto *key : {u"baseColor", u"textColor", u"iconColor", u"disabledColor", u"shortcutColor", u"selectedColor"}) {
        const auto name = QString::fromUtf16(key);
        const auto value = values.value(name).toString();
        if (value.size() == 7 && value.startsWith(u'#')) {
            value.mid(1).toUInt(&ok, 16);
            if (ok) {
                glass.insert(name, value);
            }
        }
    }
    glass.insert(u"automaticContrast"_s, values.value(u"automaticContrast"_s, 1).toBool() ? 1 : 0);
    return glass;
}

inline QVariantMap normalizedPanelAppearances(const QVariantMap &values = {})
{
    return {{u"glass"_s, normalizedGlassAppearance(values.value(u"glass"_s).toMap())},
            {u"topBar"_s, normalizedPanelAppearance(values.value(u"topBar"_s).toMap(), false)},
            {u"dock"_s, normalizedPanelAppearance(values.value(u"dock"_s).toMap(), true)}};
}

inline QVariantMap resolvedPanelAppearance(const QVariantMap &values, bool dock)
{
    auto panel = values.value(dock ? u"dock"_s : u"topBar"_s).toMap();
    const auto colors = values.value(u"glass"_s).toMap();
    if (colors.isEmpty()) {
        for (const auto *key : materialKeys) {
            panel.remove(QString::fromUtf16(key));
        }
        panel.remove(u"inheritGlass"_s);
        panel.insert(u"material"_s, 3);
        return panel;
    }
    panel.insert(u"backing"_s, colors.value(u"backing"_s));
    panel.insert(u"automaticContrast"_s, colors.value(u"automaticContrast"_s));
    for (const auto *key : {u"baseColor", u"textColor", u"iconColor"}) {
        const auto name = QString::fromUtf16(key);
        if (colors.contains(name)) {
            panel.insert(name, colors.value(name));
        }
    }
    if (panel.value(u"inheritGlass"_s).toBool()) {
        for (const auto *key : materialKeys) {
            const QString name(QString::fromUtf16(key));
            panel.insert(name, colors.value(name));
        }
    }
    return panel;
}

inline QVariantMap decodePanelAppearances(const QByteArray &data)
{
    const auto document = QJsonDocument::fromJson(data);
    return document.isObject() ? normalizedPanelAppearances(document.object().toVariantMap()) : QVariantMap{};
}

inline QByteArray encodePanelAppearances(const QVariantMap &values)
{
    return QJsonDocument(QJsonObject::fromVariantMap(values)).toJson(QJsonDocument::Compact);
}

inline KConfigGroup panelAppearanceConfig()
{
    return KSharedConfig::openConfig(u"chengyu-panelsrc"_s, KConfig::SimpleConfig)->group(u"Appearance"_s);
}

inline QVariantMap savedPanelAppearances()
{
    auto group = panelAppearanceConfig();
    const auto saved = decodePanelAppearances(group.readEntry("Panels", QByteArray{}));
    return saved.isEmpty() ? normalizedPanelAppearances() : saved;
}
inline constexpr char glassProfileProperty[] = "_chengyuGlassProfile";

inline QVariantMap liveGlassProfile()
{
    const auto *application = QCoreApplication::instance();
    return application ? application->property(glassProfileProperty).toMap() : QVariantMap{};
}

}
