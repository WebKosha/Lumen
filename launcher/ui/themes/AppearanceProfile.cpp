// SPDX-License-Identifier: GPL-3.0-only
#include "AppearanceProfile.h"

#include <QColor>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <cmath>

QVariantMap AppearanceProfile::defaults()
{
    return {
        { "LumenLayout", "compact" }, { "LumenToolbarArea", "remember" },
        { "LumenToolbarLabels", false }, { "LumenIconSize", 24 }, { "LumenTileWidth", 128 },
        { "LumenFontSize", 0 }, { "LumenAccent", "#ebc86b" }, { "LumenBackground", "#000000" },
        { "LumenStylesheet", "" }, { "LumenShowNews", false }, { "LumenShowInstanceBar", true },
        { "StatusBarVisible", false }, { "BackgroundAnimations", false },
        { "PixmapCacheMiB", 32 }, { "ThumbnailCacheMiB", 16 },
        { "ApplicationTheme", "lumen" }, { "IconTheme", "flat_white" }
    };
}

QByteArray AppearanceProfile::encode(const QVariantMap& values)
{
    QJsonObject settings;
    const auto allowed = defaults();
    for (auto it = values.cbegin(); it != values.cend(); ++it)
        if (allowed.contains(it.key()))
            settings.insert(it.key(), QJsonValue::fromVariant(it.value()));
    return QJsonDocument(QJsonObject{ { "format", "lumen-appearance" }, { "version", 1 }, { "settings", settings } }).toJson();
}

bool AppearanceProfile::decode(const QByteArray& json, QVariantMap& values, QString* error)
{
    auto fail = [error](const QString& message) { if (error) *error = message; return false; };
    if (json.size() > 128 * 1024)
        return fail(QStringLiteral("Appearance profile exceeds 128 KiB"));
    QJsonParseError parseError;
    const auto document = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject())
        return fail(QStringLiteral("Invalid JSON appearance profile"));
    const auto root = document.object();
    if (root.value("format") != "lumen-appearance" || root.value("version").toInt() != 1 || !root.value("settings").isObject())
        return fail(QStringLiteral("Unsupported appearance profile format"));
    const auto settings = root.value("settings").toObject();
    const auto allowed = defaults();
    QVariantMap validated;
    static const QRegularExpression identifier("^[a-zA-Z0-9_.-]{1,128}$");
    static const QRegularExpression color("^#[a-fA-F0-9]{6}$");
    for (auto it = settings.begin(); it != settings.end(); ++it) {
        const auto key = it.key();
        if (!allowed.contains(key))
            return fail(QStringLiteral("Unknown appearance setting: %1").arg(key));
        const auto type = allowed.value(key).metaType().id();
        if (type == QMetaType::Bool) {
            if (!it.value().isBool()) return fail(QStringLiteral("Expected boolean for %1").arg(key));
        } else if (type == QMetaType::Int) {
            if (!it.value().isDouble() || it.value().toDouble() != std::floor(it.value().toDouble()))
                return fail(QStringLiteral("Expected integer for %1").arg(key));
            const int number = it.value().toInt(-1);
            const int minimum = key == "LumenFontSize" ? 0 : key == "LumenTileWidth" ? 80 : key == "LumenIconSize" ? 16 : 1;
            const int maximum = key == "LumenFontSize" ? 24 : key == "LumenTileWidth" ? 256 : key == "LumenIconSize" ? 64 : 128;
            if (number < minimum || number > maximum || (key == "LumenFontSize" && number > 0 && number < 8))
                return fail(QStringLiteral("Out-of-range value for %1").arg(key));
        } else {
            if (!it.value().isString() || it.value().toString().size() > 2048)
                return fail(QStringLiteral("Expected a short string for %1").arg(key));
            const auto text = it.value().toString();
            if ((key == "LumenAccent" || key == "LumenBackground") && !color.match(text).hasMatch())
                return fail(QStringLiteral("Expected #RRGGBB color for %1").arg(key));
            if (key == "LumenLayout" && text != "classic" && text != "compact" && text != "minimal")
                return fail(QStringLiteral("Unknown interface layout"));
            if (key == "LumenToolbarArea" && text != "remember" && text != "top" && text != "left" && text != "right" && text != "bottom")
                return fail(QStringLiteral("Unknown toolbar position"));
            if ((key == "ApplicationTheme" || key == "IconTheme") && !identifier.match(text).hasMatch())
                return fail(QStringLiteral("Invalid theme identifier"));
            if (key == "LumenStylesheet" && (text.contains("://") || text.contains(QChar::Null)))
                return fail(QStringLiteral("Stylesheet must be a local file, not a URL"));
        }
        validated.insert(key, it.value().toVariant());
    }
    values = std::move(validated); // Reject the entire import, not a partially applied profile.
    return true;
}
