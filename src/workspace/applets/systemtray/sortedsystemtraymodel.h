/*
    SPDX-FileCopyrightText: 2019 Konrad Materka <materka@gmail.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <QHash>
#include <QPointer>
#include <QSortFilterProxyModel>

#include <optional>

class SystemTraySettings;

class SystemTrayItemOrder
{
public:
    struct SourceRanks {
        QList<int> values;
        bool hasRankedDuplicates = false;
    };

    const QStringList &order() const;
    bool setOrder(const QStringList &order);
    SourceRanks rankRows(const QAbstractItemModel *source) const;

private:
    QStringList m_order;
    QHash<QString, QList<int>> m_positions;
};

class SortedSystemTrayModel : public QSortFilterProxyModel
{
    Q_OBJECT
public:
    explicit SortedSystemTrayModel(QPointer<SystemTraySettings> settings, QObject *parent = nullptr);

    void setSourceModel(QAbstractItemModel *source) override;

    static int compare(const QModelIndex &left, const QModelIndex &right, const QList<int> &ranks);
    static int compareByCategory(const QModelIndex &left, const QModelIndex &right);

    static QString category(const QModelIndex &index);

    Q_INVOKABLE void previewOrder(QObject *editor, const QStringList &order);
    Q_INVOKABLE void clearOrderPreview(QObject *editor);

protected:
    bool lessThan(const QModelIndex &source_left, const QModelIndex &source_right) const override;

private:
    const SystemTrayItemOrder::SourceRanks &sourceRanks() const;
    void updateOrder();
    void resort();
    QStringList savedOrder() const;
    void clearOrderPreview();

    QPointer<SystemTraySettings> m_settings;
    QPointer<QObject> m_editor;
    QMetaObject::Connection m_editorDestroyed;
    std::optional<QStringList> m_previewOrder;
    SystemTrayItemOrder m_itemOrder;
    mutable std::optional<SystemTrayItemOrder::SourceRanks> m_sourceRanks;
    QList<QMetaObject::Connection> m_sourceConnections;
    bool m_hadRankedDuplicates = false;
};
