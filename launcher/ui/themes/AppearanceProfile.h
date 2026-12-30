// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QByteArray>
#include <QString>
#include <QVariantMap>

namespace AppearanceProfile {
QVariantMap defaults();
QByteArray encode(const QVariantMap& values);
bool decode(const QByteArray& json, QVariantMap& values, QString* error = nullptr);
}
