// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QFile>
#include <QString>
#include <QUrl>

namespace LumenMetadata {
inline QUrl bundledUrl(const QString& filename)
{
    if (filename.contains("..") || filename.contains('\\') || filename.startsWith('/'))
        return {};
    if (!filename.startsWith("moe.yushi.authlibinjector/") && !filename.startsWith("org.unmojang.loki/"))
        return {};
    if (!QFile::exists(":/lumen-meta/" + filename))
        return {};
    return QUrl("qrc:/lumen-meta/" + filename);
}
} // namespace LumenMetadata
