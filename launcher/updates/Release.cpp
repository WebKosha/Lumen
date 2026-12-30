// SPDX-License-Identifier: GPL-3.0-only
#include "Release.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QObject>
#include <QRegularExpression>

namespace LumenUpdates {
QUrl releasesApi() { return QUrl("https://api.github.com/repos/WebKosha/Lumen/releases/latest"); }
QUrl releasesPage() { return QUrl("https://github.com/WebKosha/Lumen/releases"); }

Result<QVersionNumber> versionNumber(const QString& value)
{
    static const QRegularExpression syntax("\\Av?(0|[1-9][0-9]{0,5})\\.(0|[1-9][0-9]{0,5})(?:\\.(0|[1-9][0-9]{0,5}))?\\z");
    const auto match = syntax.match(value);
    if (!match.hasMatch()) return std::unexpected(QObject::tr("Invalid Lumen release version."));
    return QVersionNumber(match.captured(1).toInt(), match.captured(2).toInt(), match.captured(3).toInt());
}

bool allowedDownload(const QUrl& url)
{
    if (!url.isValid() || url.scheme() != "https" || !url.userInfo().isEmpty() ||
        url.port(-1) != -1 || !url.fragment().isEmpty()) return false;
    return (url.host() == "github.com" && url.path().startsWith("/WebKosha/Lumen/releases/download/") && !url.hasQuery()) ||
           (url.host() == "release-assets.githubusercontent.com" && !url.path().isEmpty());
}

Result<std::optional<Release>> parseRelease(const QByteArray& bytes, const QString& currentVersion)
{
    if (bytes.size() > 1024 * 1024) return std::unexpected(QObject::tr("The update response is too large."));
    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(bytes, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject())
        return std::unexpected(QObject::tr("Invalid GitHub release response."));
    const auto object = document.object();
    if (!object.value("draft").isBool() || !object.value("prerelease").isBool())
        return std::unexpected(QObject::tr("Invalid GitHub release response."));
    if (object.value("draft").toBool() || object.value("prerelease").toBool()) return std::optional<Release>();
    const auto tag = object.value("tag_name").toString();
    TRY_INTO(const auto version, versionNumber(tag));
    TRY_INTO(const auto current, versionNumber(currentVersion));
    if (QVersionNumber::compare(version, current) <= 0) return std::optional<Release>();
    Release release;
    // Keep the tag's spelling for asset names (1.1 and 1.1.0 compare equally).
    release.version = tag.startsWith('v') ? tag.mid(1) : tag;
    release.filename = "Lumen-Setup-" + release.version + ".exe";
    release.notes = object.value("body").toString().left(16000);
    const QString prefix = "https://github.com/WebKosha/Lumen/releases/download/" + tag + '/';
    int installers = 0, checksums = 0;
    for (const auto& value : object.value("assets").toArray()) {
        const auto asset = value.toObject();
        const auto name = asset.value("name").toString();
        if (name != release.filename && name != release.filename + ".sha256") continue;
        const QUrl url(asset.value("browser_download_url").toString());
        if (!allowedDownload(url) || url != QUrl(prefix + name) || asset.value("state").toString() != "uploaded")
            return std::unexpected(QObject::tr("The release asset does not belong to WebKosha/Lumen."));
        const auto size = asset.value("size").toInteger(-1);
        if (name == release.filename) {
            ++installers;
            release.url = url;
            release.size = size;
            const auto digest = asset.value("digest").toString();
            if (!digest.isEmpty()) {
                static const QRegularExpression valid("\\Asha256:([0-9a-fA-F]{64})\\z");
                const auto match = valid.match(digest);
                if (!match.hasMatch()) return std::unexpected(QObject::tr("The release has no valid SHA-256 checksum."));
                release.sha256 = match.captured(1).toLatin1().toLower();
            }
        } else {
            ++checksums;
            if (size < 1 || size > 16384) return std::unexpected(QObject::tr("Invalid release checksum file."));
            release.checksumUrl = url;
        }
    }
    if (installers != 1 || checksums > 1 || release.size < 1 || release.size > 512LL * 1024 * 1024)
        return std::unexpected(QObject::tr("This release has no supported Windows installer."));
    if (release.sha256.isEmpty() && release.checksumUrl.isEmpty())
        return std::unexpected(QObject::tr("The release has no valid SHA-256 checksum."));
    return std::optional<Release>(release);
}

Result<QByteArray> parseChecksum(const QByteArray& bytes, const QString& filename)
{
    if (bytes.size() > 16384) return std::unexpected(QObject::tr("Invalid release checksum file."));
    const auto text = QString::fromLatin1(bytes).trimmed();
    const QRegularExpression syntax("^([0-9a-fA-F]{64})[ \\t]+\\*?" + QRegularExpression::escape(filename) + '$');
    const auto match = syntax.match(text);
    if (!match.hasMatch()) return std::unexpected(QObject::tr("Invalid release checksum file."));
    return match.captured(1).toLatin1().toLower();
}

bool checkDue(bool enabled, qint64 lastCheck, qint64 now)
{
    return enabled && (lastCheck <= 0 || lastCheck > now || now - lastCheck >= 24 * 60 * 60);
}
}
