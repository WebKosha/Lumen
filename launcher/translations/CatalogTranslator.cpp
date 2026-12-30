// SPDX-License-Identifier: GPL-3.0-only
#include "CatalogTranslator.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace {
QString key(const QString& context, const QString& source, const QString& comment)
{
    return context + QChar(4) + source + QChar(4) + comment;
}
QJsonObject resource(const QString& filename)
{
    QFile file(":/translations/" + filename);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}
QString pluralForm(const QStringList& forms, const QString& language, int n)
{
    if (forms.isEmpty())
        return {};
    int index = 0;
    if (n >= 0 && forms.size() > 1) {
        if (language == "en_US")
            index = n == 1 ? 0 : 1;
        else if (n % 10 == 1 && n % 100 != 11)
            index = 0;
        else if (n % 10 >= 2 && n % 10 <= 4 && (n % 100 < 12 || n % 100 > 14))
            index = 1;
        else
            index = 2;
    }
    return forms.at(qMin(index, int(forms.size()) - 1));
}
}

QString CatalogTranslator::normalizeLanguage(const QString& language)
{
    const auto base = language.toLower().split('_').first().split('-').first();
    return base == "ru" ? "ru" : base == "uk" ? "uk" : "en_US";
}

CatalogTranslator::CatalogTranslator(QString language) : m_language(normalizeLanguage(language))
{
    if (m_language != "en_US") {
        for (const auto& item : resource("catalog-" + m_language + ".json").value("entries").toArray()) {
            const auto row = item.toArray();
            QStringList forms;
            for (const auto& form : row[3].toArray())
                forms.append(form.toString());
            m_entries.insert(key(row[0].toString(), row[1].toString(), row[2].toString()), forms);
        }
    }
    const int column = m_language == "ru" ? 1 : m_language == "uk" ? 2 : 0;
    for (const auto* filename : { "lumen-strings.json", "lumen-extra-strings.json", "minecraft-options-strings.json", "local-skin-strings.json" }) {
        const auto overrides = resource(filename);
        for (auto it = overrides.begin(); it != overrides.end(); ++it) {
            const auto value = it.value().toArray()[column];
            QStringList forms;
            if (value.isArray()) {
                for (const auto& form : value.toArray())
                    forms.append(form.toString());
            } else {
                forms.append(value.toString());
            }
            m_overrides.insert(it.key().simplified(), forms);
        }
    }
}

QString CatalogTranslator::translate(const char* context, const char* sourceText, const char* disambiguation, int n) const
{
    const auto source = QString::fromUtf8(sourceText);
    if (const auto found = m_overrides.constFind(source.simplified()); found != m_overrides.cend()) {
        auto result = pluralForm(*found, m_language, n);
        if (source.endsWith('\n') && !result.endsWith('\n'))
            result += '\n';
        return result;
    }
    auto found = m_entries.constFind(key(QString::fromUtf8(context), source, QString::fromUtf8(disambiguation)));
    if (found == m_entries.cend() && disambiguation)
        found = m_entries.constFind(key(QString::fromUtf8(context), source, {}));
    if (found == m_entries.cend() || found->isEmpty())
        return {};
    return pluralForm(*found, m_language, n);
}
