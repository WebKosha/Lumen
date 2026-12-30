// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "ITheme.h"
#include "Result.h"

struct LumenThemeData {
    QString name = "AMOLED";
    QString fontFamily = "Segoe UI";
    int fontSize = 10;
    int radius = 6;
    int spacing = 6;
    QMap<QString, QColor> colors{
        { "window", QColor("#000000") }, { "panel", QColor("#0c0c0c") },
        { "base", QColor("#000000") }, { "text", QColor("#f5f5f5") },
        { "muted", QColor("#a3a3a3") }, { "accent", QColor("#ffffff") },
        { "accentText", QColor("#000000") }, { "border", QColor("#292929") },
        { "titleBar", QColor("#000000") }, { "titleText", QColor("#f5f5f5") }
    };

    static LumenThemeData freesmTheme();
    static QStringList colorKeys();
    static Result<LumenThemeData> decode(const QByteArray& bytes);
    static Result<LumenThemeData> load(const QString& filename);
    Result<> save(const QString& filename) const;
    QByteArray encode() const;
    QPalette palette() const;
    QString styleSheet() const;
};

class LumenTheme final : public ITheme {
   public:
    explicit LumenTheme(QString id = "lumen", LumenThemeData data = {}) : m_id(std::move(id)), m_data(std::move(data)) {}
    static bool isBuiltInId(const QString& id) { return id == "lumen" || id == "freesm-theme"; }
    static QString defaultIconThemeId() { return QStringLiteral("flat_white"); }
    QString id() override { return m_id; }
    QString name() override;
    QString tooltip() override { return {}; }
    bool hasStyleSheet() override { return true; }
    QString appStyleSheet() override { return m_data.styleSheet(); }
    QString qtTheme() override { return "Fusion"; }
    QPalette colorScheme() override { return m_data.palette(); }
    QColor titlebarColor() override { return m_data.colors.value("titleBar"); }
    QColor titlebarTextColor() override { return m_data.colors.value("titleText"); }
    QColor fadeColor() override { return m_data.colors.value("window"); }
    double fadeAmount() override { return 0.5; }
    const LumenThemeData& definition() const { return m_data; }

   private:
    QString m_id;
    LumenThemeData m_data;
};
