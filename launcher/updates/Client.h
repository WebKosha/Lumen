// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QObject>
#include <QPointer>
#include <QSaveFile>
#include <QTemporaryDir>
#include <functional>
#include <memory>
#include "Release.h"

class QNetworkAccessManager;
class QNetworkReply;

namespace LumenUpdates {
class Client final : public QObject {
    Q_OBJECT
public:
    enum class State { Idle, Checking, Available, Downloading, Ready, UpToDate, Error };
    Client(QNetworkAccessManager* network, QString currentVersion, QObject* parent = nullptr);
    ~Client() override;
    State state() const { return m_state; }
    bool busy() const { return m_state == State::Checking || m_state == State::Downloading; }
    const QString& message() const { return m_message; }
    const std::optional<Release>& release() const { return m_release; }
    int progress() const { return m_progress; }
    void check();
    void download();
    void cancel();
    Result<QString> verifiedInstaller() const;
    void retainInstaller();
signals:
    void changed();
private:
    using Completion = std::function<void(QByteArray)>;
    void fetch(const QUrl& url, qint64 limit, bool file, int redirects, Completion done);
    void downloadInstaller();
    void setState(State state, const QString& message);
    void fail(const QString& message);
    QNetworkAccessManager* m_network;
    QString m_currentVersion;
    State m_state = State::Idle;
    QString m_message;
    int m_progress = 0;
    quint64 m_generation = 0;
    std::optional<Release> m_release;
    QPointer<QNetworkReply> m_reply;
    std::unique_ptr<QTemporaryDir> m_directory;
    std::unique_ptr<QSaveFile> m_file;
    QString m_installer;
};
}
