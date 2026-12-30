// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QUrl>
#include "LocalServer.h"
#include "Result.h"

namespace MCP {
struct ContentFile {
    QString provider, project, version, kind, name;
    QUrl url;
    QByteArray hash;
    int hashAlgorithm = 0;
    qint64 size = 0;
    QJsonArray dependencies;
    QJsonArray gameVersions, loaders;
    QJsonObject describe() const;
};

// Only generated official API endpoints and provider-approved CDN files.
// The server token and launcher/account credentials are never forwarded.
class CatalogClient final : public QObject {
    Q_OBJECT
   public:
    explicit CatalogClient(QObject* parent = nullptr);
    QString curseForgeKey;
    Result<QJsonObject> search(const QString& provider, const QString& kind, const QString& query,
        const QString& gameVersion, const QString& loader, int offset, Context context);
    Result<QJsonArray> versions(const QString& provider, const QString& project,
        const QString& gameVersion, const QString& loader, Context context);
    Result<ContentFile> file(const QString& provider, const QString& project, const QString& version, Context context);
    Result<QString> projectForVersion(const QString& version, Context context);
    Result<QJsonDocument> metadata(const QString& uid, Context context);
    Result<> download(const ContentFile& file, const QString& destination, Context context);
    static bool validId(const QString& id);
    static bool allowedDownload(const QUrl& url);
   private:
    Result<QJsonDocument> json(const QUrl& url, Context context);
    Result<QByteArray> get(const QUrl& url, qsizetype limit, Context context, bool api);
    QNetworkAccessManager m_network;
};
}
