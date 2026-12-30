// SPDX-License-Identifier: GPL-3.0-only
#include "GameLanguage.h"

#include <QFile>
#include <QLocale>
#include <QRegularExpression>
#include <QSaveFile>

QString GameLanguage::codeFor(const QString& launcherLanguage, const QString& minecraftVersion)
{
    const QLocale locale(launcherLanguage.isEmpty() ? QLocale::system().name() : launcherLanguage);
    auto code = locale.language() == QLocale::C ? QStringLiteral("en_US") : locale.name();
    static const QRegularExpression release("^1\\.(\\d+)(?:\\.|-|$)");
    static const QRegularExpression snapshot("^(\\d{2})w(\\d{2})");
    const auto releaseMatch = release.match(minecraftVersion);
    const auto snapshotMatch = snapshot.match(minecraftVersion);
    const bool oldRelease = releaseMatch.hasMatch() && releaseMatch.captured(1).toInt() < 11;
    const bool oldSnapshot = snapshotMatch.hasMatch() &&
                             (snapshotMatch.captured(1).toInt() < 16 ||
                              (snapshotMatch.captured(1).toInt() == 16 && snapshotMatch.captured(2).toInt() < 32));
    return oldRelease || oldSnapshot || minecraftVersion.startsWith('b') || minecraftVersion.startsWith('a') ? code : code.toLower();
}

bool GameLanguage::synchronize(const QString& optionsPath, const QString& language, QString* error)
{
    static const QRegularExpression safeCode("^[a-z]{2,3}_[a-zA-Z]{2}$");
    if (!safeCode.match(language).hasMatch()) {
        if (error)
            *error = QStringLiteral("Invalid Minecraft language code");
        return false;
    }
    QByteArray original;
    QFile input(optionsPath);
    if (input.exists()) {
        if (input.size() > 4 * 1024 * 1024 || !input.open(QIODevice::ReadOnly)) {
            if (error)
                *error = QStringLiteral("Cannot read options.txt, or file is unexpectedly large");
            return false;
        }
        original = input.readAll();
        input.close();
    }
    auto body = original;
    QByteArray bom;
    if (body.startsWith("\xEF\xBB\xBF")) {
        bom = body.first(3);
        body.remove(0, 3);
    }
    const bool crlf = body.contains("\r\n");
    const QByteArray value = "lang:" + language.toUtf8() + (crlf ? "\r" : "");
    QList<QByteArray> lines;
    bool replaced = false;
    for (const auto& line : body.split('\n')) {
        if (line.startsWith("lang:")) {
            if (!replaced)
                lines.append(value);
            replaced = true;
        } else {
            lines.append(line);
        }
    }
    if (!replaced) {
        const int position = !lines.isEmpty() && lines.last().isEmpty() ? static_cast<int>(lines.size()) - 1 : static_cast<int>(lines.size());
        lines.insert(position, value);
    }
    const auto updated = bom + lines.join('\n');
    if (updated == original)
        return true;
    QSaveFile output(optionsPath);
    if (!output.open(QIODevice::WriteOnly) || output.write(updated) != updated.size() || !output.commit()) {
        if (error)
            *error = output.errorString();
        return false;
    }
    return true;
}
