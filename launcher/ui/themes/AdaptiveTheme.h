// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QImage>
#include <QIcon>
#include "LumenTheme.h"

namespace AdaptiveTheme {
QColor sample(const QImage& frame);
LumenThemeData fromColor(const LumenThemeData& base, const QColor& color);
double contrast(const QColor& a, const QColor& b);
QColor foreground(const QColor& background, const QColor& light = Qt::white, const QColor& dark = Qt::black);
// Match the actual ink colors in the two bundled Material icon sets.
QColor materialForeground(const QColor& background);
QIcon materialIcon(const QIcon& icon, const QPalette& palette);
}
