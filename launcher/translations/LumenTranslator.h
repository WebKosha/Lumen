// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QRegularExpression>
#include <QTranslator>
#include <memory>

// Keep downloaded/local upstream translations useful without bringing their
// product name back into Lumen's UI. Do not alter links, formats, or attribution.
class LumenTranslator final : public QTranslator {
   public:
    explicit LumenTranslator(std::unique_ptr<QTranslator> delegate) : m_delegate(std::move(delegate)) {}

    bool isEmpty() const override { return !m_delegate || m_delegate->isEmpty(); }

    QString translate(const char* context, const char* sourceText, const char* disambiguation = nullptr, int n = -1) const override
    {
        if (!m_delegate)
            return {};
        QString result = m_delegate->translate(context, sourceText, disambiguation, n);
        const bool isAttribution = QByteArray(context) == "AboutDialog";
        if (!isAttribution && result.isNull() && QString::fromUtf8(sourceText).contains("Lumen")) {
            for (const auto* oldName : { "Freesm Launcher", "Prism Launcher", "Freesm" }) {
                const auto oldSource = QString::fromUtf8(sourceText).replace("Lumen", QLatin1String(oldName)).toUtf8();
                result = m_delegate->translate(context, oldSource.constData(), disambiguation, n);
                if (!result.isNull())
                    break;
            }
        }
        if (!isAttribution && !result.isNull()) {
            static const QRegularExpression name(
                QStringLiteral("(?<![\\w./])(?:Freesm Launcher|FreesmLauncher|Freesm|Prism Launcher)(?![\\w./])"),
                QRegularExpression::CaseInsensitiveOption);
            result.replace(name, QStringLiteral("Lumen"));
        }
        return result;
    }

   private:
    std::unique_ptr<QTranslator> m_delegate;
};
