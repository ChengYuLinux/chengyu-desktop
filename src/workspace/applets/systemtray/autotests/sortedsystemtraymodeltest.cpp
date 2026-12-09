/*
    SPDX-FileCopyrightText: 2026 Ramil Nurmanov <ramil2004nur@gmail.com>

    SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
*/

#include <QAbstractItemModelTester>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <KConfigLoader>

#include "../sortedsystemtraymodel.h"
#include "../systemtraymodel.h"
#include "../systemtraysettings.h"
#include "mocktraymodel.h"

using namespace Qt::StringLiterals;

class SortedSystemTrayModelTest : public QObject
{
    Q_OBJECT
private:
    bool saveManualOrder(const QStringList &order);
    static QStringList itemIds(const QAbstractItemModel &model);

    QTemporaryDir *m_tempDir = nullptr;
    KConfigLoader *m_config = nullptr;

private Q_SLOTS:
    void init();
    void cleanup();

    void testDefaultOrder();
    void testDefaultOrderNotificationsFirst();
    void testCustomOrderMovesNotifications();
    void testCustomOrderNoDuplicates();
    void testCustomOrderWithDuplicateItemIds();
    void testUnlistedItemsFollowListedOnes();
    void testCustomOrderIgnoredWhenGrouped();
    void testPreviewDiscardsOnClose();
    void testAppliedPreviewReloadsAfterRestart();
    void testDuplicateRanksAfterSourceChanges();
    void testManualOrderItemIdReads();
};

void SortedSystemTrayModelTest::init()
{
    m_tempDir = new QTemporaryDir();
    QVERIFY(m_tempDir->isValid());

    QFile schemaFile(QFINDTESTDATA("../main.xml"));
    m_config = new KConfigLoader(m_tempDir->filePath(u"systraysettingsrc"_s), &schemaFile);
    QVERIFY(m_config->findItemByName(u"manualIconOrder"_s));
    QVERIFY(m_config->findItemByName(u"iconOrder"_s));
}

void SortedSystemTrayModelTest::cleanup()
{
    delete m_config;
    m_config = nullptr;
    delete m_tempDir;
    m_tempDir = nullptr;
}

bool SortedSystemTrayModelTest::saveManualOrder(const QStringList &order)
{
    m_config->findItemByName(u"manualIconOrder"_s)->setProperty(true);
    m_config->findItemByName(u"iconOrder"_s)->setProperty(order);
    return m_config->save();
}

QStringList SortedSystemTrayModelTest::itemIds(const QAbstractItemModel &model)
{
    QStringList ids;
    for (int row = 0; row < model.rowCount(); ++row) {
        ids.append(model.index(row, 0).data(static_cast<int>(BaseModel::BaseRole::ItemId)).toString());
    }
    return ids;
}

void SortedSystemTrayModelTest::testDefaultOrder()
{
    SystemTraySettings settings(m_config);

    MockTrayModel source({
        {u"hardware"_s, u"Hardware"_s},
        {u"zulu"_s, u"ApplicationStatus"_s},
        {u"alpha"_s, u"ApplicationStatus"_s},
        {u"unknown"_s, u"SomethingElse"_s},
    });

    SortedSystemTrayModel proxy(&settings);
    proxy.setSourceModel(&source);

    QCOMPARE(itemIds(proxy), (QStringList{u"unknown"_s, u"alpha"_s, u"zulu"_s, u"hardware"_s}));
}

void SortedSystemTrayModelTest::testDefaultOrderNotificationsFirst()
{
    SystemTraySettings settings(m_config);

    MockTrayModel source({
        {u"alpha"_s, u"ApplicationStatus"_s},
        {u"org.kde.plasma.notifications"_s, u"SystemServices"_s},
        {u"unknown"_s, u"UnknownCategory"_s},
    });

    SortedSystemTrayModel proxy(&settings);
    proxy.setSourceModel(&source);

    QCOMPARE(itemIds(proxy), (QStringList{u"org.kde.plasma.notifications"_s, u"unknown"_s, u"alpha"_s}));
}

void SortedSystemTrayModelTest::testCustomOrderMovesNotifications()
{
    SystemTraySettings settings(m_config);

    MockTrayModel source({
        {u"alpha"_s, u"ApplicationStatus"_s},
        {u"org.kde.plasma.notifications"_s, u"SystemServices"_s},
        {u"unknown"_s, u"UnknownCategory"_s},
    });

    SortedSystemTrayModel proxy(&settings);
    proxy.setSourceModel(&source);

    QCOMPARE(itemIds(proxy), (QStringList{u"org.kde.plasma.notifications"_s, u"unknown"_s, u"alpha"_s}));
    QVERIFY(saveManualOrder({u"alpha"_s, u"org.kde.plasma.notifications"_s}));

    QCOMPARE(itemIds(proxy), (QStringList{u"alpha"_s, u"org.kde.plasma.notifications"_s, u"unknown"_s}));
}

void SortedSystemTrayModelTest::testCustomOrderNoDuplicates()
{
    SystemTraySettings settings(m_config);

    MockTrayModel source({
        {u"a"_s, u"ApplicationStatus"_s},
        {u"b"_s, u"ApplicationStatus"_s},
        {u"c"_s, u"ApplicationStatus"_s},
    });

    SortedSystemTrayModel proxy(&settings);
    proxy.setSourceModel(&source);

    QVERIFY(saveManualOrder({u"c"_s, u"a"_s, u"b"_s}));

    QCOMPARE(itemIds(proxy), (QStringList{u"c"_s, u"a"_s, u"b"_s}));
}

void SortedSystemTrayModelTest::testCustomOrderWithDuplicateItemIds()
{
    SystemTraySettings settings(m_config);

    MockTrayModel source({
        {u"foo"_s, u"ApplicationStatus"_s},
        {u"foo"_s, u"ApplicationStatus"_s},
        {u"bar"_s, u"ApplicationStatus"_s},
    });

    SortedSystemTrayModel proxy(&settings);
    proxy.setSourceModel(&source);

    QVERIFY(saveManualOrder({u"foo"_s, u"bar"_s, u"foo"_s}));

    QCOMPARE(itemIds(proxy), (QStringList{u"foo"_s, u"bar"_s, u"foo"_s}));
    QCOMPARE(proxy.mapToSource(proxy.index(0, 0)).row(), 0);
    QCOMPARE(proxy.mapToSource(proxy.index(2, 0)).row(), 1);
}

void SortedSystemTrayModelTest::testUnlistedItemsFollowListedOnes()
{
    SystemTraySettings settings(m_config);

    MockTrayModel source({
        {u"app"_s, u"ApplicationStatus"_s},
        {u"hardware"_s, u"Hardware"_s},
        {u"communications"_s, u"Communications"_s},
        {u"unknown"_s, u"UnknownCategory"_s},
    });

    SortedSystemTrayModel proxy(&settings);
    proxy.setSourceModel(&source);

    QVERIFY(saveManualOrder({u"hardware"_s, u"app"_s}));

    QCOMPARE(itemIds(proxy), (QStringList{u"hardware"_s, u"app"_s, u"unknown"_s, u"communications"_s}));
}

void SortedSystemTrayModelTest::testCustomOrderIgnoredWhenGrouped()
{
    SystemTraySettings settings(m_config);

    MockTrayModel source({
        {u"a"_s, u"ApplicationStatus"_s},
        {u"b"_s, u"ApplicationStatus"_s},
        {u"c"_s, u"ApplicationStatus"_s},
    });

    SortedSystemTrayModel proxy(&settings);
    proxy.setSourceModel(&source);

    m_config->findItemByName(u"iconOrder"_s)->setProperty(QStringList{u"c"_s, u"a"_s, u"b"_s});
    QVERIFY(m_config->save());
    QCOMPARE(itemIds(proxy), (QStringList{u"a"_s, u"b"_s, u"c"_s}));

    m_config->findItemByName(u"manualIconOrder"_s)->setProperty(true);
    QVERIFY(m_config->save());
    QCOMPARE(itemIds(proxy), (QStringList{u"c"_s, u"a"_s, u"b"_s}));

    m_config->findItemByName(u"manualIconOrder"_s)->setProperty(false);
    QVERIFY(m_config->save());
    QCOMPARE(itemIds(proxy), (QStringList{u"a"_s, u"b"_s, u"c"_s}));
    QCOMPARE(settings.itemOrder(), (QStringList{u"c"_s, u"a"_s, u"b"_s}));
}

void SortedSystemTrayModelTest::testPreviewDiscardsOnClose()
{
    SystemTraySettings settings(m_config);
    MockTrayModel source({
        {u"alpha"_s, u"ApplicationStatus"_s},
        {u"org.kde.plasma.notifications"_s, u"SystemServices"_s},
    });
    SortedSystemTrayModel proxy(&settings);
    proxy.setSourceModel(&source);
    const QStringList automatic{u"org.kde.plasma.notifications"_s, u"alpha"_s};
    const QStringList manual{u"alpha"_s, u"org.kde.plasma.notifications"_s};

    {
        QObject editor;
        proxy.previewOrder(&editor, manual);
        QCOMPARE(itemIds(proxy), manual);
        QVERIFY(settings.itemOrder().isEmpty());
        QVERIFY(!settings.isManualItemOrder());

        proxy.clearOrderPreview(&editor);
        QCOMPARE(itemIds(proxy), automatic);
        proxy.previewOrder(&editor, manual);
        QCOMPARE(itemIds(proxy), manual);
    }
    QCOMPARE(itemIds(proxy), automatic);
}

void SortedSystemTrayModelTest::testAppliedPreviewReloadsAfterRestart()
{
    const MockTrayModel::Item temporary{u"temporary"_s, u"ApplicationStatus"_s};
    MockTrayModel source({
        {u"alpha"_s, u"ApplicationStatus"_s},
        temporary,
        {u"org.kde.plasma.notifications"_s, u"SystemServices"_s},
    });
    const QStringList manual{u"temporary"_s, u"alpha"_s, u"org.kde.plasma.notifications"_s};
    {
        SystemTraySettings settings(m_config);
        SortedSystemTrayModel proxy(&settings);
        proxy.setSourceModel(&source);
        QObject editor;
        proxy.previewOrder(&editor, manual);
        QCOMPARE(itemIds(proxy), manual);
        QVERIFY(saveManualOrder(manual));
        proxy.clearOrderPreview(&editor);
        QCOMPARE(itemIds(proxy), manual);

        proxy.previewOrder(&editor, {});
        QCOMPARE(itemIds(proxy), (QStringList{u"org.kde.plasma.notifications"_s, u"alpha"_s, u"temporary"_s}));
        proxy.clearOrderPreview(&editor);
        QCOMPARE(itemIds(proxy), manual);
    }

    source.remove(1);
    QFile schemaFile(QFINDTESTDATA("../main.xml"));
    KConfigLoader reloaded(m_tempDir->filePath(u"systraysettingsrc"_s), &schemaFile);
    SystemTraySettings settings(&reloaded);
    SortedSystemTrayModel proxy(&settings);
    proxy.setSourceModel(&source);
    QCOMPARE(itemIds(proxy), (QStringList{u"alpha"_s, u"org.kde.plasma.notifications"_s}));
    QCOMPARE(settings.itemOrder(), manual);
    source.append(temporary);
    QCOMPARE(itemIds(proxy), manual);
}

void SortedSystemTrayModelTest::testDuplicateRanksAfterSourceChanges()
{
    SystemTraySettings settings(m_config);
    MockTrayModel source({
        {u"dup"_s, u"ApplicationStatus"_s, u"First"_s},
        {u"dup"_s, u"ApplicationStatus"_s, u"Second"_s},
        {u"listed"_s, u"ApplicationStatus"_s, u"Listed"_s},
        {u"dup"_s, u"Hardware"_s, u"Third"_s},
        {u"other"_s, u"ApplicationStatus"_s, u"Other"_s},
    });
    SortedSystemTrayModel proxy(&settings);
    proxy.setSourceModel(&source);
    QAbstractItemModelTester tester(&proxy, QAbstractItemModelTester::FailureReportingMode::QtTest);
    QSignalSpy resetSpy(&proxy, &QAbstractItemModel::modelReset);
    QSignalSpy layoutSpy(&proxy, &QAbstractItemModel::layoutChanged);

    const auto names = [&proxy]() {
        QStringList result;
        for (int row = 0; row < proxy.rowCount(); ++row) {
            result.append(proxy.index(row, 0).data().toString());
        }
        return result;
    };

    QObject editor;
    proxy.previewOrder(&editor, {u"dup"_s, u"listed"_s, u"dup"_s});
    QCOMPARE(names(), (QStringList{u"First"_s, u"Listed"_s, u"Second"_s, u"Other"_s, u"Third"_s}));
    QCOMPARE(layoutSpy.count(), 1);
    QCOMPARE(layoutSpy.takeFirst().at(1).value<QAbstractItemModel::LayoutChangeHint>(), QAbstractItemModel::VerticalSortHint);

    QPersistentModelIndex second(proxy.index(2, 0));
    source.insert(0, {u"dup"_s, u"Hardware"_s, u"Inserted"_s});
    QCOMPARE(names(), (QStringList{u"Inserted"_s, u"Listed"_s, u"First"_s, u"Other"_s, u"Second"_s, u"Third"_s}));
    QCOMPARE(second.data().toString(), u"Second"_s);

    source.remove(0);
    QCOMPARE(names(), (QStringList{u"First"_s, u"Listed"_s, u"Second"_s, u"Other"_s, u"Third"_s}));
    QCOMPARE(second.row(), 2);

    source.setItemId(0, u"unlisted"_s);
    QCOMPARE(names(), (QStringList{u"Second"_s, u"Listed"_s, u"Third"_s, u"First"_s, u"Other"_s}));
    QCOMPARE(second.row(), 0);

    source.move(3, 1);
    QCOMPARE(names(), (QStringList{u"Third"_s, u"Listed"_s, u"Second"_s, u"First"_s, u"Other"_s}));
    QCOMPARE(second.row(), 2);

    source.reverseLayout();
    QCOMPARE(names(), (QStringList{u"Second"_s, u"Listed"_s, u"Third"_s, u"First"_s, u"Other"_s}));
    QCOMPARE(second.row(), 0);
    QCOMPARE(resetSpy.count(), 0);
}

void SortedSystemTrayModelTest::testManualOrderItemIdReads()
{
    for (const int count : {128, 512}) {
        MockTrayModel source(MockTrayModel::uniqueItems(count));
        SortedSystemTrayModel proxy(nullptr);
        proxy.setSourceModel(&source);
        QCOMPARE(proxy.rowCount(), count);
        QVERIFY(proxy.index(0, 0).isValid());
        source.takeItemIdReads();

        QObject editor;
        const QStringList order = MockTrayModel::reverseOrder(count);
        proxy.previewOrder(&editor, order);
        QVERIFY(proxy.index(0, 0).isValid());
        // Measure the sort itself. Reading proxy rows for the assertion below
        // would also read ItemId, so do it after taking the count.
        const int reads = source.takeItemIdReads();
        QVERIFY2(reads <= count, qPrintable(QStringLiteral("%1 ItemId reads for %2 rows").arg(reads).arg(count)));
        QCOMPARE(itemIds(proxy), order);
    }
}

QTEST_MAIN(SortedSystemTrayModelTest)

#include "sortedsystemtraymodeltest.moc"
