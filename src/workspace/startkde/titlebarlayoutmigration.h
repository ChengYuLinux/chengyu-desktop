// SPDX-License-Identifier: LGPL-2.0-or-later

#pragma once

#include <KConfig>
#include <KConfigGroup>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>

#include <cstdio>

namespace Chengyu
{
// XDG_CONFIG_DIRS must already include the active profile's kdedefaults.
// Returns false on error. A busy kwinrc can be retried at the next login.
[[nodiscard]] inline bool migrateTitleBarLayout(const QString &prefix, const QString &selectedProfile)
{
    const QString configHome = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    const QFileInfo profile(selectedProfile);
    if (prefix.isEmpty() || !profile.isAbsolute() || !profile.isDir() || profile.isSymLink()
        || QDir::cleanPath(selectedProfile) != QDir::cleanPath(configHome)) {
        return true;
    }

    const QString fileName = QStringLiteral("kwinrc");
    const QFileInfo activeFile(QDir(configHome).filePath(fileName));
    const QFileInfo shippedFile(QDir(prefix).filePath(QStringLiteral("etc/xdg/kwinrc")));
    if (!shippedFile.isFile()) {
        return true;
    }

    const QString groupName = QStringLiteral("org.kde.kdecoration2");
    constexpr auto leftKey = "ButtonsOnLeft";
    constexpr auto rightKey = "ButtonsOnRight";
    const QString oldLeft = QStringLiteral("XIA");
    const QString newRight = QStringLiteral("IAX");
    const KConfig shippedConfig(shippedFile.filePath(), KConfig::SimpleConfig);
    const KConfigGroup shipped = shippedConfig.group(groupName);
    if (!shipped.hasKey(leftKey) || !shipped.readEntry(leftKey, QString()).isEmpty()
        || shipped.readEntry(rightKey, QString()) != newRight) {
        return true;
    }

    // Use the same lock as KConfig and read the effective layout only after taking it.
    QLockFile lock(activeFile.filePath() + QStringLiteral(".lock"));
    lock.setStaleLockTime(0);
    if (!lock.tryLock()) {
        return lock.error() == QLockFile::LockFailedError;
    }
    if (activeFile.isSymLink() || (activeFile.exists() && !activeFile.isFile())) {
        return true;
    }

    const KConfig config(fileName, KConfig::NoGlobals);
    const KConfigGroup layout = config.group(groupName);
    if (layout.readEntry("library", QString()) != QStringLiteral("org.chengyu.decoration")) {
        return true;
    }

    // Keep inherited settings and immutability while omitting the new shipped defaults.
    const KConfig priorConfig = [&] {
        const QByteArray configDirs = qgetenv("XDG_CONFIG_DIRS");
        auto priorDirs = QFile::decodeName(configDirs).split(u':', Qt::SkipEmptyParts);
        const QString shippedDir = shippedFile.absolutePath();
        if (!priorDirs.removeIf([&shippedDir](const QString &dir) { return QDir::cleanPath(dir) == shippedDir; })) {
            return KConfig(fileName, KConfig::NoGlobals);
        }
        if (priorDirs.isEmpty()) {
            return KConfig(fileName, KConfig::SimpleConfig);
        }
        const auto restoreConfigDirs = qScopeGuard([&configDirs] { qputenv("XDG_CONFIG_DIRS", configDirs); });
        qputenv("XDG_CONFIG_DIRS", QFile::encodeName(priorDirs.join(u':')));
        return KConfig(fileName, KConfig::NoGlobals);
    }();
    const KConfigGroup prior = priorConfig.group(groupName);
    const bool hasLeft = prior.hasKey(leftKey);
    const bool hasRight = prior.hasKey(rightKey);
    if (!hasLeft && !hasRight) {
        return true;
    }

    const QString previousLeft = prior.readEntry(leftKey, oldLeft);
    const QString previousRight = prior.readEntry(rightKey, QString());
    const bool leftLocked = prior.isEntryImmutable(leftKey) || layout.isEntryImmutable(leftKey);
    const bool rightLocked = prior.isEntryImmutable(rightKey) || layout.isEntryImmutable(rightKey);
    const bool migrateFactory = previousLeft == oldLeft && previousRight.isEmpty() && !leftLocked && !rightLocked;
    const bool writeLeft = !leftLocked && (migrateFactory || !hasLeft);
    const bool writeRight = !rightLocked && (migrateFactory || !hasRight);
    if (!writeLeft && !writeRight) {
        return true;
    }

    QTemporaryDir stage(QDir(configHome).filePath(QStringLiteral(".kwinrc-layout-XXXXXX")));
    if (!stage.isValid()) {
        return false;
    }
    const QString stagedFile = QDir(stage.path()).filePath(fileName);
    if (activeFile.exists() && !QFile::copy(activeFile.filePath(), stagedFile)) {
        return false;
    }

    // Sync acquires a lock for the staged file only. The active lock covers the rename.
    KConfig stagedConfig(stagedFile, KConfig::SimpleConfig);
    KConfigGroup stagedLayout = stagedConfig.group(groupName);
    KConfigGroup migrations = stagedConfig.group(QStringLiteral("ChengyuMigrations"));
    constexpr auto migrationKey = "TitleBarLayout";
    if (migrations.readEntry(migrationKey, false)) {
        return true;
    }
    const QString targetLeft = migrateFactory ? QString() : previousLeft;
    const QString targetRight = migrateFactory ? newRight : previousRight;
    if (writeLeft) {
        stagedLayout.writeEntry(leftKey, targetLeft);
    }
    if (writeRight) {
        stagedLayout.writeEntry(rightKey, targetRight);
    }
    migrations.writeEntry(migrationKey, true);
    if ((writeLeft && (!stagedLayout.hasKey(leftKey) || stagedLayout.readEntry(leftKey, QString()) != targetLeft))
        || (writeRight && (!stagedLayout.hasKey(rightKey) || stagedLayout.readEntry(rightKey, QString()) != targetRight))
        || !migrations.readEntry(migrationKey, false) || !stagedConfig.sync()) {
        stagedConfig.markAsClean();
        return false;
    }
    return std::rename(QFile::encodeName(stagedFile).constData(), QFile::encodeName(activeFile.filePath()).constData()) == 0;
}
}
