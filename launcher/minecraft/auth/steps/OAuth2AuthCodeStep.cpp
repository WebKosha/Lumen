// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2022 Sefa Eyeoglu <contact@scrumplex.net>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, version 3.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 * This file incorporates work covered by the following copyright and
 * permission notice:
 *
 *      Copyright 2013-2021 MultiMC Contributors
 *
 *      Licensed under the Apache License, Version 2.0 (the "License");
 *      you may not use this file except in compliance with the License.
 *      You may obtain a copy of the License at
 *
 *          http://www.apache.org/licenses/LICENSE-2.0
 *
 *      Unless required by applicable law or agreed to in writing, software
 *      distributed under the License is distributed on an "AS IS" BASIS,
 *      WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *      See the License for the specific language governing permissions and
 *      limitations under the License.
 */

#include "OAuth2AuthCodeStep.h"

#include <QAbstractOAuth2>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QOAuthHttpServerReplyHandler>
#include <QOAuthOobReplyHandler>

#include "Application.h"
#include "BuildConfig.h"
#include "FileSystem.h"

#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <utility>

bool isSchemeHandlerRegistered()
{
#ifdef Q_OS_LINUX
    QProcess process;
    process.start("xdg-mime", { "query", "default", "x-scheme-handler/" + BuildConfig.LAUNCHER_APP_BINARY_NAME });
    process.waitForFinished();
    QString output = process.readAllStandardOutput().trimmed();

    return output.contains(APPLICATION->desktopFileName());

#elif defined(Q_OS_WIN)
    QString regPath = QString("HKEY_CURRENT_USER\\Software\\Classes\\%1").arg(BuildConfig.LAUNCHER_APP_BINARY_NAME);
    QSettings settings(regPath, QSettings::NativeFormat);

    const QString registeredRunCommand = settings.value("shell/open/command/.").toString().replace("\\", "/");
    return registeredRunCommand.contains(QCoreApplication::applicationFilePath());
#endif
    return true;
}

class CustomOAuthOobReplyHandler : public QOAuthOobReplyHandler {
    Q_OBJECT

   public:
    explicit CustomOAuthOobReplyHandler(QObject* parent = nullptr) : QOAuthOobReplyHandler(parent)
    {
        connect(APPLICATION, &Application::oauthReplyRecieved, this, &QOAuthOobReplyHandler::callbackReceived);
    }
    ~CustomOAuthOobReplyHandler() override
    {
        disconnect(APPLICATION, &Application::oauthReplyRecieved, this, &QOAuthOobReplyHandler::callbackReceived);
    }
    QString callback() const override { return BuildConfig.LAUNCHER_APP_BINARY_NAME + "://oauth/microsoft"; }

   protected:
    void networkReplyFinished(QNetworkReply* reply) override
    {
        if (reply->error() != QNetworkReply::NoError) {
            qWarning() << "OAuth2 request failed, HTTP status:" << reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        }

        QOAuthOobReplyHandler::networkReplyFinished(reply);
    }
};

class LoggingOAuthHttpServerReplyHandler final : public QOAuthHttpServerReplyHandler {
    Q_OBJECT

   public:
    explicit LoggingOAuthHttpServerReplyHandler(QObject* parent = nullptr)
        : QOAuthHttpServerReplyHandler(QHostAddress::LocalHost, 0, parent) {}

   protected:
    void networkReplyFinished(QNetworkReply* reply) override
    {
        if (reply->error() != QNetworkReply::NoError) {
            qWarning() << "OAuth2 request failed, HTTP status:" << reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        }

        QOAuthHttpServerReplyHandler::networkReplyFinished(reply);
    }
};

OAuth2AuthCodeStep::OAuth2AuthCodeStep(AccountData* data, OAuth2ServerInfo info, bool silent, QNetworkAccessManager* network)
    : AuthStep(data), m_silent(silent), m_info(std::move(info))
{
    if constexpr (true || QCoreApplication::applicationFilePath().startsWith("/tmp/.mount_") || APPLICATION->isPortable() ||
                  !isSchemeHandlerRegistered())

    {
        auto replyHandler = new LoggingOAuthHttpServerReplyHandler(this);
        m_replyHandler = replyHandler;
        if (m_info.displayName == "Ely.by") replyHandler->setCallbackPath("/oauth/ely");
        replyHandler->setCallbackText(tr("<h1>Lumen</h1><p>Authorization received. Return to Lumen to check the sign-in result.</p>"));
        m_oauth2.setReplyHandler(replyHandler);
    } else {
        m_oauth2.setReplyHandler(new CustomOAuthOobReplyHandler(this));
    }
    m_oauth2.setAuthorizationUrl(m_info.authorizationUrl);
    m_oauth2.setAccessTokenUrl(m_info.accessTokenUrl);
    m_oauth2.setScope(m_info.scopes);
    m_oauth2.setClientIdentifier(m_info.clientId);
    m_oauth2.setPkceMethod(QOAuth2AuthorizationCodeFlow::PkceMethod::S256, 64);
    m_oauth2.setNetworkAccessManager(network ? network : APPLICATION->network());
    m_oauth2.setModifyParametersFunction([this](QAbstractOAuth::Stage stage, QMultiMap<QString, QVariant>* parameters) {
        // Both integrations are public clients. Qt also inserts an empty
        // client secret on refresh; neither application needs one.
        parameters->remove("client_secret");
        if (stage == QAbstractOAuth::Stage::RequestingAuthorization && m_info.displayName == "Microsoft")
            parameters->insert("prompt", "select_account");
    });
    m_timeout.setSingleShot(true);
    connect(&m_timeout, &QTimer::timeout, this, [this] {
        abort();
        emit finished(AccountTaskState::STATE_FAILED_SOFT, tr("Sign-in timed out. Please try again."));
    });

    connect(&m_oauth2, &QOAuth2AuthorizationCodeFlow::granted, this, [this] {
        if (m_cancelled || m_finished) return;
        m_finished = true;
        m_timeout.stop();
        if (m_replyHandler) m_replyHandler->close();
        m_data->clientID = m_oauth2.clientIdentifier();
        m_data->msaToken.issueInstant = QDateTime::currentDateTimeUtc();
        m_data->msaToken.notAfter = m_oauth2.expirationAt();
        m_data->msaToken.extra = m_oauth2.extraTokens();
        m_data->msaToken.refresh_token = m_oauth2.refreshToken();
        m_data->msaToken.token = m_oauth2.token();
        emit finished(AccountTaskState::STATE_WORKING, tr("Got %1 token").arg(m_info.displayName));
    });
    connect(&m_oauth2, &QOAuth2AuthorizationCodeFlow::authorizeWithBrowser, this, &OAuth2AuthCodeStep::authorizeWithBrowser);
    connect(&m_oauth2, &QOAuth2AuthorizationCodeFlow::requestFailed, this, [this, silent](const QAbstractOAuth2::Error err) {
        if (m_cancelled || m_finished) return;
        m_finished = true;
        m_timeout.stop();
        if (m_replyHandler) m_replyHandler->close();
        auto state = AccountTaskState::STATE_FAILED_HARD;
        if (m_oauth2.status() == QAbstractOAuth::Status::Granted || silent) {
            if (err == QAbstractOAuth2::Error::NetworkError) {
                state = AccountTaskState::STATE_OFFLINE;
            } else {
                state = AccountTaskState::STATE_FAILED_SOFT;
            }
        }
        auto message = tr("%1 user authentication failed.").arg(m_info.displayName);
        if (silent) {
            message = tr("Failed to refresh token.");
        }
        qWarning() << message;
        emit finished(state, message);
    });
    connect(&m_oauth2, &QOAuth2AuthorizationCodeFlow::error, this,
            [this](const QString&, const QString&, const QUrl&) {
                if (m_cancelled || m_finished) return;
                m_finished = true;
                m_timeout.stop();
                if (m_replyHandler) m_replyHandler->close();
                emit finished(AccountTaskState::STATE_FAILED_HARD, tr("%1 user authentication failed.").arg(m_info.displayName));
            });

    connect(&m_oauth2, &QOAuth2AuthorizationCodeFlow::extraTokensChanged, this,
            [this](const QVariantMap& tokens) { m_data->msaToken.extra = tokens; });

    connect(&m_oauth2, &QOAuth2AuthorizationCodeFlow::clientIdentifierChanged, this,
            [this](const QString& clientIdentifier) { m_data->clientID = clientIdentifier; });
}

QString OAuth2AuthCodeStep::describe()
{
    return tr("Logging in with %1 account.").arg(m_info.displayName);
}

void OAuth2AuthCodeStep::perform()
{
    if (m_cancelled) return;
    if (m_info.clientId.trimmed().isEmpty() || (!m_silent && m_replyHandler && !m_replyHandler->isListening())) {
        emit finished(AccountTaskState::STATE_FAILED_SOFT, tr("%1 user authentication failed.").arg(m_info.displayName));
        return;
    }
    m_timeout.start(m_silent ? 60000 : 300000);
    if (m_silent) {
        if (m_data->clientID != m_info.clientId) {
            emit finished(AccountTaskState::STATE_DISABLED,
                          tr("%1 user authentication failed - client identification has changed.").arg(m_info.displayName));
            return;
        }
        if (m_data->msaToken.refresh_token.isEmpty()) {
            emit finished(AccountTaskState::STATE_DISABLED, tr("%1 user authentication failed - refresh token is empty.").arg(m_info.displayName));
            return;
        }
        m_oauth2.setRefreshToken(m_data->msaToken.refresh_token);
        m_oauth2.refreshAccessToken();
    } else {
        auto type = m_data->type;
        *m_data = AccountData();
        m_data->type = type;
        m_data->clientID = m_info.clientId;
        m_oauth2.grant();
    }
}

void OAuth2AuthCodeStep::abort()
{
    m_cancelled = true;
    m_timeout.stop();
    if (m_replyHandler) m_replyHandler->close();
    disconnect(&m_oauth2, nullptr, this, nullptr);
}

#include "OAuth2AuthCodeStep.moc"
