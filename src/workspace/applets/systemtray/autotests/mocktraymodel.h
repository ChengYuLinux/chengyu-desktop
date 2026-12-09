/*
    SPDX-FileCopyrightText: 2026 Ramil Nurmanov <ramil2004nur@gmail.com>

    SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
*/

#pragma once

#include <QAbstractListModel>
#include <algorithm>
#include <utility>

#include "../systemtraymodel.h"

class MockTrayModel : public QAbstractListModel
{
public:
    struct Item {
        QString itemId;
        QString category;
        QString name = {};
        int status = Plasma::Types::ActiveStatus;
    };

    explicit MockTrayModel(const QList<Item> &items = {})
        : m_items(items)
    {
    }

    void append(const Item &item)
    {
        insert(m_items.size(), item);
    }

    void insert(int row, const Item &item)
    {
        beginInsertRows(QModelIndex(), row, row);
        m_items.insert(row, item);
        endInsertRows();
    }

    void reverseLayout()
    {
        Q_EMIT layoutAboutToBeChanged({}, VerticalSortHint);
        const auto previous = persistentIndexList();
        std::ranges::reverse(m_items);
        QModelIndexList updated;
        updated.reserve(previous.size());
        for (const QModelIndex &oldIndex : previous) {
            updated.append(index(m_items.size() - 1 - oldIndex.row(), oldIndex.column()));
        }
        changePersistentIndexList(previous, updated);
        Q_EMIT layoutChanged({}, VerticalSortHint);
    }

    void setItemId(int row, const QString &id)
    {
        m_items[row].itemId = id;
        Q_EMIT dataChanged(index(row, 0), index(row, 0), {static_cast<int>(BaseModel::BaseRole::ItemId)});
    }

    int takeItemIdReads() const
    {
        return std::exchange(m_itemIdReads, 0);
    }

    static QList<Item> uniqueItems(int count)
    {
        QList<Item> items;
        items.reserve(count);
        for (int row = 0; row < count; ++row) {
            items.append({QString::number(row), QStringLiteral("ApplicationStatus"), QString::number(row)});
        }
        return items;
    }

    static QStringList reverseOrder(int count)
    {
        QStringList order;
        order.reserve(count);
        for (int row = count - 1; row >= 0; --row) {
            order.append(QString::number(row));
        }
        return order;
    }

    void remove(int row)
    {
        beginRemoveRows(QModelIndex(), row, row);
        m_items.removeAt(row);
        endRemoveRows();
    }

    void move(int from, int to)
    {
        beginMoveRows(QModelIndex(), from, from, QModelIndex(), to > from ? to + 1 : to);
        m_items.move(from, to);
        endMoveRows();
    }

    void setStatus(int row, int status)
    {
        m_items[row].status = status;
        Q_EMIT dataChanged(index(row, 0), index(row, 0), {static_cast<int>(BaseModel::BaseRole::EffectiveStatus)});
    }

    void setName(int row, const QString &name, const QList<int> &roles = {Qt::DisplayRole})
    {
        m_items[row].name = name;
        Q_EMIT dataChanged(index(row, 0), index(row, 0), roles);
    }

    int rowCount(const QModelIndex &parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : m_items.size();
    }

    QVariant data(const QModelIndex &index, int role) const override
    {
        if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
            return {};
        }
        const Item &item = m_items.at(index.row());
        switch (role) {
        case Qt::DisplayRole:
            return item.name.isEmpty() ? item.itemId : item.name;
        case static_cast<int>(BaseModel::BaseRole::ItemId):
            ++m_itemIdReads;
            return item.itemId;
        case static_cast<int>(BaseModel::BaseRole::Category):
            return item.category;
        case static_cast<int>(BaseModel::BaseRole::EffectiveStatus):
            return item.status;
        case Qt::UserRole + 10000:
            return QVariant::fromValue<QObject *>(nullptr);
        default:
            return {};
        }
    }

    QHash<int, QByteArray> roleNames() const override
    {
        return {
            {Qt::DisplayRole, QByteArrayLiteral("displayText")},
            {static_cast<int>(BaseModel::BaseRole::EffectiveStatus), QByteArrayLiteral("effectiveStatus")},
            {Qt::UserRole + 10000, QByteArrayLiteral("applet")},
            {static_cast<int>(BaseModel::BaseRole::ItemId), QByteArrayLiteral("itemId")},
            {static_cast<int>(BaseModel::BaseRole::Category), QByteArrayLiteral("category")},
        };
    }

private:
    QList<Item> m_items;
    mutable int m_itemIdReads = 0;
};
