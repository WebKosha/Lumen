// SPDX-License-Identifier: GPL-3.0-only
#include "Client.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStandardPaths>
#include <QTimer>

namespace LumenUpdates {
Client::Client(QNetworkAccessManager* network, QString version, QObject* parent)
    : QObject(parent), m_network(network), m_currentVersion(std::move(version)) {}
Client::~Client()
{
    ++m_generation;
    if (m_reply) { m_reply->disconnect(this); m_reply->abort(); }
}

void Client::setState(State state, const QString& message)
{
    m_state = state;
    m_message = message;
    emit changed();
}
void Client::fail(const QString& message)
{
    if (m_file) m_file->cancelWriting();
    m_file.reset();
    setState(State::Error, message);
}

void Client::fetch(const QUrl& url, qint64 limit, bool file, int redirects, Completion done)
{
    if ((url != releasesApi() && !allowedDownload(url)) || redirects > 5) {
        fail(tr("The update download was redirected to an untrusted address."));
        return;
    }
    const auto generation = m_generation;
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, "Lumen/" + m_currentVersion + " (+https://github.com/WebKosha/Lumen)");
    request.setRawHeader("Accept", url == releasesApi() ? "application/vnd.github+json" : "application/octet-stream");
    request.setRawHeader("X-GitHub-Api-Version", "2022-11-28");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
    request.setTransferTimeout(30000);
    auto* reply = m_network->get(request);
    m_reply = reply;
    reply->setReadBufferSize(128 * 1024);
    auto* deadline = new QTimer(reply);
    deadline->setSingleShot(true);
    connect(deadline, &QTimer::timeout, reply, &QNetworkReply::abort);
    deadline->start(file ? 10 * 60 * 1000 : 45000);
    struct Response { QByteArray bytes; qint64 count = 0; QString error; };
    auto response = std::make_shared<Response>();
    const auto read = [this, reply, response, limit, file, generation] {
        if (generation != m_generation) return;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        while (reply->bytesAvailable()) {
            const auto chunk = reply->read(128 * 1024);
            if (chunk.isEmpty()) break;
            // Redirect/error bodies are not part of the executable or response.
            if (status != 200) continue;
            response->count += chunk.size();
            if (response->count > limit) { response->error = tr("The update response is too large."); reply->abort(); return; }
            if (file) {
                if (!m_file || m_file->write(chunk) != chunk.size()) {
                    response->error = tr("Could not save the update installer."); reply->abort(); return;
                }
                m_progress = int(response->count * 100 / limit);
                emit changed();
            } else response->bytes += chunk;
        }
    };
    connect(reply, &QNetworkReply::readyRead, this, read);
    connect(reply, &QNetworkReply::finished, this, [this, reply, response, read, url, limit, file, redirects,
                                                   generation, done = std::move(done)]() mutable {
        reply->deleteLater();
        if (generation != m_generation) return;
        read();
        m_reply.clear();
        if (!response->error.isEmpty()) { fail(response->error); return; }
        const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status >= 300 && status < 400) {
            fetch(url.resolved(reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl()), limit, file, redirects + 1,
                  std::move(done));
            return;
        }
        if (status == 404 && url == releasesApi()) {
            fail(tr("No public release is available in WebKosha/Lumen yet, or the repository is private.")); return;
        }
        if (status == 403 || status == 429) { fail(tr("GitHub request limit reached. Try again later.")); return; }
        if (reply->error() != QNetworkReply::NoError || status != 200) {
            fail(tr("Could not contact GitHub (HTTP %1). Your current version is unchanged.").arg(status)); return;
        }
        done(response->bytes);
    });
}

void Client::check()
{
    if (busy()) return;
    ++m_generation;
    m_release.reset();
    m_file.reset();
    m_directory.reset();
    m_installer.clear();
    setState(State::Checking, tr("Checking WebKosha/Lumen…"));
    fetch(releasesApi(), 1024 * 1024, false, 0, [this](const QByteArray& bytes) {
        const auto parsed = parseRelease(bytes, m_currentVersion);
        if (!parsed) { fail(parsed.error()); return; }
        m_release = *parsed;
        if (!m_release) { setState(State::UpToDate, tr("You have the latest stable version.")); return; }
        setState(State::Available, tr("Lumen %1 is available.").arg(m_release->version));
    });
}

void Client::download()
{
    if (!m_release || busy()) return;
    ++m_generation;
    m_progress = 0;
    m_file.reset();
    m_directory.reset();
    m_installer.clear();
    setState(State::Downloading, tr("Downloading Lumen %1…").arg(m_release->version));
    if (!m_release->sha256.isEmpty()) { downloadInstaller(); return; }
    fetch(m_release->checksumUrl, 16384, false, 0, [this](const QByteArray& bytes) {
        const auto checksum = parseChecksum(bytes, m_release->filename);
        if (!checksum) { fail(checksum.error()); return; }
        m_release->sha256 = *checksum;
        downloadInstaller();
    });
}

void Client::downloadInstaller()
{
    const auto cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/updates";
    if (!QDir().mkpath(cache)) { fail(tr("Could not save the update installer.")); return; }
    m_directory = std::make_unique<QTemporaryDir>(cache + "/download-XXXXXX");
    if (!m_directory->isValid()) { fail(tr("Could not save the update installer.")); return; }
    m_installer = m_directory->filePath(m_release->filename);
    m_file = std::make_unique<QSaveFile>(m_installer);
    if (!m_file->open(QIODevice::WriteOnly)) { fail(tr("Could not save the update installer.")); return; }
    fetch(m_release->url, m_release->size, true, 0, [this](const QByteArray&) {
        if (!m_file->commit()) { fail(tr("Could not save the update installer.")); return; }
        m_file.reset();
        const auto verified = verifiedInstaller();
        if (!verified) { m_directory.reset(); fail(verified.error()); return; }
        m_progress = 100;
        setState(State::Ready, tr("Update verified. Ready to install."));
    });
}

Result<QString> Client::verifiedInstaller() const
{
    QFile file(m_installer);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!m_release || m_installer.isEmpty() || QFileInfo(m_installer).isSymLink() ||
        !file.open(QIODevice::ReadOnly) || file.size() != m_release->size || !hash.addData(&file) ||
        hash.result().toHex() != m_release->sha256)
        return std::unexpected(tr("Update verification failed. Nothing was installed."));
    return m_installer;
}

void Client::retainInstaller() { if (m_directory) m_directory->setAutoRemove(false); }
void Client::cancel()
{
    if (!busy()) return;
    ++m_generation;
    if (m_reply) m_reply->abort();
    m_reply.clear();
    if (m_file) m_file->cancelWriting();
    m_file.reset();
    m_directory.reset();
    setState(m_release ? State::Available : State::Idle, tr("Update cancelled. Your current version is unchanged."));
}
}
