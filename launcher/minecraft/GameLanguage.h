// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QString>

namespace GameLanguage {
QString codeFor(const QString& launcherLanguage, const QString& minecraftVersion);
// Writes only lang:, atomically, without changing other options or rewriting an
// already matching file. Failure is reported to the caller, never a silent reset.
bool synchronize(const QString& optionsPath, const QString& language, QString* error = nullptr);
}
