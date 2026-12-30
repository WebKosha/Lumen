// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QByteArray>
#include <QString>
#include <QUrl>
#include <QVersionNumber>
#include <optional>
#include "Result.h"

namespace LumenUpdates {
struct Release {
    QString version;
    QString filename;
    QString notes;
    QUrl url;
    QUrl checksumUrl;
    QByteArray sha256;
    qint64 size = 0;
};

QUrl releasesApi();
QUrl releasesPage();
Result<QVersionNumber> versionNumber(const QString& value);
Result<std::optional<Release>> parseRelease(const QByteArray& json, const QString& currentVersion);
Result<QByteArray> parseChecksum(const QByteArray& bytes, const QString& filename);
bool allowedDownload(const QUrl& url);
bool checkDue(bool enabled, qint64 lastCheck, qint64 now);
}
