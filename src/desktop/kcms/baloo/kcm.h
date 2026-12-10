/*
    This file is part of the KDE project
    SPDX-FileCopyrightText: 2007 Sebastian Trueg <trueg@kde.org>
    SPDX-FileCopyrightText: 2012-2014 Vishesh Handa <me@vhanda.in>
    SPDX-FileCopyrightText: 2020 Benjamin Port <benjamin.port@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-only
*/

#pragma once

#include <KQuickManagedConfigModule>
#include <QUrl>

#include "filteredfoldermodel.h"
#include "projectbuildoutputs.h"

class BalooSettings;
class BalooData;
class QProcess;

namespace Baloo
{
class ServerConfigModule : public KQuickManagedConfigModule
{
    Q_OBJECT
    Q_PROPERTY(FilteredFolderModel *filteredModel READ filteredModel CONSTANT)
    Q_PROPERTY(BalooSettings *balooSettings READ balooSettings CONSTANT)
    Q_PROPERTY(bool projectBuildOutputScanRunning READ projectBuildOutputScanRunning NOTIFY projectBuildOutputScanRunningChanged)
    Q_PROPERTY(bool projectBuildOutputScanAvailable READ projectBuildOutputScanAvailable NOTIFY projectBuildOutputScanRunningChanged)
    Q_PROPERTY(bool projectBuildOutputScanLimited READ projectBuildOutputScanLimited NOTIFY projectBuildOutputScanRunningChanged)
    Q_PROPERTY(bool projectBuildOutputRootOpenFailed READ projectBuildOutputRootOpenFailed NOTIFY projectBuildOutputScanRunningChanged)
    Q_PROPERTY(bool projectBuildOutputScanFailed READ projectBuildOutputScanFailed NOTIFY projectBuildOutputScanRunningChanged)

public:
    ServerConfigModule(QObject *parent, const KPluginMetaData &metaData);
    ~ServerConfigModule() override;

    BalooSettings *balooSettings() const;
    FilteredFolderModel *filteredModel() const;

    Q_INVOKABLE void deleteIndex();
    Q_INVOKABLE int rawIndexFileSize();
    Q_INVOKABLE QString prettyIndexFileSize();
    Q_INVOKABLE void scanProjectBuildOutputs(const QUrl &projectFolder);
    Q_INVOKABLE void discardProjectBuildOutputPreview();
    Q_INVOKABLE bool stageProjectBuildOutputExclusions();
    bool projectBuildOutputScanRunning() const;
    bool projectBuildOutputScanAvailable() const;
    bool projectBuildOutputScanLimited() const;
    bool projectBuildOutputRootOpenFailed() const;
    bool projectBuildOutputScanFailed() const;

Q_SIGNALS:
    void projectBuildOutputsFound(const QStringList &paths);
    void projectBuildOutputExclusionsStaged(bool staged);
    void projectBuildOutputPreviewInvalidated();
    void projectBuildOutputScanRunningChanged();

public Q_SLOTS:
    void load() override;
    void defaults() override;
    void save() override;

private:
    BalooData *m_data;
    FilteredFolderModel *m_filteredFolderModel;
    enum class ProjectOperation {
        Discover,
        Recheck,
    };

    void startProjectOperation(ProjectOperation operation, const QStringList &paths = {});

    const QString m_projectScanHelper;
    QProcess *m_projectScan = nullptr;
    QString m_scannedProject;
    QStringList m_projectBuildOutputs;
    bool m_projectScanLimited = false;
    bool m_projectRootOpenFailed = false;
    bool m_projectScanFailed = false;
};
}
