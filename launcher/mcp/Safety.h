// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QJsonObject>
#include <QString>
#include "Result.h"

namespace MCP {
bool safeFileName(const QString& name);
// Confines to an existing trusted root; rejects symlinks/junction escapes,
// alternate streams, special devices and path normalization ambiguities.
Result<QString> confinedPath(const QString& root, const QString& relative, bool mustExist = true);
QString redactLog(QString text);
Result<QByteArray> localToken(const QString& file, bool rotate = false);
Result<> writeAtomically(const QString& path, const QByteArray& bytes);
QJsonObject toolResult(const QJsonObject& value, bool isError = false);
QJsonObject toolError(const QString& message);
}
