// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QByteArray>
#include <QString>
#include <QUrl>
#include "Result.h"

namespace MCP {
struct OpenCodeInstallation {
    QString configPath;
    QString backupPath;
    QString credentialPath;
};

QString openCodeConfigDirectory();
// Only the Lumen entry is edited. JSONC comments/formatting elsewhere survive.
Result<QByteArray> configureOpenCodeJsonc(const QByteArray& original, const QUrl& endpoint, const QString& credentialPath);
// Explicit user action only. Never called by an MCP tool or on application startup.
Result<OpenCodeInstallation> installOpenCodeConnection(const QString& directory, const QUrl& endpoint, const QByteArray& token);
}
