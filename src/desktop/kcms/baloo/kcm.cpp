/*
    This file is part of the KDE project
    SPDX-FileCopyrightText: 2007-2010 Sebastian Trueg <trueg@kde.org>
    SPDX-FileCopyrightText: 2012-2014 Vishesh Handa <me@vhanda.in>
    SPDX-FileCopyrightText: 2020 Benjamin Port <benjamin.port@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-only
*/

#include "kcm.h"
#include "fileexcludefilters.h"

#include <qqml.h>

#include <KFormat>
#include <KLocalizedString>
#include <KPluginFactory>
#include <QStandardPaths>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDataStream>
#include <QDir>
#include <QFileInfo>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QTimer>

#include <optional>
#include <utility>

#include <Baloo/IndexerConfig>
#include <baloo/baloosettings.h>
#include <baloodata.h>

K_PLUGIN_FACTORY_WITH_JSON(KCMColorsFactory, "kcm_baloofile.json", registerPlugin<Baloo::ServerConfigModule>(); registerPlugin<BalooData>();)

static QString balooDatabaseLocation()
{
    // First consult the environment variable, in case the index has been
    // relocated manually
    QString location = QString::fromLocal8Bit(qgetenv("BALOO_DB_PATH"));
    if (location.isEmpty()) {
        location = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QLatin1String("/baloo/index");
    } else {
        location.append(QLatin1String("/index"));
    }
    return location;
}

using namespace Baloo;

namespace
{
constexpr int maxProjectTasks = 2;

class ProjectScanJobs : public QObject
{
    Q_OBJECT

public:
    int count = 0;

Q_SIGNALS:
    void changed();
};

ProjectScanJobs &projectScanJobs()
{
    static ProjectScanJobs jobs;
    return jobs;
}

QString projectScanHelper(const KPluginMetaData &metadata)
{
    const QFileInfo plugin(metadata.fileName());
    if (plugin.isAbsolute()) {
        const QFileInfo buildHelper(plugin.dir().filePath(QStringLiteral("chengyu-baloo-project-scan")));
        if (buildHelper.isFile() && buildHelper.isExecutable()) {
            return buildHelper.absoluteFilePath();
        }
    }
    return QStringLiteral(PROJECT_SCAN_HELPER_PATH);
}

class ProjectScanProcess : public QProcess
{
public:
    void collectOutput()
    {
        setReadChannel(StandardOutput);
        if (outputOverflow) {
            readAllStandardOutput();
            return;
        }
        output.append(read(ProjectBuildOutputs::maxResultBytes + 1 - output.size()));
        if (output.size() > ProjectBuildOutputs::maxResultBytes) {
            output.clear();
            outputOverflow = true;
            kill();
        }
    }

    std::optional<ProjectBuildOutputs::Result> result()
    {
        collectOutput();
        if (outputOverflow) {
            return std::nullopt;
        }
        QDataStream stream(output);
        stream.setVersion(QDataStream::Qt_6_0);
        ProjectBuildOutputs::Result result;
        quint32 count = 0;
        stream >> result.rootOpenFailed >> result.limited >> count;
        if (stream.status() != QDataStream::Ok || count > ProjectBuildOutputs::maxCandidates) {
            return std::nullopt;
        }
        for (quint32 i = 0; i < count; ++i) {
            QString path;
            qint64 includeLength = 0;
            stream >> path >> includeLength;
            if (stream.status() != QDataStream::Ok || !path.startsWith(u'/') || includeLength <= 0 || includeLength > path.size() + 1) {
                return std::nullopt;
            }
            result.candidates.append({path, qsizetype(includeLength)});
        }
        return stream.atEnd() ? std::optional(std::move(result)) : std::nullopt;
    }

private:
    QByteArray output;
    bool outputOverflow = false;
};
}

ServerConfigModule::ServerConfigModule(QObject *parent, const KPluginMetaData &metaData)
    : KQuickManagedConfigModule(parent, metaData)
    , m_data(new BalooData(this))
    , m_filteredFolderModel(new FilteredFolderModel(m_data->settings(), this))
    , m_projectScanHelper(projectScanHelper(metaData))
{
    qmlRegisterAnonymousType<FilteredFolderModel>("org.kde.plasma.baloo.kcm", 0);
    qmlRegisterAnonymousType<BalooSettings>("org.kde.plasma.baloo.kcm", 0);

    setButtons(Help | Apply | Default);

    connect(balooSettings(), &BalooSettings::excludedFoldersChanged, m_filteredFolderModel, &FilteredFolderModel::updateDirectoryList);
    connect(balooSettings(), &BalooSettings::foldersChanged, m_filteredFolderModel, &FilteredFolderModel::updateDirectoryList);
    connect(&projectScanJobs(), &ProjectScanJobs::changed, this, &ServerConfigModule::projectBuildOutputScanRunningChanged);
    m_filteredFolderModel->updateDirectoryList();
}

void ServerConfigModule::startProjectOperation(ProjectOperation operation, const QStringList &paths)
{
    // A process in uninterruptible I/O can outlive this module and even app
    // shutdown. Destroying a running QProcess would wait for it to exit.
    auto *process = new ProjectScanProcess;
    m_projectScan = process;
    ++projectScanJobs().count;
    connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, process, &QProcess::kill);
    connect(process, &QProcess::readyReadStandardOutput, process, &ProjectScanProcess::collectOutput);
    process->setStandardErrorFile(QProcess::nullDevice());

    const auto finish = [module = QPointer(this), process, operation](bool success) {
        // Defer failure too, so the QML call that starts the operation returns
        // before either completion signal can be delivered.
        QTimer::singleShot(0, process, [module, process, operation, success] {
            process->deleteLater();
            --projectScanJobs().count;
            if (module && module->m_projectScan == process) {
                const auto response = success ? process->result() : std::nullopt;
                const auto result = response.value_or(ProjectBuildOutputs::Result{});
                module->m_projectScan = nullptr;
                module->m_projectScanFailed = !response.has_value();
                module->m_projectRootOpenFailed = result.rootOpenFailed;
                if (operation == ProjectOperation::Recheck) {
                    const bool staged = module->m_filteredFolderModel->stageProjectBuildOutputExclusions(result.candidates);
                    module->m_scannedProject.clear();
                    module->m_projectScanLimited = false;
                    Q_EMIT module->projectBuildOutputExclusionsStaged(staged);
                } else {
                    auto &preview = module->m_projectBuildOutputs;
                    preview = module->m_filteredFolderModel->projectBuildOutputsToExclude(result.candidates);
                    module->m_projectScanLimited = result.limited || preview.size() > ProjectBuildOutputs::maxPreviewPaths;
                    if (preview.size() > ProjectBuildOutputs::maxPreviewPaths) {
                        preview.resize(ProjectBuildOutputs::maxPreviewPaths);
                    }
                    Q_EMIT module->projectBuildOutputsFound(preview);
                }
            }
            Q_EMIT projectScanJobs().changed();
        });
    };
    connect(process, &QProcess::finished, process, [finish](int exitCode, QProcess::ExitStatus status) {
        finish(exitCode == 0 && status == QProcess::NormalExit);
    });
    connect(process, &QProcess::errorOccurred, process, [finish](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            finish(false);
        }
    });
    QStringList arguments{operation == ProjectOperation::Discover ? QStringLiteral("scan") : QStringLiteral("recheck"), m_scannedProject};
    arguments.append(paths);
    process->start(m_projectScanHelper, arguments, QIODevice::ReadOnly);
    Q_EMIT projectScanJobs().changed();
}

ServerConfigModule::~ServerConfigModule()
{
    if (m_projectScan) {
        m_projectScan->kill();
    }
}

void ServerConfigModule::load()
{
    discardProjectBuildOutputPreview();
    KQuickManagedConfigModule::load();
    Q_EMIT projectBuildOutputPreviewInvalidated();
}

void ServerConfigModule::defaults()
{
    discardProjectBuildOutputPreview();
    KQuickManagedConfigModule::defaults();
    Q_EMIT projectBuildOutputPreviewInvalidated();
}

void ServerConfigModule::scanProjectBuildOutputs(const QUrl &projectFolder)
{
    if (!projectBuildOutputScanAvailable()) {
        return;
    }
    discardProjectBuildOutputPreview();
    if (projectFolder.isLocalFile() && projectFolder.host().isEmpty()) {
        m_scannedProject = projectFolder.toLocalFile();
        while (m_scannedProject.size() > 1 && m_scannedProject.endsWith(u'/')) {
            m_scannedProject.chop(1);
        }
    }
    startProjectOperation(ProjectOperation::Discover);
}

bool ServerConfigModule::projectBuildOutputScanRunning() const
{
    return m_projectScan != nullptr;
}

bool ServerConfigModule::projectBuildOutputScanAvailable() const
{
    return !m_projectScan && projectScanJobs().count < maxProjectTasks;
}

bool ServerConfigModule::projectBuildOutputScanLimited() const
{
    return m_projectScanLimited;
}

bool ServerConfigModule::projectBuildOutputRootOpenFailed() const
{
    return m_projectRootOpenFailed;
}

bool ServerConfigModule::projectBuildOutputScanFailed() const
{
    return m_projectScanFailed;
}

void ServerConfigModule::discardProjectBuildOutputPreview()
{
    const bool hadJob = projectBuildOutputScanRunning();
    const bool hadStatus = m_projectScanLimited || m_projectRootOpenFailed || m_projectScanFailed;
    if (auto *process = std::exchange(m_projectScan, nullptr)) {
        process->kill();
    }
    m_scannedProject.clear();
    m_projectBuildOutputs.clear();
    m_projectScanLimited = false;
    m_projectRootOpenFailed = false;
    m_projectScanFailed = false;
    if (hadJob || hadStatus) {
        Q_EMIT projectBuildOutputScanRunningChanged();
    }
}

bool ServerConfigModule::stageProjectBuildOutputExclusions()
{
    if (!projectBuildOutputScanAvailable() || m_projectBuildOutputs.isEmpty()) {
        return false;
    }

    startProjectOperation(ProjectOperation::Recheck, std::exchange(m_projectBuildOutputs, {}));
    return true;
}

void ServerConfigModule::save()
{
    KQuickManagedConfigModule::save();

    // Update Baloo config or start Baloo
    if (balooSettings()->indexingEnabled()) {
        // Update the baloo_file's config cache - if it not yet running,
        // the DBus call goes nowhere
        Baloo::IndexerConfig config;
        config.refresh();

        // Trying to start baloo when it is already running is fine
        const QString exe = QStandardPaths::findExecutable(QStringLiteral("baloo_file"));
        QProcess::startDetached(exe, QStringList());
    } else {
        QDBusMessage message =
            QDBusMessage::createMethodCall(QStringLiteral("org.kde.baloo"), QStringLiteral("/"), QStringLiteral("org.kde.baloo.main"), QStringLiteral("quit"));

        QDBusConnection::sessionBus().asyncCall(message);
    }

    // enable baloo runner if we have indexing enabled, otherwise disable it
    KConfig cfg(QStringLiteral("krunnerrc"));
    KConfigGroup grp = cfg.group(QStringLiteral("Plugins"));
    grp.writeEntry("baloosearchEnabled", balooSettings()->indexingEnabled(), KConfig::Notify);
}

FilteredFolderModel *ServerConfigModule::filteredModel() const
{
    return m_filteredFolderModel;
}

BalooSettings *ServerConfigModule::balooSettings() const
{
    return m_data->settings();
}

void ServerConfigModule::deleteIndex()
{
    QFile(balooDatabaseLocation()).remove();
}

int ServerConfigModule::rawIndexFileSize()
{
    return QFile(balooDatabaseLocation()).size();
}

QString ServerConfigModule::prettyIndexFileSize()
{
    return KFormat().formatByteSize(rawIndexFileSize());
}

#include "kcm.moc"
#include "moc_kcm.cpp"
