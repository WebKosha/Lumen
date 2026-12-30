// SPDX-License-Identifier: GPL-3.0-only
#include "Safety.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#ifdef Q_OS_WIN
#include <windows.h>
#include <wincrypt.h>
#endif

bool MCP::safeFileName(const QString& name)
{
    if (name.isEmpty() || name.size() > 180 || name != name.trimmed() || name.endsWith('.') || name.contains(QChar::Null)) return false;
    static const QRegularExpression bad(R"([\x00-\x1f\x7f\x{202a}-\x{202e}\x{2066}-\x{2069}<>:"/\\|?*])");
    static const QRegularExpression device(QStringLiteral(R"(^(CON(?:IN\$|OUT\$)?|PRN|AUX|NUL|CLOCK\$|COM[0-9¹²³]|LPT[0-9¹²³])(?:[ .]|$))"),
        QRegularExpression::CaseInsensitiveOption);
    return name != "." && name != ".." && !bad.match(name).hasMatch() && !device.match(name).hasMatch();
}

Result<QString> MCP::confinedPath(const QString& root, const QString& relative, bool mustExist)
{
    const QFileInfo rootInfo(root);
    if (rootInfo.isSymbolicLink() || rootInfo.isJunction()) return std::unexpected(QString("Linked roots are not accessible over MCP"));
    const auto base = rootInfo.canonicalFilePath();
    if (base.isEmpty() || relative.isEmpty() || relative.contains('\\') || QDir::isAbsolutePath(relative))
        return std::unexpected(QString("Invalid or missing root/relative path"));
    auto current = base;
    const auto parts = relative.split('/');
    for (qsizetype i = 0; i < parts.size(); ++i) {
        if (!safeFileName(parts[i])) return std::unexpected(QString("Unsafe file name"));
        current = QDir(current).filePath(parts[i]);
        QFileInfo info(current);
        // Junctions are reparse points on Windows, not always Qt symlinks.
        if (info.isSymbolicLink() || info.isJunction()) return std::unexpected(QString("Links are not accessible over MCP"));
        if (info.exists()) {
            const auto canonical = info.canonicalFilePath();
            if (!canonical.startsWith(base + '/', Qt::CaseInsensitive)) return std::unexpected(QString("Path leaves the selected root"));
            current = canonical;
        } else if (mustExist || i + 1 < parts.size()) {
            return std::unexpected(QString("Requested file or parent folder does not exist"));
        }
    }
    return current;
}

QString MCP::redactLog(QString text)
{
    // Logs are untrusted and may contain launch arguments/session details.
    text.remove(QChar::Null);
    static const QRegularExpression ansi("\x1b\\[[0-?]*[ -/]*[@-~]");
    text.remove(ansi);
    static const QRegularExpression jwt(R"(\beyJ[A-Za-z0-9_-]{8,}\.[A-Za-z0-9_-]+\.[A-Za-z0-9_-]+\b)");
    text.replace(jwt,"[REDACTED_TOKEN]");
    static const QRegularExpression credentials(R"(((?:--)?(?:access[_-]?token|refresh[_-]?token|client[_-]?token|id[_-]?token|authorization|password|api[_-]?key|session(?:id)?)\s*[=: ]\s*)(?:Bearer\s+)?["']?[^\s"'<>;,]+)", QRegularExpression::CaseInsensitiveOption);
    text.replace(credentials,"\\1[REDACTED]");
    static const QRegularExpression bearer(R"(\bBearer\s+[A-Za-z0-9._~+/-]+=*)", QRegularExpression::CaseInsensitiveOption);
    text.replace(bearer,"Bearer [REDACTED]");
    static const QRegularExpression urlSecret(R"((https?://)[^/\s:@]+:[^/\s@]+@)",QRegularExpression::CaseInsensitiveOption);
    text.replace(urlSecret,"\\1[REDACTED]@");
    static const QRegularExpression email(R"(\b[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z]{2,}\b)");
    text.replace(email,"[REDACTED_EMAIL]");
    const auto home = QDir::homePath();
    if (!home.isEmpty()) {
        text.replace(home,"[USER_HOME]",Qt::CaseInsensitive);
        text.replace(QDir::toNativeSeparators(home),"[USER_HOME]",Qt::CaseInsensitive);
    }
    return text;
}

Result<> MCP::writeAtomically(const QString& path, const QByteArray& bytes)
{
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        return std::unexpected(QString("Could not save file atomically"));
    return {};
}

Result<QByteArray> MCP::localToken(const QString& file, bool rotate)
{
    if (!rotate && QFileInfo::exists(file)) {
        QFile input(file);
        if (!input.open(QIODevice::ReadOnly) || input.size() > 8192) return std::unexpected(QString("Cannot read MCP credential"));
        auto data = input.readAll();
#ifdef Q_OS_WIN
        DATA_BLOB source{static_cast<DWORD>(data.size()),reinterpret_cast<BYTE*>(data.data())}, plain{};
        if (!CryptUnprotectData(&source,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&plain))
            return std::unexpected(QString("Cannot decrypt MCP credential for this Windows user; regenerate the token in settings"));
        data = QByteArray(reinterpret_cast<char*>(plain.pbData),plain.cbData);
        SecureZeroMemory(plain.pbData,plain.cbData);
        LocalFree(plain.pbData);
#endif
        if (!QRegularExpression("^[a-f0-9]{64}$").match(QString::fromLatin1(data)).hasMatch())
            return std::unexpected(QString("Invalid stored MCP credential"));
        return data;
    }
    QByteArray random(32,Qt::Uninitialized);
    for (qsizetype i=0; i<random.size(); i+=4) {
        const auto value = QRandomGenerator::system()->generate();
        memcpy(random.data()+i,&value,4);
    }
    const auto token = random.toHex();
    random.fill('\0');
    QByteArray stored = token;
#ifdef Q_OS_WIN
    DATA_BLOB plain{static_cast<DWORD>(stored.size()),reinterpret_cast<BYTE*>(stored.data())}, protectedData{};
    if (!CryptProtectData(&plain,L"Lumen local MCP",nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&protectedData))
        return std::unexpected(QString("Cannot protect MCP credential for this Windows user"));
    stored = QByteArray(reinterpret_cast<char*>(protectedData.pbData),protectedData.cbData);
    LocalFree(protectedData.pbData);
#endif
    if (auto saved=writeAtomically(file,stored); !saved) return std::unexpected(saved.error());
    QFile::setPermissions(file,QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return token;
}

QJsonObject MCP::toolResult(const QJsonObject& value, bool isError)
{
    return { {"content",QJsonArray{QJsonObject{{"type","text"},{"text",QString::fromUtf8(QJsonDocument(value).toJson(QJsonDocument::Compact))}}}},
        {"structuredContent",value},{"isError",isError} };
}
QJsonObject MCP::toolError(const QString& message) { return toolResult({{"error",message}},true); }
