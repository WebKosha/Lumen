// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QHash>
#include <QTranslator>

class CatalogTranslator final : public QTranslator {
   public:
    explicit CatalogTranslator(QString language);
    bool isEmpty() const override { return false; }
    QString translate(const char* context, const char* sourceText, const char* disambiguation = nullptr, int n = -1) const override;
    static QString normalizeLanguage(const QString& language);
    static QStringList supportedLanguages() { return { "ru", "en_US", "uk" }; }
    int entryCount() const { return m_entries.size(); }

   private:
    QString m_language;
    QHash<QString, QStringList> m_entries;
    QHash<QString, QStringList> m_overrides;
};
