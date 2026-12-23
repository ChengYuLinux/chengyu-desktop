/*
    SPDX-FileCopyrightText: 2024 Nate Graham <nate@kde.org>

    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <kdedmodule.h>

#include <memory>

class QDialog;

class DonationMessage : public KDEDModule
{
    Q_OBJECT
public:
    DonationMessage(QObject *parent, const QList<QVariant> &);

    ~DonationMessage() override;

private:
    void donate(const QString &activationToken);
    static void suppressForYear(int year);

    std::unique_ptr<QDialog> m_donationDialog;
};
