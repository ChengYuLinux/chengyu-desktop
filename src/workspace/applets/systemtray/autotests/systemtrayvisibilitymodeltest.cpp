/*
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include <QAbstractItemModelTester>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QSignalSpy>
#include <QTest>

#include <memory>

#include "../sortedsystemtraymodel.h"
#include "../systemtrayvisibilitymodel.h"
#include "mocktraymodel.h"

using namespace Qt::StringLiterals;

class SystemTrayVisibilityModelTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void testQuickObjectsSurvivePreview();
};

void SystemTrayVisibilityModelTest::testQuickObjectsSurvivePreview()
{
    MockTrayModel source({
        {u"A"_s, u"ApplicationStatus"_s},
        {u"B"_s, u"ApplicationStatus"_s},
        {u"C"_s, u"ApplicationStatus"_s, {}, Plasma::Types::PassiveStatus},
        {u"D"_s, u"ApplicationStatus"_s, {}, Plasma::Types::PassiveStatus},
    });
    SortedSystemTrayModel sorted(nullptr);
    sorted.setSourceModel(&source);
    SystemTrayVisibilityModel active(&sorted, Plasma::Types::ActiveStatus);
    SystemTrayVisibilityModel hidden(&sorted, Plasma::Types::PassiveStatus);
    QAbstractItemModelTester activeTester(&active, QAbstractItemModelTester::FailureReportingMode::QtTest);
    QAbstractItemModelTester hiddenTester(&hidden, QAbstractItemModelTester::FailureReportingMode::QtTest);

    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData(R"qml(
        import QtQuick
        import QtQml.Models

        Window {
            id: root
            visible: true
            width: 200
            height: 100
            required property var activeModel
            required property var hiddenModel
            property int nextSerial: 0

            component GridProbe: GridView {
                width: 200
                height: 40
                cellWidth: 40
                cellHeight: 40
                delegate: Loader {
                    required property string itemId
                    property int serial
                    Component.onCompleted: serial = ++root.nextSerial
                    width: 40
                    height: 40
                    sourceComponent: Item {
                        property int serial
                        Component.onCompleted: serial = ++root.nextSerial
                    }
                }
            }

            component InstanceProbe: Instantiator {
                delegate: Connections {
                    required property QtObject applet
                    required property int row
                    required property string itemId
                    property int serial
                    Component.onCompleted: serial = ++root.nextSerial
                    target: applet
                }
            }

            GridProbe { id: activeGrid; model: root.activeModel }
            GridProbe { id: hiddenGrid; model: root.hiddenModel; y: 40 }
            InstanceProbe { id: activeInstances; model: root.activeModel }
            InstanceProbe { id: hiddenInstances; model: root.hiddenModel }

            function mappedIndex() {
                let index = hiddenGrid.model.index(0, 0);
                while (index.valid && index.model.hasOwnProperty("mapToSource")) {
                    index = index.model.mapToSource(index);
                }
                return index;
            }

            function snapshot() {
                activeGrid.forceLayout();
                hiddenGrid.forceLayout();
                return [activeGrid, hiddenGrid].map(grid => {
                    return Array.from({ length: grid.count }, (_, index) => {
                        const obj = grid.itemAtIndex(index);
                        return obj && obj.item ? [obj.itemId, obj.serial, obj.item.serial] : [];
                    });
                }).concat([activeInstances, hiddenInstances].map(instances => {
                    return Array.from({ length: instances.count }, (_, index) => {
                        const obj = instances.objectAt(index);
                        return obj ? [obj.itemId, obj.serial] : [];
                    });
                }));
            }
        }
    )qml", QUrl());
    std::unique_ptr<QObject> root(component.createWithInitialProperties({
        {u"activeModel"_s, QVariant::fromValue(&active)},
        {u"hiddenModel"_s, QVariant::fromValue(&hidden)},
    }));
    QVERIFY2(root, qPrintable(component.errorString()));

    const auto snapshot = [&root]() {
        QVariant snapshot;
        QMetaObject::invokeMethod(root.get(), "snapshot", Q_RETURN_ARG(QVariant, snapshot));
        const auto lists = snapshot.toList();
        QList<QVariantList> result;
        for (const QVariant &list : lists) {
            result.append(list.toList());
        }
        return result;
    };

    QList<QVariantList> initial;
    QTRY_VERIFY(([&] {
        initial = snapshot();
        return initial.size() == 4 && std::ranges::all_of(initial, [](const QVariantList &list) {
            return list.size() == 2 && !list.at(0).toList().isEmpty() && !list.at(1).toList().isEmpty();
        });
    })());
    const auto assertIds = [](const QList<QVariantList> &state, const QString &activeFirst, const QString &hiddenFirst) {
        QCOMPARE(state.at(0).at(0).toList().at(0).toString(), activeFirst);
        QCOMPARE(state.at(1).at(0).toList().at(0).toString(), hiddenFirst);
    };
    assertIds(initial, u"A"_s, u"C"_s);
    const auto mappedIndex = [&root]() {
        QVariant index;
        QMetaObject::invokeMethod(root.get(), "mappedIndex", Q_RETURN_ARG(QVariant, index));
        return index.value<QModelIndex>();
    };
    QCOMPARE(mappedIndex(), source.index(2, 0));

    QSignalSpy activeMoves(&active, &QAbstractItemModel::rowsMoved);
    QSignalSpy hiddenMoves(&hidden, &QAbstractItemModel::rowsMoved);
    QObject editor;
    sorted.previewOrder(&editor, {u"A"_s, u"B"_s, u"C"_s, u"D"_s});
    QCoreApplication::processEvents();
    QCOMPARE(snapshot(), initial);
    QCOMPARE(activeMoves.count(), 0);
    QCOMPARE(hiddenMoves.count(), 0);

    auto reversed = initial;
    for (auto &list : reversed) {
        std::ranges::reverse(list);
    }
    const QStringList reverseOrder{u"D"_s, u"C"_s, u"B"_s, u"A"_s};
    sorted.previewOrder(&editor, reverseOrder);
    QTRY_COMPARE(snapshot(), reversed);
    QCOMPARE(activeMoves.count(), 1);
    QCOMPARE(hiddenMoves.count(), 1);
    QCOMPARE(mappedIndex(), source.index(3, 0));

    sorted.clearOrderPreview(&editor);
    QTRY_COMPARE(snapshot(), initial);

    active.setMembershipFrozen(true);
    hidden.setMembershipFrozen(true);
    QSignalSpy activeChanges(&active, &QAbstractItemModel::dataChanged);
    source.setStatus(0, Plasma::Types::PassiveStatus);
    QCOMPARE(activeChanges.count(), 1);
    QCOMPARE(activeChanges.first().at(2).value<QList<int>>(), QList<int>{static_cast<int>(BaseModel::BaseRole::EffectiveStatus)});
    QCOMPARE(snapshot(), initial);
    sorted.previewOrder(&editor, reverseOrder);
    QTRY_COMPARE(snapshot(), reversed);

    active.setMembershipFrozen(false);
    hidden.setMembershipFrozen(false);
    QTRY_VERIFY(([&] {
        const auto closed = snapshot();
        return closed.at(0).size() == 1 && closed.at(1).size() == 3 && closed.at(2).size() == 1 && closed.at(3).size() == 3
            && closed.at(0).at(0) == reversed.at(0).at(0) && closed.at(1).sliced(0, 2) == reversed.at(1)
            && closed.at(2).at(0) == reversed.at(2).at(0) && closed.at(3).sliced(0, 2) == reversed.at(3);
    })());

    active.setMembershipFrozen(true);
    hidden.setMembershipFrozen(true);
    const QPersistentModelIndex hiddenD(hidden.index(0, 0));
    source.append({u"E"_s, u"ApplicationStatus"_s, {}, Plasma::Types::PassiveStatus});
    QCOMPARE(hidden.rowCount(), 4);
    source.remove(2);
    QCOMPARE(hidden.rowCount(), 3);
    QCOMPARE(hiddenD.data(Qt::DisplayRole).toString(), u"D"_s);
}

QTEST_MAIN(SystemTrayVisibilityModelTest)

#include "systemtrayvisibilitymodeltest.moc"
