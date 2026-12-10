/*
    SPDX-License-Identifier: LGPL-2.0-only
*/

#pragma once

#include <QStringList>

namespace ProjectBuildOutputs
{
inline constexpr quint32 maxCandidates = 512;
inline constexpr qsizetype maxResultBytes = 8 * 1024 * 1024;
inline constexpr qsizetype maxPreviewPaths = 32;

struct Candidate {
    QString path;
    qsizetype savedIncludeLength;
};

struct Result {
    QList<Candidate> candidates{};
    bool limited = false;
    bool rootOpenFailed = false;
};

Result scan(const QString &project);
Result recheck(const QString &project, const QStringList &paths);
}
