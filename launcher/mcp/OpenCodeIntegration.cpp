// SPDX-License-Identifier: GPL-3.0-only
#include "OpenCodeIntegration.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScopeGuard>
#include <QSet>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <aclapi.h>
#include <sddl.h>
#endif

namespace {
QString error(const char* text) { return QCoreApplication::translate("OpenCodeIntegration", text); }
qsizetype whitespace(const QByteArray& text, qsizetype pos)
{
    while (pos < text.size() && (text[pos] == ' ' || text[pos] == '\t' || text[pos] == '\r' || text[pos] == '\n')) ++pos;
    return pos;
}
qsizetype stringEnd(const QByteArray& text, qsizetype pos)
{
    for (++pos; pos < text.size(); ++pos) {
        if (text[pos] == '\\') ++pos;
        else if (text[pos] == '"') return pos + 1;
    }
    return text.size();
}
// Comments become spaces, so all positions still refer to the original bytes.
Result<QByteArray> withoutComments(const QByteArray& source)
{
    auto text = source;
    if (text.startsWith("\xef\xbb\xbf")) text.replace(0, 3, "   ");
    for (qsizetype i = 0; i < text.size();) {
        if (text[i] == '"') { i = stringEnd(text, i); continue; }
        if (text.mid(i, 2) == "//") {
            while (i < text.size() && text[i] != '\n' && text[i] != '\r') text[i++] = ' ';
        } else if (text.mid(i, 2) == "/*") {
            const auto end = text.indexOf("*/", i + 2);
            if (end < 0) return std::unexpected(error("Invalid OpenCode configuration; nothing was changed."));
            while (i < end + 2) { if (text[i] != '\n' && text[i] != '\r') text[i] = ' '; ++i; }
        } else ++i;
    }
    return text;
}
Result<QJsonObject> jsoncObject(const QByteArray& commentless)
{
    auto json = commentless;
    for (qsizetype i = 0; i < json.size();) {
        if (json[i] == '"') { i = stringEnd(json, i); continue; }
        if (json[i] == ',') {
            const auto next = whitespace(json, i + 1);
            if (next < json.size() && (json[next] == '}' || json[next] == ']')) json[i] = ' ';
        }
        ++i;
    }
    QJsonParseError parse;
    const auto document = QJsonDocument::fromJson(json, &parse);
    if (parse.error != QJsonParseError::NoError || !document.isObject())
        return std::unexpected(error("Invalid OpenCode configuration; nothing was changed."));
    return document.object();
}
QByteArray encoded(const QJsonValue& value)
{
    const auto array = QJsonDocument(QJsonArray{ value }).toJson(QJsonDocument::Compact);
    return array.mid(1, array.size() - 2);
}
qsizetype valueEnd(const QByteArray& text, qsizetype pos)
{
    if (text[pos] == '"') return stringEnd(text, pos);
    if (text[pos] != '{' && text[pos] != '[') {
        while (pos < text.size() && text[pos] != ',' && text[pos] != '}' && text[pos] != ']' &&
               text[pos] != ' ' && text[pos] != '\t' && text[pos] != '\n' && text[pos] != '\r') ++pos;
        return pos;
    }
    int depth = 0;
    do {
        if (text[pos] == '"') { pos = stringEnd(text, pos); continue; }
        if (text[pos] == '{' || text[pos] == '[') ++depth;
        else if (text[pos] == '}' || text[pos] == ']') --depth;
        ++pos;
    } while (pos < text.size() && depth > 0);
    return pos;
}
Result<QByteArray> replaceProperty(QByteArray source, const QByteArray& text, const QStringList& path, QJsonValue value)
{
    auto object = whitespace(text, 0);
    for (qsizetype level = 0; level < path.size(); ++level) {
        if (object >= text.size() || text[object] != '{')
            return std::unexpected(error("Unsupported OpenCode MCP configuration; nothing was changed."));
        auto pos = whitespace(text, object + 1);
        qsizetype lastEnd = -1, foundStart = -1, foundEnd = -1;
        QSet<QString> keys;
        while (pos < text.size() && text[pos] != '}') {
            const auto keyEnd = stringEnd(text, pos);
            const auto key = QJsonDocument::fromJson('[' + text.mid(pos, keyEnd - pos) + ']').array().first().toString();
            if (keys.contains(key)) return std::unexpected(error("Duplicate OpenCode configuration keys; nothing was changed."));
            keys.insert(key);
            const auto start = whitespace(text, whitespace(text, keyEnd) + 1);
            lastEnd = valueEnd(text, start);
            if (key == path[level]) { foundStart = start; foundEnd = lastEnd; }
            pos = whitespace(text, lastEnd);
            if (pos < text.size() && text[pos] == ',') pos = whitespace(text, pos + 1);
        }
        if (foundStart >= 0) {
            if (level + 1 == path.size()) return source.replace(foundStart, foundEnd - foundStart, encoded(value));
            object = foundStart;
            continue;
        }
        for (qsizetype i = path.size() - 1; i > level; --i) value = QJsonObject{ { path[i], value } };
        const auto lineStart = text.lastIndexOf('\n', object) + 1;
        QByteArray indent;
        for (auto i = lineStart; i < object && (text[i] == ' ' || text[i] == '\t'); ++i) indent += text[i];
        auto close = pos;
        if (lastEnd >= 0 && text[whitespace(text, lastEnd)] != ',') { source.insert(lastEnd, ','); ++close; }
        const auto newline = source.contains("\r\n") ? QByteArray("\r\n") : QByteArray("\n");
        source.insert(close, newline + indent + "  " + encoded(path[level]) + ": " + encoded(value) + newline + indent);
        return source;
    }
    return std::unexpected(error("Unsupported OpenCode MCP configuration; nothing was changed."));
}
bool linkedPath(QString path)
{
    for (;;) {
        const QFileInfo info(path);
        if (info.isSymbolicLink() || info.isJunction()) return true;
        const auto parent = info.absolutePath();
        if (parent == path) return false;
        path = parent;
    }
}
Result<> privateDirectory(const QString& path)
{
    if (linkedPath(path) || !QDir().mkpath(path))
        return std::unexpected(error("Cannot create a private OpenCode credential directory."));
#ifdef Q_OS_WIN
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
        return std::unexpected(error("Cannot secure the OpenCode credential directory."));
    const auto closeToken = qScopeGuard([&] { CloseHandle(token); });
    DWORD size = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &size);
    QByteArray user(size, Qt::Uninitialized);
    if (!GetTokenInformation(token, TokenUser, user.data(), size, &size))
        return std::unexpected(error("Cannot secure the OpenCode credential directory."));
    LPWSTR sid = nullptr;
    if (!ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(user.data())->User.Sid, &sid))
        return std::unexpected(error("Cannot secure the OpenCode credential directory."));
    const auto releaseSid = qScopeGuard([&] { LocalFree(sid); });
    const auto sddl = QStringLiteral("D:P(A;OICI;FA;;;%1)(A;OICI;FA;;;SY)").arg(QString::fromWCharArray(sid));
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(reinterpret_cast<LPCWSTR>(sddl.utf16()), SDDL_REVISION_1, &descriptor, nullptr))
        return std::unexpected(error("Cannot secure the OpenCode credential directory."));
    const auto releaseDescriptor = qScopeGuard([&] { LocalFree(descriptor); });
    PACL dacl = nullptr;
    BOOL present = FALSE, defaulted = FALSE;
    auto native = QDir::toNativeSeparators(path);
    if (!GetSecurityDescriptorDacl(descriptor, &present, &dacl, &defaulted) || !present ||
        SetNamedSecurityInfoW(reinterpret_cast<LPWSTR>(native.data()), SE_FILE_OBJECT,
                              DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
                              nullptr, nullptr, dacl, nullptr) != ERROR_SUCCESS)
        return std::unexpected(error("Cannot secure the OpenCode credential directory."));
#else
    if (!QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner))
        return std::unexpected(error("Cannot secure the OpenCode credential directory."));
#endif
    return {};
}
Result<> save(const QString& path, const QByteArray& bytes, QFileDevice::Permissions permissions)
{
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly) || !file.setPermissions(permissions) || file.write(bytes) != bytes.size() || !file.commit())
        return std::unexpected(error("Could not save the OpenCode connection. The previous configuration was kept."));
    return {};
}
}

QString MCP::openCodeConfigDirectory()
{
    const auto xdg = qEnvironmentVariable("XDG_CONFIG_HOME");
    return QDir(xdg.isEmpty() ? QDir::home().filePath(".config") : xdg).absoluteFilePath("opencode");
}

Result<QByteArray> MCP::configureOpenCodeJsonc(const QByteArray& original, const QUrl& endpoint, const QString& credentialPath)
{
    if (original.size() > 2 * 1024 * 1024 || endpoint.scheme() != "http" || endpoint.host() != "127.0.0.1" ||
        endpoint.port() < 1024 || endpoint.port() > 65535 || endpoint.path() != "/mcp" || endpoint.hasQuery() || endpoint.hasFragment() ||
        !endpoint.userInfo().isEmpty() || !QDir::isAbsolutePath(credentialPath) || credentialPath.contains('{') ||
        credentialPath.contains('}') || credentialPath.contains('\n') || credentialPath.contains('\r'))
        return std::unexpected(error("Invalid local OpenCode connection parameters."));
    const auto source = original.isEmpty() ? QByteArray("{\n  \"$schema\": \"https://opencode.ai/config.json\"\n}\n") : original;
    TRY_INTO(auto commentless, withoutComments(source));
    TRY_INTO(auto root, jsoncObject(commentless));
    if ((root.contains("mcp") && !root["mcp"].isObject()) ||
        (root["mcp"].toObject().contains("servers") && !root["mcp"].toObject()["servers"].isObject()))
        return std::unexpected(error("Unsupported OpenCode MCP configuration; nothing was changed."));
    const auto servers = root["mcp"].toObject()["servers"].toObject();
    const auto reference = "Bearer {file:" + QDir::fromNativeSeparators(credentialPath) + '}';
    auto entry = servers["lumen"].toObject();
    if (servers.contains("lumen") && (entry["type"] != "remote" || entry["headers"].toObject()["Authorization"] != reference))
        return std::unexpected(error("An unrelated OpenCode server named lumen already exists. It was not replaced."));
    auto headers = entry["headers"].toObject();
    headers["Authorization"] = reference;
    entry["type"] = "remote";
    entry["url"] = endpoint.toString();
    entry["oauth"] = false;
    entry["disabled"] = false;
    entry["headers"] = headers;
    return replaceProperty(source, commentless, { "mcp", "servers", "lumen" }, entry);
}

Result<MCP::OpenCodeInstallation> MCP::installOpenCodeConnection(const QString& directory, const QUrl& endpoint, const QByteArray& token)
{
    if (!QDir::isAbsolutePath(directory) || linkedPath(directory) ||
        !QRegularExpression("^[a-f0-9]{64}$").match(QString::fromLatin1(token)).hasMatch())
        return std::unexpected(error("Invalid local OpenCode connection parameters."));
    const QDir root(directory);
    const auto json = root.filePath("opencode.json"), jsonc = root.filePath("opencode.jsonc");
    if (QFileInfo::exists(json) && QFileInfo::exists(jsonc))
        return std::unexpected(error("Both opencode.json and opencode.jsonc exist. Choose the configuration manually."));
    const auto config = QFileInfo::exists(jsonc) ? jsonc : json;
    const auto secret = root.filePath(".lumen/access-token");
    if (linkedPath(config) || linkedPath(secret)) return std::unexpected(error("Linked OpenCode configuration paths are not modified automatically."));
    if (!QDir().mkpath(directory)) return std::unexpected(error("Cannot create the OpenCode configuration directory."));
    QLockFile lock(config + ".lumen-lock");
    if (!lock.tryLock(0)) return std::unexpected(error("The OpenCode configuration is busy. Try again after the other operation finishes."));
    QByteArray original;
    const bool existed = QFileInfo::exists(config);
    if (existed) {
        QFile file(config);
        if (!file.open(QIODevice::ReadOnly) || file.size() > 2 * 1024 * 1024)
            return std::unexpected(error("Cannot read the OpenCode configuration."));
        original = file.readAll();
        if (original.isEmpty()) return std::unexpected(error("Invalid OpenCode configuration; nothing was changed."));
    }
    TRY_INTO(auto patched, configureOpenCodeJsonc(original, endpoint, secret));
    TRY(privateDirectory(root.filePath(".lumen")));
    const auto ownerOnly = QFileDevice::ReadOwner | QFileDevice::WriteOwner;
    QString backup;
    if (existed && patched != original) {
        backup = root.filePath(".lumen/opencode-" + QDateTime::currentDateTimeUtc().toString("yyyyMMdd-HHmmss-zzz") + ".bak");
        if (QFileInfo::exists(backup)) return std::unexpected(error("The OpenCode configuration is busy. Try again after the other operation finishes."));
        TRY(save(backup, original, ownerOnly));
    }
    QByteArray previousToken;
    const bool hadToken = QFileInfo::exists(secret);
    if (hadToken) {
        QFile file(secret);
        if (!file.open(QIODevice::ReadOnly) || file.size() > 8192) return std::unexpected(error("Cannot read the OpenCode credential file."));
        previousToken = file.readAll();
    }
    TRY(save(secret, token, ownerOnly));
    auto rollback = qScopeGuard([&] { if (hadToken) { const auto ignored = save(secret, previousToken, ownerOnly); Q_UNUSED(ignored) } else QFile::remove(secret); });
    // Do not overwrite an edit made while the user was confirming/reading.
    QFile check(config);
    if (QFileInfo::exists(config) != existed || (existed && (!check.open(QIODevice::ReadOnly) || check.readAll() != original)))
        return std::unexpected(error("The OpenCode configuration changed. Try again; your changes were kept."));
    check.close();
    TRY(save(config, patched, existed ? QFile::permissions(config) : ownerOnly));
    rollback.dismiss();
    previousToken.fill('\0');
    return OpenCodeInstallation{ config, backup, secret };
}
