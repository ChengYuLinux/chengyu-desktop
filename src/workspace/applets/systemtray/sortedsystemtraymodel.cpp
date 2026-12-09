/*
    SPDX-FileCopyrightText: 2019 Konrad Materka <materka@gmail.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "sortedsystemtraymodel.h"
#include "systemtraymodel.h"
#include "systemtraysettings.h"

#include <utility>

static const QList<QString> s_categoryOrder = {
    QStringLiteral("UnknownCategory"),
    QStringLiteral("ApplicationStatus"),
    QStringLiteral("Communications"),
    QStringLiteral("SystemServices"),
    QStringLiteral("Hardware"),
};

static constexpr int s_itemIdRole = static_cast<int>(BaseModel::BaseRole::ItemId);
static constexpr int s_categoryRole = static_cast<int>(BaseModel::BaseRole::Category);

const QStringList &SystemTrayItemOrder::order() const
{
    return m_order;
}

bool SystemTrayItemOrder::setOrder(const QStringList &order)
{
    if (m_order == order) {
        return false;
    }
    m_order = order;
    m_positions.clear();
    for (int rank = 0; rank < m_order.size(); ++rank) {
        const QString &id = m_order.at(rank);
        if (!id.isEmpty()) {
            m_positions[id].append(rank);
        }
    }
    return true;
}

SystemTrayItemOrder::SourceRanks SystemTrayItemOrder::rankRows(const QAbstractItemModel *source) const
{
    SourceRanks result;
    if (m_order.isEmpty() || !source) {
        return result;
    }

    result.values.resize(source->rowCount(), -1);
    QHash<QString, int> occurrences;
    for (int row = 0; row < result.values.size(); ++row) {
        const QString id = source->index(row, 0).data(s_itemIdRole).toString();
        const auto positions = m_positions.constFind(id);
        if (positions == m_positions.cend()) {
            continue;
        }

        const int occurrence = occurrences[id]++;
        result.values[row] = positions->value(occurrence, -1);
        result.hasRankedDuplicates |= occurrence > 0;
    }
    return result;
}

SortedSystemTrayModel::SortedSystemTrayModel(QPointer<SystemTraySettings> settings, QObject *parent)
    : QSortFilterProxyModel(parent)
    , m_settings(settings)
{
    setSortLocaleAware(true);
    // Qt's incremental data-change sort can only move the changed row. An ID
    // change may also assign new ranks to other occurrences. Sort explicitly
    // so Qt emits VerticalSortHint and preserves persistent proxy indexes.
    setDynamicSortFilter(false);
    sort(0);
    updateOrder();

    if (m_settings) {
        connect(m_settings.data(), &SystemTraySettings::itemOrderChanged, this, [this]() {
            if (m_previewOrder == savedOrder()) {
                clearOrderPreview();
            } else if (!m_previewOrder) {
                updateOrder();
            }
        });
    }
}

void SortedSystemTrayModel::setSourceModel(QAbstractItemModel *source)
{
    if (source == sourceModel()) {
        return;
    }
    for (const auto &connection : std::as_const(m_sourceConnections)) {
        disconnect(connection);
    }
    m_sourceConnections.clear();
    m_sourceRanks.reset();
    m_hadRankedDuplicates = false;

    if (source) {
        const auto clearRanks = [this]() {
            m_sourceRanks.reset();
        };
        const auto rowsChanged = [this]() {
            m_hadRankedDuplicates = m_sourceRanks && m_sourceRanks->hasRankedDuplicates;
            m_sourceRanks.reset();
        };
        // These connections precede Qt's source connections. Qt can compare
        // rows during its own insertion or layout handling, so it must see a
        // fresh snapshot as soon as the source's changed signal is delivered.
        m_sourceConnections = {
            connect(source, &QAbstractItemModel::rowsInserted, this, clearRanks),
            connect(source, &QAbstractItemModel::rowsRemoved, this, rowsChanged),
            connect(source, &QAbstractItemModel::rowsMoved, this, clearRanks),
            connect(source, &QAbstractItemModel::layoutChanged, this, clearRanks),
            connect(source, &QAbstractItemModel::modelReset, this, clearRanks),
            connect(source, &QAbstractItemModel::dataChanged, this, [clearRanks](const QModelIndex &, const QModelIndex &, const QList<int> &roles) {
                if (roles.isEmpty() || roles.contains(s_itemIdRole)) {
                    clearRanks();
                }
            }),
        };
    }

    QSortFilterProxyModel::setSourceModel(source);
    if (source) {
        // Qt has finished updating the row mapping before these slots run.
        // With dynamic sorting disabled, it inserts new rows in source order.
        m_sourceConnections.append(connect(source, &QAbstractItemModel::rowsInserted, this, &SortedSystemTrayModel::resort));
        m_sourceConnections.append(connect(source, &QAbstractItemModel::rowsRemoved, this, [this]() {
            if (std::exchange(m_hadRankedDuplicates, false)) {
                resort();
            }
        }));
        m_sourceConnections.append(connect(source, &QAbstractItemModel::modelReset, this, &SortedSystemTrayModel::resort));
        m_sourceConnections.append(connect(
            source, &QAbstractItemModel::dataChanged, this, [this](const QModelIndex &, const QModelIndex &, const QList<int> &roles) {
                if (roles.isEmpty() || roles.contains(Qt::DisplayRole) || roles.contains(s_itemIdRole) || roles.contains(s_categoryRole)) {
                    resort();
                }
            }));
        resort();
    }
}

const SystemTrayItemOrder::SourceRanks &SortedSystemTrayModel::sourceRanks() const
{
    if (!m_sourceRanks) {
        m_sourceRanks = m_itemOrder.rankRows(sourceModel());
    }
    return *m_sourceRanks;
}

bool SortedSystemTrayModel::lessThan(const QModelIndex &left, const QModelIndex &right) const
{
    return compare(left, right, sourceRanks().values) < 0;
}

void SortedSystemTrayModel::resort()
{
    sort(sortColumn(), sortOrder());
}

void SortedSystemTrayModel::updateOrder()
{
    if (m_itemOrder.setOrder(m_previewOrder.value_or(savedOrder()))) {
        m_sourceRanks.reset();
        resort();
    }
}

QStringList SortedSystemTrayModel::savedOrder() const
{
    return m_settings && m_settings->isManualItemOrder() ? m_settings->itemOrder() : QStringList();
}

void SortedSystemTrayModel::previewOrder(QObject *editor, const QStringList &order)
{
    if (!editor) {
        return;
    }
    if (order == savedOrder()) {
        clearOrderPreview(editor);
        return;
    }
    if (m_editor != editor) {
        disconnect(m_editorDestroyed);
        m_editor = editor;
        m_editorDestroyed = connect(editor, &QObject::destroyed, this, [this]() {
            clearOrderPreview();
        });
    }
    if (m_previewOrder != order) {
        m_previewOrder = order;
        updateOrder();
    }
}

void SortedSystemTrayModel::clearOrderPreview(QObject *editor)
{
    if (m_editor == editor) {
        clearOrderPreview();
    }
}

void SortedSystemTrayModel::clearOrderPreview()
{
    if (!m_previewOrder) {
        return;
    }
    disconnect(m_editorDestroyed);
    m_editor.clear();
    m_previewOrder.reset();
    updateOrder();
}

int SortedSystemTrayModel::compare(const QModelIndex &left, const QModelIndex &right, const QList<int> &ranks)
{
    if (!ranks.isEmpty()) {
        const int leftIndex = ranks.at(left.row());
        const int rightIndex = ranks.at(right.row());
        if (leftIndex != -1 && rightIndex != -1) {
            return leftIndex - rightIndex;
        }
        if (leftIndex != -1 || rightIndex != -1) {
            return leftIndex != -1 ? -1 : 1;
        }
    } else {
        const bool leftIsNotifications = left.data(static_cast<int>(BaseModel::BaseRole::ItemId)).toString() == QLatin1String("org.kde.plasma.notifications");
        const bool rightIsNotifications = right.data(static_cast<int>(BaseModel::BaseRole::ItemId)).toString() == QLatin1String("org.kde.plasma.notifications");
        if (leftIsNotifications != rightIsNotifications) {
            return leftIsNotifications ? -1 : 1;
        }
    }

    return compareByCategory(left, right);
}

int SortedSystemTrayModel::compareByCategory(const QModelIndex &left, const QModelIndex &right)
{
    const int categoriesComparison = s_categoryOrder.indexOf(category(left)) - s_categoryOrder.indexOf(category(right));
    if (categoriesComparison != 0) {
        return categoriesComparison;
    }

    return QString::localeAwareCompare(left.data(Qt::DisplayRole).toString(), right.data(Qt::DisplayRole).toString());
}

QString SortedSystemTrayModel::category(const QModelIndex &index)
{
    const QString category = index.data(static_cast<int>(BaseModel::BaseRole::Category)).toString();
    return s_categoryOrder.contains(category) ? category : QStringLiteral("UnknownCategory");
}

#include "moc_sortedsystemtraymodel.cpp"
