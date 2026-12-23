/*
    SPDX-FileCopyrightText: 2024 Nate Graham <nate@kde.org>

    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "donationmessage.h"
#include "donationmessage_debug.h"

#include <QCursor>
#include <QDate>
#include <QDialog>
#include <QDialogButtonBox>
#include <QGuiApplication>
#include <QLabel>
#include <QLoggingCategory>
#include <QPixmap>
#include <QScreen>
#include <QStandardPaths>
#include <QVBoxLayout>

#include <KConfigGroup>
#include <KLocalizedString>
#include <KNotification>
#include <KPluginFactory>
#include <KSharedConfig>
#include <KWindowSystem>

using namespace Qt::StringLiterals;

K_PLUGIN_CLASS_WITH_JSON(DonationMessage, "donationmessage.json")

// Otherwise KSharedConfig::openStateConfig() puts it in ~/.local/share/kded6
static const QString STATE_FILE_NAME = QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + u"/plasmashellstaterc"_s;
static const QString DATE_FORMAT = u"yyyy-MM-dd"_s;
static const QString GENERAL_GROUP_NAME = u"General"_s;
static const QString SYSTEM_INSTALL_DATE_KEY_NAME = u"SystemInstallDate"_s;
static const QString DONATION_GROUP_NAME = u"ShowDonationMessage"_s;
static const QString LAST_DONATION_KEY_NAME = u"yearLastSuppressedOrDonated"_s;
static const int SHOW_IN_MONTH = 12;
static const int MIN_INSTALLED_DAYS_BEFORE_ASKING = 14;

DonationMessage::DonationMessage(QObject *parent, const QList<QVariant> &)
    : KDEDModule(parent)
{
    const QDate currentDate = QDate::currentDate();
    const int currentYear = currentDate.year();
    const int currentMonth = currentDate.month();

    KSharedConfigPtr config = KSharedConfig::openStateConfig(STATE_FILE_NAME);

    KConfigGroup generalGroup(config, GENERAL_GROUP_NAME);
    const QString systemInstallDate = generalGroup.readEntry(SYSTEM_INSTALL_DATE_KEY_NAME, QString());

    if (systemInstallDate.isEmpty()) {
        const QString systemInstallDateString = currentDate.toString(DATE_FORMAT);
        generalGroup.writeEntry(SYSTEM_INSTALL_DATE_KEY_NAME, systemInstallDateString);

        qCDebug(DONATION_MESSAGE) << "User just installed the system and has not had time to form an impression of it yet; not asking for a donation now.";
        return;
    }

    if (QDate::fromString(systemInstallDate, DATE_FORMAT).daysTo(currentDate) < MIN_INSTALLED_DAYS_BEFORE_ASKING) {
        qCDebug(DONATION_MESSAGE) << "User hasn't even been using the system for 2 weeks and has probably not had time to form an impression of it yet; not "
                                     "asking for a donation now.";
        return;
    }

    KConfigGroup donationGroup(config, DONATION_GROUP_NAME);
    const QString yearLastSuppressedOrDonated = donationGroup.readEntry(LAST_DONATION_KEY_NAME, QString());

    if (yearLastSuppressedOrDonated.toInt() == currentYear) {
        qCDebug(DONATION_MESSAGE) << "Already suppressed the donation message or donated this year; not asking again now.";
        return;
    }

    if (currentMonth != SHOW_IN_MONTH) {
        qCDebug(DONATION_MESSAGE) << "Haven't asked for a donation yet in" << currentYear << "but it's not month" << SHOW_IN_MONTH << "; not asking now.";
        return;
    }

    qCDebug(DONATION_MESSAGE) << "Haven't suppressed the donation message or donated this year, and it's month" << SHOW_IN_MONTH << "; asking now!";

    auto *notification = new KNotification(u"ShowDonationMessage"_s, KNotification::NotificationFlag::Persistent, this);
    notification->setComponentName(u"donationmessage"_s);
    notification->setTitle(i18nc("@title of a system notification", "Donate to Chengyu Desktop"));
    notification->setText(i18nc("@info body text of a system notification",
                                "Support development of Chengyu Desktop with a WeChat Pay donation."));

    const QString donateActionText = i18nc("@action:button Make a donation now; translate this in as short a form as possible", "Donate…");
    const QString dontShowAgainActionText = i18nc("@action:button don't donate this year; translate this in as short a form as possible", "No Thanks");

    const auto showDonationDialog = [this, notification] {
        donate(notification->xdgActivationToken());
    };
    const KNotificationAction *defaultDonateAction = notification->addDefaultAction(donateActionText);
    connect(defaultDonateAction, &KNotificationAction::activated, this, showDonationDialog);

    const KNotificationAction *donateAction = notification->addAction(donateActionText);
    connect(donateAction, &KNotificationAction::activated, this, showDonationDialog);

    const KNotificationAction *dontShowAgainAction = notification->addAction(dontShowAgainActionText);
    connect(dontShowAgainAction, &KNotificationAction::activated, notification, &KNotification::close);

    // Everything you can do with the notification ends up here
    connect(notification, &KNotification::closed, this, [currentYear] {
        suppressForYear(currentYear);
    });

    notification->sendEvent();
}

DonationMessage::~DonationMessage() = default;

void DonationMessage::donate(const QString &activationToken)
{
    if (!m_donationDialog) {
        auto *screen = QGuiApplication::screenAt(QCursor::pos());
        if (!screen) {
            screen = QGuiApplication::primaryScreen();
        }
        if (!screen) {
            return;
        }

        m_donationDialog = std::make_unique<QDialog>();
        auto *dialog = m_donationDialog.get();
        dialog->setAttribute(Qt::WA_QuitOnClose, false);
        dialog->setWindowTitle(i18nc("@title:window", "Donate to Chengyu Desktop"));

        auto *layout = new QVBoxLayout(dialog);
        auto *instructions = new QLabel(i18nc("@info", "Scan this QR code with WeChat Pay to make a donation."), dialog);
        instructions->setTextFormat(Qt::PlainText);
        instructions->setWordWrap(true);
        layout->addWidget(instructions);

        dialog->setScreen(screen);
        const QSize bounds = (screen->availableGeometry().size() * 0.7).boundedTo(QSize(420, 560));
        const qreal scale = screen->devicePixelRatio();
        const QPixmap source(u":/chengyu/donationmessage/donation-qr.png"_s);
        QPixmap image = source.scaled((bounds * scale).boundedTo(source.size()), Qt::KeepAspectRatio, Qt::SmoothTransformation);
        image.setDevicePixelRatio(scale);

        auto *qrCode = new QLabel(dialog);
        qrCode->setPixmap(image);
        qrCode->setAlignment(Qt::AlignCenter);
        layout->addWidget(qrCode);

        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, dialog);
        connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
        layout->addWidget(buttons);
    }

    KWindowSystem::setCurrentXdgActivationToken(activationToken);
    m_donationDialog->show();
    KWindowSystem::activateWindow(m_donationDialog->windowHandle());
}

void DonationMessage::suppressForYear(int year)
{
    qCDebug(DONATION_MESSAGE) << "Not showing a donation message again this year.";

    KSharedConfigPtr config = KSharedConfig::openStateConfig(STATE_FILE_NAME);
    KConfigGroup group(config, DONATION_GROUP_NAME);
    group.writeEntry(LAST_DONATION_KEY_NAME, year);
}

#include "donationmessage.moc"

#include "moc_donationmessage.cpp"
