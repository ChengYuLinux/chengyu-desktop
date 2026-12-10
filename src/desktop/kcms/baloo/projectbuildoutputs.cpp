/*
    SPDX-License-Identifier: LGPL-2.0-only
*/

#include "projectbuildoutputs.h"

#include <Baloo/IndexerConfig>
#include <QDir>
#include <QFile>

#include <algorithm>
#include <cerrno>
#include <memory>
#include <utility>

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace
{
constexpr int maxDepth = 4;
constexpr int maxEntriesPerDirectory = 4096;
constexpr int maxEntries = 32768;
constexpr qint64 maxCacheSize = 1024 * 1024;
constexpr int directoryFlags = O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;

class FileDescriptor
{
public:
    explicit FileDescriptor(int fd = -1)
        : m_fd(fd)
    {
    }

    ~FileDescriptor()
    {
        if (m_fd >= 0) {
            close(m_fd);
        }
    }

    FileDescriptor(const FileDescriptor &) = delete;
    FileDescriptor &operator=(const FileDescriptor &) = delete;

    int get() const
    {
        return m_fd;
    }

    int release()
    {
        return std::exchange(m_fd, -1);
    }

    void swap(FileDescriptor &other)
    {
        std::swap(m_fd, other.m_fd);
    }

private:
    int m_fd;
};

// Open every component separately so a symlink substituted anywhere in the
// path cannot redirect an open or a directory enumeration.
FileDescriptor openDirectory(int parent, QByteArrayView relativePath)
{
    FileDescriptor directory(openat(parent, ".", directoryFlags));
    while (!relativePath.isEmpty() && directory.get() >= 0) {
        const auto separator = relativePath.indexOf('/');
        const auto component = relativePath.first(separator < 0 ? relativePath.size() : separator).toByteArray();
        if (component.isEmpty() || component == "." || component == ".." || component.contains('\0')) {
            return FileDescriptor();
        }
        FileDescriptor child(openat(directory.get(), component.constData(), directoryFlags));
        directory.swap(child);
        relativePath = separator < 0 ? QByteArrayView() : relativePath.sliced(separator + 1);
    }
    return FileDescriptor(directory.release());
}

FileDescriptor openProject(const QString &project)
{
    if (!project.startsWith(u'/') || QDir::cleanPath(project) != project || project.contains(QStringLiteral("/."))) {
        return FileDescriptor();
    }
    const QByteArray path = QFile::encodeName(project);
    const auto components = QByteArrayView(path).sliced(1);
    const FileDescriptor root(open("/", directoryFlags));
    if (root.get() < 0) {
        return FileDescriptor();
    }
    return openDirectory(root.get(), components);
}

QString directoryPrefix(const QString &path)
{
    return path == u"/" ? path : QString(path + u'/');
}

bool isStrictDescendant(const QString &child, const QString &parent)
{
    return child != parent && child.startsWith(directoryPrefix(parent));
}

bool hasEntry(int directory, const char *name)
{
    struct stat info;
    return fstatat(directory, name, &info, AT_SYMLINK_NOFOLLOW) == 0;
}

bool isDirectory(int directory, const char *name)
{
    struct stat info;
    return fstatat(directory, name, &info, AT_SYMLINK_NOFOLLOW) == 0 && S_ISDIR(info.st_mode);
}

struct CachePaths {
    QString build;
    QString source;
};

CachePaths readCachePaths(int directory)
{
    // Nonblocking mode also prevents a FIFO swapped into place from blocking
    // before fstat can reject it.
    const FileDescriptor fd(openat(directory, "CMakeCache.txt", O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC));
    struct stat info;
    if (fd.get() < 0 || fstat(fd.get(), &info) != 0 || !S_ISREG(info.st_mode) || info.st_size > maxCacheSize) {
        return {};
    }

    QFile cache;
    if (!cache.open(fd.get(), QIODevice::ReadOnly | QIODevice::Text, QFileDevice::DontCloseHandle)) {
        return {};
    }
    const QByteArray contents = cache.read(maxCacheSize + 1);
    if (contents.size() > maxCacheSize || !cache.atEnd()) {
        return {};
    }

    constexpr QByteArrayView buildPrefix("CMAKE_CACHEFILE_DIR:INTERNAL=");
    constexpr QByteArrayView sourcePrefix("CMAKE_HOME_DIRECTORY:INTERNAL=");
    QByteArrayView build;
    QByteArrayView source;
    for (qsizetype start = 0; start < contents.size();) {
        const qsizetype newline = contents.indexOf('\n', start);
        const qsizetype end = newline < 0 ? contents.size() : newline;
        const auto line = QByteArrayView(contents).sliced(start, end - start);
        if (line.startsWith(buildPrefix)) {
            if (!build.isNull()) {
                return {};
            }
            build = line.sliced(buildPrefix.size());
        } else if (line.startsWith(sourcePrefix)) {
            if (!source.isNull()) {
                return {};
            }
            source = line.sliced(sourcePrefix.size());
        }
        start = end + 1;
    }
    if (build.isEmpty() || build.contains('\0') || source.isEmpty() || source.contains('\0')) {
        return {};
    }
    return {QFile::decodeName(build.toByteArray()), QFile::decodeName(source.toByteArray())};
}

bool isBuildOutput(int projectFd, int candidateFd, const QString &project, const QString &candidate)
{
    if (hasEntry(candidateFd, "CMakeLists.txt") || hasEntry(candidateFd, ".git") || !isDirectory(candidateFd, "CMakeFiles")) {
        return false;
    }

    const auto [build, source] = readCachePaths(candidateFd);
    // The candidate was opened component by component. An exact cache path
    // match rules out symlink aliases, relative paths and copied caches.
    if (build != candidate || (source != project && !isStrictDescendant(source, project)) || QDir::cleanPath(source) != source
        || source.contains(QStringLiteral("/.")) || source == candidate
        || isStrictDescendant(source, candidate)) {
        return false;
    }

    const auto relativeSource = source == project ? QString() : source.mid(directoryPrefix(project).size());
    const auto sourceFd = openDirectory(projectFd, QFile::encodeName(relativeSource));
    struct stat sourceInfo;
    return sourceFd.get() >= 0 && fstatat(sourceFd.get(), "CMakeLists.txt", &sourceInfo, AT_SYMLINK_NOFOLLOW) == 0 && S_ISREG(sourceInfo.st_mode);
}

bool isScannableDirectory(int parent, const dirent &entry)
{
    const QByteArrayView name(entry.d_name);
    return (entry.d_type == DT_DIR || (entry.d_type == DT_UNKNOWN && isDirectory(parent, entry.d_name))) && !name.startsWith('.') && name != "CMakeFiles"
        && name != "_deps" && name != "node_modules";
}

qsizetype longestRule(const QStringList &rules, const QString &path)
{
    const auto prefix = directoryPrefix(path);
    qsizetype length = 0;
    for (const auto &rule : rules) {
        const auto normalized = directoryPrefix(QDir::cleanPath(rule));
        if (prefix.startsWith(normalized)) {
            length = std::max(length, normalized.size());
        }
    }
    return length;
}

bool isVisible(const Baloo::IndexerConfig &config, const QString &path, qsizetype includeLength)
{
    auto prefixEnd = includeLength - 1;
    do {
        prefixEnd = path.indexOf(u'/', prefixEnd + 1);
        const auto folder = path.left(prefixEnd < 0 ? path.size() : prefixEnd);
#if BALOO_CORE_ENABLE_DEPRECATED_SINCE(6, 32)
        QT_WARNING_PUSH
        QT_WARNING_DISABLE_DEPRECATED
        const bool visible = config.shouldBeIndexed(folder);
        QT_WARNING_POP
#else
        // Some Baloo versions ask QFileInfo for the given folder's parent.
        const bool visible = config.canBeSearched(folder + QStringLiteral("/."));
#endif
        if (!visible) {
            return false;
        }
    } while (prefixEnd >= 0);
    return true;
}

QList<ProjectBuildOutputs::Candidate> indexedCandidates(const QStringList &paths)
{
    if (paths.isEmpty()) {
        return {};
    }
    const Baloo::IndexerConfig config;
    const auto includes = config.includeFolders();
    const auto excludes = config.excludeFolders();
    QList<ProjectBuildOutputs::Candidate> candidates;
    for (const auto &path : paths) {
        const auto includeLength = longestRule(includes, path);
        if (includeLength > 0 && includeLength >= longestRule(excludes, path) && isVisible(config, path, includeLength)) {
            candidates.append({path, includeLength});
        }
    }
    return candidates;
}
}

ProjectBuildOutputs::Result ProjectBuildOutputs::scan(const QString &project)
{
    const auto projectFd = openProject(project);
    if (projectFd.get() < 0) {
        return {.rootOpenFailed = true};
    }

    struct Directory {
        QByteArray relative;
        int depth;
    };
    QList<Directory> directories{{{}, 0}};
    Result result;
    QStringList paths;
    int totalEntries = 0;

    // Only directories consume the discovery queue. Bound the raw directory
    // entries as well so a huge flat directory cannot starve its siblings.
    for (qsizetype i = 0; i < directories.size(); ++i) {
        const auto [relative, depth] = directories.at(i);
        auto directory = openDirectory(projectFd.get(), relative);
        if (directory.get() < 0) {
            if (depth == 0) {
                return {.rootOpenFailed = true};
            }
            continue;
        }

        if (depth > 0) {
            const auto relativePath = QFile::decodeName(relative);
            if (QFile::encodeName(relativePath) != relative) {
                continue;
            }
            const QString path = directoryPrefix(project) + relativePath;
            if (isBuildOutput(projectFd.get(), directory.get(), project, path)) {
                paths.append(path);
                continue;
            }
        }
        if (depth == maxDepth || totalEntries >= maxEntries || directories.size() == maxCandidates) {
            result.limited = true;
            continue;
        }

        const auto closeListing = [](DIR *listing) {
            closedir(listing);
        };
        std::unique_ptr<DIR, decltype(closeListing)> listing(fdopendir(directory.get()), closeListing);
        if (!listing) {
            if (depth == 0) {
                return {.rootOpenFailed = true};
            }
            continue;
        }
        directory.release(); // fdopendir owns the descriptor on success
        int entries = 0;
        while (true) {
            errno = 0;
            const auto *entry = readdir(listing.get());
            if (!entry) {
                if (depth == 0 && errno != 0) {
                    return {.rootOpenFailed = true};
                }
                break;
            }
            if (++totalEntries > maxEntries || ++entries > maxEntriesPerDirectory || directories.size() == maxCandidates) {
                result.limited = true;
                break;
            }
            if (isScannableDirectory(dirfd(listing.get()), *entry)) {
                directories.append({relative.isEmpty() ? QByteArray(entry->d_name) : relative + '/' + entry->d_name, depth + 1});
            }
        }
    }
    std::sort(paths.begin(), paths.end());
    result.candidates = indexedCandidates(paths);
    return result;
}

ProjectBuildOutputs::Result ProjectBuildOutputs::recheck(const QString &project, const QStringList &paths)
{
    const auto projectFd = openProject(project);
    if (projectFd.get() < 0) {
        return {.rootOpenFailed = true};
    }

    const auto prefixLength = directoryPrefix(project).size();
    for (const auto &path : paths) {
        if (!isStrictDescendant(path, project) || QDir::cleanPath(path) != path) {
            return {};
        }
        const auto candidateFd = openDirectory(projectFd.get(), QFile::encodeName(path.mid(prefixLength)));
        if (candidateFd.get() < 0 || !isBuildOutput(projectFd.get(), candidateFd.get(), project, path)) {
            return {};
        }
    }
    auto candidates = indexedCandidates(paths);
    return candidates.size() == paths.size() ? Result{std::move(candidates)} : Result{};
}
