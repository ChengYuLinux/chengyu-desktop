// SPDX-License-Identifier: GPL-2.0-or-later

#include "../../glass/glassprofilewatcher.h"
#include "../../glass/readableprofile.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class AppearanceProfileTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_configHome.isValid());
        qputenv("XDG_CONFIG_HOME", m_configHome.path().toUtf8());
        qputenv("CHENGYU_SESSION", "1");
    }

    void panelRendering()
    {
        const auto saved = appearance();
        for (const auto theme : {u"chengyu-light", u"chengyu-dark", u"chengyu-light-glass", u"chengyu-dark-glass", u"MacTahoe-Glass"}) {
            const bool solid = QStringView(theme) == u"chengyu-light" || QStringView(theme) == u"chengyu-dark";
            const auto glass = Chengyu::effectiveGlassProfile(saved.value(u"glass"_s).toMap(), theme);
            QCOMPARE(glass.isEmpty(), solid);
            for (const bool dock : {false, true}) {
                const auto panel = Chengyu::effectiveManagedPanelAppearance(saved, dock, theme);
                const auto original = saved.value(dock ? u"dock"_s : u"topBar"_s).toMap();
                QCOMPARE(panel.value(u"shape"_s).toInt(), solid && !dock ? 0 : original.value(u"shape"_s).toInt());
                for (const auto *key : {u"height", u"radius", u"gap", u"visibility", u"zoom", u"showTasks"}) {
                    const auto name = QString::fromUtf16(key);
                    QCOMPARE(panel.value(name), original.value(name));
                }
                if (solid) {
                    QCOMPARE(panel.value(u"material"_s).toInt(), 3);
                    const auto palette = Chengyu::solidThemePalette(theme);
                    QCOMPARE(panel.value(u"baseColor"_s), palette.value(u"baseColor"_s));
                    QCOMPARE(panel.value(u"textColor"_s), palette.value(u"textColor"_s));
                    QCOMPARE(panel.value(u"iconColor"_s), palette.value(u"textColor"_s));
                    QVERIFY(panel.value(u"baseColor"_s).toString() != u"#01ba54");
                    for (const auto *key : {u"automaticContrast", u"backing", u"tint", u"blur", u"refraction", u"highlight", u"border", u"shadow"}) {
                        QVERIFY(!panel.contains(QString::fromUtf16(key)));
                    }
                } else {
                    const auto material = dock ? original : saved.value(u"glass"_s).toMap();
                    QCOMPARE(panel.value(u"baseColor"_s).toString(), u"#01ba54"_s);
                    QCOMPARE(panel.value(u"backing"_s).toInt(), 75);
                    QCOMPARE(panel.value(u"automaticContrast"_s), glass.value(u"automaticContrast"_s));
                    for (const auto *key : Chengyu::materialKeys) {
                        const auto name = QString::fromUtf16(key);
                        QCOMPARE(panel.value(name), material.value(name));
                    }
                }
            }
        }
    }

    void publishedProfileFollowsTheme()
    {
        const auto saved = appearance();
        auto config = Chengyu::panelAppearanceConfig();
        config.writeEntry("Panels", Chengyu::encodePanelAppearances(saved));
        QVERIFY(config.sync());
        QVERIFY(setTheme(u"chengyu-light"_s));
        auto *watcher = Chengyu::GlassProfileWatcher::instance();
        QSignalSpy changes(watcher, &Chengyu::GlassProfileWatcher::changed);
        QVERIFY(Chengyu::liveGlassProfile().isEmpty());

        auto preview = saved;
        auto glass = preview.value(u"glass"_s).toMap();
        glass[u"baseColor"_s] = u"#3425ce"_s;
        preview[u"glass"_s] = glass;
        QVERIFY(QMetaObject::invokeMethod(watcher, "receive", Chengyu::encodePanelAppearances(preview)));
        QVERIFY(Chengyu::liveGlassProfile().isEmpty());
        QCOMPARE(changes.count(), 0);

        QVERIFY(setTheme(u"chengyu-dark"_s));
        QTRY_COMPARE(Chengyu::plasmaTheme(), u"chengyu-dark"_s);
        QVERIFY(Chengyu::liveGlassProfile().isEmpty());
        QCOMPARE(changes.count(), 0);

        QVERIFY(setTheme(u"chengyu-dark-glass"_s));
        QTRY_COMPARE(Chengyu::liveGlassProfile(), glass);
        QCOMPARE(changes.count(), 1);
        QVERIFY(QMetaObject::invokeMethod(watcher, "receive", QByteArray{}));
        QCOMPARE(Chengyu::liveGlassProfile(), saved.value(u"glass"_s).toMap());

        QVERIFY(setTheme(u"chengyu-light"_s));
        QTRY_VERIFY(Chengyu::liveGlassProfile().isEmpty());
        QVERIFY(setTheme(u"MacTahoe-Glass"_s));
        QTRY_COMPARE(Chengyu::liveGlassProfile(), saved.value(u"glass"_s).toMap());
        QCOMPARE(Chengyu::savedPanelAppearances(), saved);
    }

    void automaticContrastPreservesMaterial()
    {
        auto glass = Chengyu::normalizedGlassAppearance({{u"baseColor"_s, u"#f5e3ff"_s}, {u"textColor"_s, u"#ffffff"_s},
                                                          {u"iconColor"_s, u"#508ca1"_s}, {u"tint"_s, 10}, {u"backing"_s, 18}});
        const auto translucent = Chengyu::effectiveGlassProfile(glass, u"chengyu-dark-glass");
        QCOMPARE(translucent, glass);

        glass[u"tint"_s] = 100;
        auto expected = glass;
        expected[u"textColor"_s] = u"#000000"_s;
        QCOMPARE(Chengyu::effectiveGlassProfile(glass, u"chengyu-dark-glass"), expected);

        glass[u"baseColor"_s] = u"#28213a"_s;
        glass[u"textColor"_s] = u"#111111"_s;
        expected = glass;
        expected[u"textColor"_s] = u"#ffffff"_s;
        QCOMPARE(Chengyu::effectiveGlassProfile(glass, u"chengyu-light-glass"), expected);

        glass[u"automaticContrast"_s] = 0;
        QCOMPARE(Chengyu::effectiveGlassProfile(glass, u"chengyu-light-glass"), glass);
    }

private:
    static QVariantMap appearance()
    {
        return Chengyu::normalizedPanelAppearances({
            {u"glass"_s, QVariantMap{{u"baseColor"_s, u"#01ba54"_s}, {u"textColor"_s, u"#ce1254"_s}, {u"iconColor"_s, u"#08f413"_s},
                                    {u"automaticContrast"_s, 0}, {u"backing"_s, 75}, {u"tint"_s, 33}, {u"blur"_s, 15}, {u"border"_s, 3}, {u"shadow"_s, 0}}},
            {u"topBar"_s, QVariantMap{{u"shape"_s, 2}, {u"showTasks"_s, 1}}},
            {u"dock"_s, QVariantMap{{u"inheritGlass"_s, 0}, {u"shape"_s, 1}, {u"height"_s, 59}, {u"radius"_s, 19}, {u"gap"_s, 7},
                                   {u"visibility"_s, 1}, {u"zoom"_s, 126}, {u"material"_s, 2}, {u"blur"_s, 7}}},
        });
    }

    static bool setTheme(const QString &name)
    {
        KConfig config(u"plasmarc"_s);
        config.group(u"Theme"_s).writeEntry("name", name, KConfig::Notify);
        return config.sync();
    }

    QTemporaryDir m_configHome;
};

QTEST_GUILESS_MAIN(AppearanceProfileTest)

#include "appearanceprofile.moc"
