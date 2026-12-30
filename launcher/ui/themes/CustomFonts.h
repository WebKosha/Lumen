// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "Result.h"
#include <QStringList>
namespace CustomFonts {
Result<QStringList> importFile(const QString& source, const QString& directory);
void load(const QString& directory);
}
