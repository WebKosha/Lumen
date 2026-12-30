// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QJsonObject>
#include <QStringList>
#include "LocalServer.h"
#include "Result.h"

namespace MCP {
struct ExtractedPack { QJsonObject manifest; QStringList entries; QString overrideFolder; };
bool safePackPath(const QString& relative);
// Extract regular ZIP files only, into a newly created private staging root.
// No links/devices, path traversal, executables, duplicate Windows filenames,
// unbounded inflation or launcher config outside the game directory.
Result<ExtractedPack> extractPack(const QString& archive,const QString& destination,const QString& provider,Context context);
}
