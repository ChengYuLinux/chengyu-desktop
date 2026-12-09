/*
    KWin - the KDE window manager
    This file is part of the KDE project.

    SPDX-FileCopyrightText: 2019 Roman Gilg <subdiff@gmail.com>
    SPDX-FileCopyrightText: 2020 Vlad Zahorodnii <vlad.zahorodnii@kde.org>
    SPDX-FileCopyrightText: 2022 David Edmundson <davidedmundson@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/
#include "xwaylandlauncher.h"

#include "config-kwin.h"

#include "xwayland_logging.h"
#include "xwaylandsocket.h"

#include "options.h"
#include "utils/pipe.h"
#include "utils/socketpair.h"
#include "wayland_server.h"

#if KWIN_BUILD_NOTIFICATIONS
#include <KLocalizedString>
#include <KNotification>
#endif

#include <QAbstractEventDispatcher>
#include <QDataStream>
#include <QSocketNotifier>
#include <QTimer>

// system
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>

namespace KWin
{
namespace Xwl
{

XwaylandLauncher::XwaylandLauncher()
    : m_resetCrashCountTimer(std::make_unique<QTimer>())
    , m_retryTimer(std::make_unique<QTimer>())
{
    m_resetCrashCountTimer->setSingleShot(true);
    connect(m_resetCrashCountTimer.get(), &QTimer::timeout, this, &XwaylandLauncher::resetCrashCount);
    m_retryTimer->setSingleShot(true);
    connect(m_retryTimer.get(), &QTimer::timeout, this, [this]() {
        setListening(m_enabled && !m_xwaylandProcess);
    });
}

XwaylandLauncher::~XwaylandLauncher()
{
}

void XwaylandLauncher::setListenFds(const QList<int> &listenFds)
{
    m_listenFds = listenFds;
}

void XwaylandLauncher::setDisplayName(const QString &displayName)
{
    m_displayName = displayName;
}

void XwaylandLauncher::setInitFd(int initFd)
{
    if (initFd >= 0) {
        m_initFd = initFd;
    } else {
        m_initFd.reset();
    }
}

void XwaylandLauncher::setInitDisplayName(const QString &displayName)
{
    m_initDisplayName = displayName;
}

void XwaylandLauncher::setXauthority(const QString &xauthority)
{
    m_xAuthority = xauthority;
}

void XwaylandLauncher::addEnvironmentVariables(const QMap<QString, QString> &extraEnvironment)
{
    m_extraEnvironment.insert(extraEnvironment);
}

void XwaylandLauncher::passFileDescriptors(std::vector<FileDescriptor> &&fds)
{
    m_fdsToPreserve.reserve(m_fdsToPreserve.size() + fds.size());
    for (auto &fd : fds) {
        m_fdsToPreserve.emplace_back(std::move(fd));
    }
}

void XwaylandLauncher::enable()
{
    if (m_enabled) {
        return;
    }

    if (!m_listenFds.isEmpty()) {
        Q_ASSERT(!m_displayName.isEmpty());
    } else {
        auto socket = std::make_unique<XwaylandSocket>(XwaylandSocket::OperationMode::CloseFdsOnExec);
        if (!socket->isValid()) {
            qCWarning(KWIN_XWL) << "Failed to establish X11 socket";
            return;
        }
        m_socket = std::move(socket);
        m_displayName = m_socket->name();
        m_listenFds = m_socket->fileDescriptors();
    }

    if (m_initFd.has_value()) {
        Q_ASSERT(!m_initDisplayName.isEmpty());
    } else {
        auto socket = std::make_unique<XwaylandSocket>(XwaylandSocket::OperationMode::CloseFdsOnExec);
        if (!socket->isValid()) {
            qCWarning(KWIN_XWL) << "Failed to establish X11 init socket";
            return;
        }
        m_initDisplayName = socket->name();
        const auto initFds = socket->fileDescriptors();
        Q_ASSERT(!initFds.isEmpty());
        m_initFd = initFds.constLast();
        m_initFdSocket = std::move(socket);
    }

    m_socketNotifiers.clear();
    for (int socket : std::as_const(m_listenFds)) {
        QSocketNotifier *notifier = m_socketNotifiers.emplace_back(std::make_unique<QSocketNotifier>(socket, QSocketNotifier::Read)).get();
        connect(notifier, &QSocketNotifier::activated, this, &XwaylandLauncher::start);
    }

    m_enabled = true;
}

void XwaylandLauncher::setListening(bool enabled)
{
    for (const auto &notifier : m_socketNotifiers) {
        notifier->setEnabled(enabled);
    }
}

void XwaylandLauncher::disable()
{
    m_enabled = false;
    m_retryTimer->stop();
    setListening(false);
    stop();
}

bool XwaylandLauncher::start()
{
    if (!m_enabled || m_stopping || m_xwaylandProcess || m_retryTimer->isActive()) {
        return false;
    }

    auto displayfd = Pipe::create(O_CLOEXEC);
    if (!displayfd.has_value()) {
        qCWarning(KWIN_XWL, "Failed to create pipe to start Xwayland: %s", strerror(errno));
        Q_EMIT errorOccurred();
        return false;
    }

    auto wmfd = SocketPair::create(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (!wmfd.has_value()) {
        qCWarning(KWIN_XWL, "Failed to open socket for XCB connection: %s", strerror(errno));
        Q_EMIT errorOccurred();
        return false;
    }

    FileDescriptor waylandSocket = waylandServer()->createXWaylandConnection();
    if (!waylandSocket.isValid()) {
        qCWarning(KWIN_XWL, "Failed to open socket for Xwayland server: %s", strerror(errno));
        Q_EMIT errorOccurred();
        return false;
    }

    QList<int> fdsToPass;
    QStringList arguments;
    arguments << m_displayName;

    if (!m_listenFds.isEmpty()) {
        // xauthority externally set and managed
        if (!m_xAuthority.isEmpty()) {
            arguments << QStringLiteral("-auth") << m_xAuthority;
        }

        for (int socket : std::as_const(m_listenFds)) {
            fdsToPass << socket;
            arguments << QStringLiteral("-listenfd") << QString::number(socket);
        }
    }

    arguments << QStringLiteral("-displayfd") << QString::number(displayfd->writeEndpoint.get());
    fdsToPass << displayfd->writeEndpoint.get();

    arguments << QStringLiteral("-wm") << QString::number(wmfd->fds[1].get());
    fdsToPass << wmfd->fds[1].get();

    if (m_initFd.has_value()) {
        arguments << QStringLiteral("-initfd") << QString::number(*m_initFd);
        fdsToPass << *m_initFd;
    }

    arguments << QStringLiteral("-rootless");

    arguments << QStringLiteral("-terminate");
#if HAVE_XWAYLAND_TERMINATE_DELAY
    arguments << QStringLiteral("10");
#endif

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();

    env.insert("WAYLAND_SOCKET", QByteArray::number(waylandSocket.get()));
    fdsToPass << waylandSocket.get();

    if (qEnvironmentVariableIntValue("KWIN_XWAYLAND_DEBUG") == 1) {
        env.insert("WAYLAND_DEBUG", QByteArrayLiteral("1"));
    }

    for (const auto &[variable, value] : m_extraEnvironment.asKeyValueRange()) {
        env.insert(variable, value);
    }

    for (const auto &fd : m_fdsToPreserve) {
        fdsToPass.push_back(fd.get());
    }

    m_xwaylandProcess = std::make_unique<QProcess>(this);
    m_xwaylandProcess->setProgram(QStandardPaths::findExecutable("Xwayland"));
    m_xwaylandProcess->setArguments(arguments);
    m_xwaylandProcess->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    m_xwaylandProcess->setProcessEnvironment(env);
    m_xwaylandProcess->setUnixProcessParameters(QProcess::UnixProcessFlag::UseVFork);
    m_xwaylandProcess->setChildProcessModifier([this, fdsToPass]() {
        for (const int &fd : fdsToPass) {
            const int originalFlags = fcntl(fd, F_GETFD);
            if (originalFlags < 0) {
                m_xwaylandProcess->failChildProcessModifier("failed to get file descriptor flags", errno);
                break;
            }
            if (fcntl(fd, F_SETFD, originalFlags & ~FD_CLOEXEC) < 0) {
                m_xwaylandProcess->failChildProcessModifier("failed to unset O_CLOEXEC", errno);
                break;
            }
        }
    });

    connect(m_xwaylandProcess.get(), &QProcess::started, this, &XwaylandLauncher::started);
    connect(m_xwaylandProcess.get(), &QProcess::errorOccurred, this, &XwaylandLauncher::handleXwaylandError);
    connect(m_xwaylandProcess.get(), &QProcess::finished, this, &XwaylandLauncher::handleXwaylandFinished);

    // When Xwayland starts writing the display name to displayfd, it is ready. Alternatively,
    // the Xwayland can send us the SIGUSR1 signal, but it's already reserved for VT hand-off.
    // Xwayland writes the display name followed by "\n". If either write() fails, Xwayland
    // will quit. So we keep the ready file descriptor open instead of closing it when the socket
    // notifier is activated.
    m_xcbConnectionFd = std::move(wmfd->fds[0]);
    m_readyFd = std::move(displayfd->readEndpoint);
    m_readyNotifier = std::make_unique<QSocketNotifier>(m_readyFd.get(), QSocketNotifier::Read);
    connect(m_readyNotifier.get(), &QSocketNotifier::activated, this, [this]() {
        char display[32];
        ssize_t bytes;
        do {
            bytes = read(m_readyFd.get(), display, sizeof(display));
        } while (bytes < 0 && errno == EINTR);
        m_readyNotifier.reset();
        if (bytes > 0) {
            Q_EMIT ready();
        }
    });

    setListening(false);
    m_xwaylandProcess->start();
    return bool(m_xwaylandProcess);
}

QString XwaylandLauncher::displayName() const
{
    return m_displayName;
}

QString XwaylandLauncher::xauthority() const
{
    return m_xAuthority;
}

FileDescriptor XwaylandLauncher::takeXcbConnectionFd()
{
    return std::move(m_xcbConnectionFd);
}

QString XwaylandLauncher::initDisplayName() const
{
    return m_initDisplayName;
}

QProcess *XwaylandLauncher::process() const
{
    return m_xwaylandProcess.get();
}

void XwaylandLauncher::stop()
{
    if (!m_xwaylandProcess || m_stopping) {
        return;
    }
    m_stopping = true;
    m_x11Ready = false;
    disconnect(m_xwaylandProcess.get(), nullptr, this, nullptr);
    m_readyNotifier.reset();
    m_readyFd.reset();
    m_xcbConnectionFd.reset();

    Q_EMIT finished();
    waylandServer()->destroyXWaylandConnection();

    if (m_xwaylandProcess->state() != QProcess::NotRunning) {
        m_xwaylandProcess->terminate();
        if (!m_xwaylandProcess->waitForFinished(5000)) {
            m_xwaylandProcess->kill();
            m_xwaylandProcess->waitForFinished();
        }
    }
    // finished() and FailedToStart can both enter here from a QProcess callback.
    m_xwaylandProcess.release()->deleteLater();
    m_stopping = false;
    setListening(m_enabled && !m_retryTimer->isActive());
}

void XwaylandLauncher::markX11Ready()
{
    m_x11Ready = true;
}

void XwaylandLauncher::handleX11ConnectionFailure()
{
    if (m_x11Ready) {
        stop();
    } else {
        failStartup();
    }
}

void XwaylandLauncher::handleXwaylandFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    qCDebug(KWIN_XWL) << "Xwayland process has quit with exit status:" << exitStatus << "exit code:" << exitCode;

    if (!m_x11Ready) {
        failStartup();
    } else if (exitStatus == QProcess::NormalExit && exitCode == 0) {
        stop();
    } else {
        applyCrashPolicy();
    }
}

void XwaylandLauncher::failStartup()
{
    if (!m_xwaylandProcess || m_stopping) {
        return;
    }
    qCWarning(KWIN_XWL) << "Xwayland failed before X11 setup completed";
    // An ordinary client may still be queued on a listening socket we
    // own. Delay rearming it and charge this attempt to the crash budget.
    m_retryTimer->start(std::chrono::seconds(1));
    applyCrashPolicy();
    Q_EMIT errorOccurred();
}

void XwaylandLauncher::applyCrashPolicy()
{
#if KWIN_BUILD_NOTIFICATIONS
    KNotification::event(QStringLiteral("xwaylandcrash"), i18n("Xwayland has crashed"));
#endif
    m_resetCrashCountTimer->stop();

    switch (options->xwaylandCrashPolicy()) {
    case XwaylandCrashPolicy::Restart:
        if (++m_crashCount <= options->xwaylandMaxCrashCount()) {
            stop();
            m_resetCrashCountTimer->start(std::chrono::minutes(10));
        } else {
            qCWarning(KWIN_XWL, "Stopping Xwayland server because it has crashed %d times "
                                "over the past 10 minutes",
                      m_crashCount);
            disable();
        }
        break;
    case XwaylandCrashPolicy::Stop:
        disable();
        break;
    }
}

void XwaylandLauncher::resetCrashCount()
{
    qCDebug(KWIN_XWL) << "Resetting the crash counter, its current value is" << m_crashCount;
    m_crashCount = 0;
}

void XwaylandLauncher::handleXwaylandError(QProcess::ProcessError error)
{
    switch (error) {
    case QProcess::FailedToStart:
        qCWarning(KWIN_XWL) << "Xwayland process failed to start";
        failStartup();
        return;
    case QProcess::Crashed:
        if (!m_x11Ready) {
            // finished() will account for this startup failure once.
            return;
        }
        qCWarning(KWIN_XWL) << "Xwayland process crashed";
        break;
    case QProcess::Timedout:
        qCWarning(KWIN_XWL) << "Xwayland operation timed out";
        break;
    case QProcess::WriteError:
    case QProcess::ReadError:
        qCWarning(KWIN_XWL) << "An error occurred while communicating with Xwayland";
        break;
    case QProcess::UnknownError:
        qCWarning(KWIN_XWL) << "An unknown error has occurred in Xwayland";
        break;
    }
    Q_EMIT errorOccurred();
}

}
}

#include "moc_xwaylandlauncher.cpp"
