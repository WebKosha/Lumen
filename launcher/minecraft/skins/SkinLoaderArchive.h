// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QByteArray>
#include <QJsonObject>
#include <QMap>
#include <QStringList>
#include "Result.h"

// The installed archive contains only the Lumen engine and per-version adapters.
// Never extracts arbitrary paths, executable names or user-supplied URLs.
class SkinLoaderArchive {
public:
    static Result<SkinLoaderArchive> open(const QString& path);
    Result<QStringList> prepare(const QString& minecraft, const QString& loader,
                                const QString& cacheRoot, const QString& gameRoot,
                                const QString& playerId, bool publish) const;
    bool supports(const QString& minecraft, const QString& loader) const;
private:
    QJsonObject m_manifest;
    QMap<QString,QByteArray> m_files;
};
