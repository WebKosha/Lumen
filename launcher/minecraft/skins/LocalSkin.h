// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QImage>
#include <QString>
#include "Result.h"

// Only local PNG data. No HTTP, account credentials or authlib properties.
namespace LocalSkin {
constexpr int MaxPngBytes = 65536;
struct Skin {
    QImage image;
    bool slim = false;
    bool enabled = false;
};
QString profileKey(const QString& id);
Result<QImage> decode(const QByteArray& bytes);
Result<QImage> importPng(const QString& path);
QImage blank();
Result<Skin> read(const QString& directory);
Result<> save(const QString& directory, const Skin& skin);
// Copies a canonical, non-secret snapshot into one instance. A disabled snapshot
// is explicit, so changing account cannot leave somebody else's skin active.
Result<> prepare(const QString& directory, const QString& gameRoot, bool enabled);
}
