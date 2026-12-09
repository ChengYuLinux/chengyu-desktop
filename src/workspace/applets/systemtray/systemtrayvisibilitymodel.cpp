/*
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "systemtrayvisibilitymodel.h"

#include "systemtraymodel.h"

#include <QSet>

static constexpr int s_effectiveStatusRole = static_cast<int>(BaseModel::BaseRole::EffectiveStatus);

SystemTrayVisibilityModel::SystemTrayVisibilityModel(QAbstractItemModel *source, int status, QObject *parent)
    : QAbstractListModel(parent)
    , m_source(source)
    , m_status(status)
    , m_rows(buildRows())
{
    connect(source, &QAbstractItemModel::rowsInserted, this, [this](const QModelIndex &, int first, int last) {
        synchronize(first, last);
    });
    connect(source, &QAbstractItemModel::rowsAboutToBeRemoved, this, [this](const QModelIndex &, int first, int last) {
        for (int row = m_rows.size() - 1; row >= 0; --row) {
            if (m_rows.at(row).row() >= first && m_rows.at(row).row() <= last) {
                beginRemoveRows({}, row, row);
                m_rows.removeAt(row);
                endRemoveRows();
            }
        }
    });
    connect(source, &QAbstractItemModel::rowsMoved, this, [this] {
        synchronize();
    });
    connect(source, &QAbstractItemModel::layoutChanged, this, [this] {
        synchronize();
    });
    connect(source, &QAbstractItemModel::dataChanged, this, [this](const QModelIndex &first, const QModelIndex &last, const QList<int> &roles) {
        if (!m_membershipFrozen && (roles.isEmpty() || roles.contains(s_effectiveStatusRole))) {
            synchronize();
        }
        for (int row = 0; row < m_rows.size(); ++row) {
            const int sourceRow = m_rows.at(row).row();
            if (sourceRow >= first.row() && sourceRow <= last.row()) {
                const QModelIndex changed = index(row, 0);
                Q_EMIT dataChanged(changed, changed, roles);
            }
        }
    });
    connect(source, &QObject::destroyed, this, [this] {
        beginResetModel();
        m_rows.clear();
        endResetModel();
    });
    connect(source, &QAbstractItemModel::modelAboutToBeReset, this, [this] {
        beginResetModel();
        m_rows.clear();
    });
    connect(source, &QAbstractItemModel::modelReset, this, [this] {
        m_rows = buildRows(0, m_source->rowCount() - 1);
        endResetModel();
    });
}

void SystemTrayVisibilityModel::setMembershipFrozen(bool frozen)
{
    if (m_membershipFrozen == frozen) {
        return;
    }
    m_membershipFrozen = frozen;
    if (!frozen) {
        synchronize();
    }
}

int SystemTrayVisibilityModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

QModelIndex SystemTrayVisibilityModel::mapToSource(const QModelIndex &index) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid)) {
        return {};
    }
    return m_rows.at(index.row());
}

QVariant SystemTrayVisibilityModel::data(const QModelIndex &index, int role) const
{
    return mapToSource(index).data(role);
}

QHash<int, QByteArray> SystemTrayVisibilityModel::roleNames() const
{
    return m_source ? m_source->roleNames() : QAbstractListModel::roleNames();
}

QList<QPersistentModelIndex> SystemTrayVisibilityModel::buildRows(int insertedFirst, int insertedLast) const
{
    QList<QPersistentModelIndex> rows;
    if (!m_source) {
        return rows;
    }

    const QSet<QPersistentModelIndex> members = m_membershipFrozen ? QSet<QPersistentModelIndex>(m_rows.cbegin(), m_rows.cend())
                                                                 : QSet<QPersistentModelIndex>();
    const int count = m_source->rowCount();
    rows.reserve(count);
    for (int row = 0; row < count; ++row) {
        const QPersistentModelIndex sourceIndex(m_source->index(row, 0));
        // New rows can join while the popup is open. Existing rows keep their group.
        const bool matches = !m_membershipFrozen || (row >= insertedFirst && row <= insertedLast)
            ? sourceIndex.data(s_effectiveStatusRole).toInt() == m_status
            : members.contains(sourceIndex);
        if (matches) {
            rows.append(sourceIndex);
        }
    }
    return rows;
}

void SystemTrayVisibilityModel::synchronize(int insertedFirst, int insertedLast)
{
    const auto rows = buildRows(insertedFirst, insertedLast);
    if (rows == m_rows) {
        return;
    }
    const QSet<QPersistentModelIndex> desired(rows.cbegin(), rows.cend());
    for (int row = m_rows.size() - 1; row >= 0; --row) {
        if (!desired.contains(m_rows.at(row))) {
            beginRemoveRows({}, row, row);
            m_rows.removeAt(row);
            endRemoveRows();
        }
    }
    for (int target = 0; target < rows.size(); ++target) {
        const int current = m_rows.indexOf(rows.at(target), target);
        if (current == -1) {
            beginInsertRows({}, target, target);
            m_rows.insert(target, rows.at(target));
            endInsertRows();
        } else if (current != target) {
            beginMoveRows({}, current, current, {}, target);
            m_rows.move(current, target);
            endMoveRows();
        }
    }
}

#include "moc_systemtrayvisibilitymodel.cpp"
