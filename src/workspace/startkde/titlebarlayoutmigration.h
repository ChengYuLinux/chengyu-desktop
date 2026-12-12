// SPDX-License-Identifier: LGPL-2.0-or-later

#pragma once

#include <KConfig>
#include <KConfigGroup>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QStandardPaths>
#include <QString>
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
    const QString rightButtons = QStringLiteral("IAX");
    const KConfig shippedConfig(shippedFile.filePath(), KConfig::SimpleConfig);
    const KConfigGroup shipped = shippedConfig.group(groupName);
    if (!shipped.hasKey("ButtonsOnLeft") || !shipped.readEntry("ButtonsOnLeft", QString()).isEmpty()
        || shipped.readEntry("ButtonsOnRight", QString()) != rightButtons) {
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
    if (layout.readEntry("library", QString()) != QStringLiteral("org.chengyu.decoration")
        || layout.readEntry("ButtonsOnLeft", QString()) != QStringLiteral("XIA") || !layout.readEntry("ButtonsOnRight", rightButtons).isEmpty()
        || layout.isEntryImmutable("ButtonsOnLeft") || layout.isEntryImmutable("ButtonsOnRight")) {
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
    stagedLayout.writeEntry("ButtonsOnLeft", QString());
    stagedLayout.writeEntry("ButtonsOnRight", rightButtons);
    if (!stagedLayout.hasKey("ButtonsOnLeft") || !stagedLayout.readEntry("ButtonsOnLeft", QString()).isEmpty()
        || stagedLayout.readEntry("ButtonsOnRight", QString()) != rightButtons || !stagedConfig.sync()) {
        stagedConfig.markAsClean();
        return false;
    }
    return std::rename(QFile::encodeName(stagedFile).constData(), QFile::encodeName(activeFile.filePath()).constData()) == 0;
}
}
