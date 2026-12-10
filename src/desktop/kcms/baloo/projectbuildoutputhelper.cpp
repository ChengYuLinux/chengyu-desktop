/*
    SPDX-License-Identifier: LGPL-2.0-only
*/

#include "projectbuildoutputs.h"

#include <QCoreApplication>
#include <QDataStream>
#include <QFile>

#include <cstdio>

int main(int argc, char **argv)
{
    const QCoreApplication app(argc, argv);
    const auto arguments = app.arguments();
    if (arguments.size() < 3) {
        return 1;
    }

    ProjectBuildOutputs::Result result;
    const auto &operation = arguments.at(1);
    const auto &project = arguments.at(2);
    if (operation == u"scan" && arguments.size() == 3) {
        result = ProjectBuildOutputs::scan(project);
    } else if (operation == u"recheck" && arguments.size() > 3 && arguments.size() - 3 <= ProjectBuildOutputs::maxPreviewPaths) {
        result = ProjectBuildOutputs::recheck(project, arguments.sliced(3));
    } else {
        return 1;
    }

    QByteArray payload;
    QDataStream stream(&payload, QIODevice::WriteOnly);
    stream.setVersion(QDataStream::Qt_6_0);
    stream << result.rootOpenFailed << result.limited << quint32(result.candidates.size());
    for (const auto &[path, savedIncludeLength] : result.candidates) {
        stream << path << qint64(savedIncludeLength);
    }
    if (stream.status() != QDataStream::Ok || payload.size() > ProjectBuildOutputs::maxResultBytes) {
        return 1;
    }

    QFile output;
    return output.open(stdout, QIODevice::WriteOnly) && output.write(payload) == payload.size() && output.flush() ? 0 : 1;
}
