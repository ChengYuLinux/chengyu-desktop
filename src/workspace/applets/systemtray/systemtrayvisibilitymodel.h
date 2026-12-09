/*
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <QAbstractListModel>
#include <QPointer>

class SystemTrayVisibilityModel : public QAbstractListModel
{
    Q_OBJECT

public:
    SystemTrayVisibilityModel(QAbstractItemModel *source, int status, QObject *parent = nullptr);

    void setMembershipFrozen(bool frozen);
    Q_INVOKABLE QModelIndex mapToSource(const QModelIndex &index) const;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

private:
    QList<QPersistentModelIndex> buildRows(int insertedFirst = -1, int insertedLast = -1) const;
    void synchronize(int insertedFirst = -1, int insertedLast = -1);

    QPointer<QAbstractItemModel> m_source;
    const int m_status;
    bool m_membershipFrozen = false;
    QList<QPersistentModelIndex> m_rows;
};
