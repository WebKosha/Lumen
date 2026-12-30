// SPDX-License-Identifier: GPL-3.0-only
#include <QtTest>
#include <QCryptographicHash>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QOAuthHttpServerReplyHandler>
#include <QTimer>
#include <QUrlQuery>
#include "BuildConfig.h"
#include "minecraft/auth/steps/OAuth2AuthCodeStep.h"

namespace {
class TokenReply final : public QNetworkReply {
public:
    TokenReply(const QNetworkRequest& request,QObject* parent) : QNetworkReply(parent) {
        setRequest(request);setUrl(request.url());setOperation(QNetworkAccessManager::PostOperation);
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute,200);setHeader(QNetworkRequest::ContentTypeHeader,"application/json");
        open(QIODevice::ReadOnly);
        QTimer::singleShot(0,this,[this]{if(!isFinished()){emit readyRead();setFinished(true);emit finished();}});
    }
    void abort() override {setFinished(true);}
    qint64 bytesAvailable() const override {return bytes.size()-offset+QNetworkReply::bytesAvailable();}
protected:
    qint64 readData(char* target,qint64 maximum) override {
        const auto size=qMin(maximum,bytes.size()-offset);if(size<=0)return -1;
        memcpy(target,bytes.constData()+offset,size_t(size));offset+=size;return size;
    }
private:
    QByteArray bytes=R"({"access_token":"synthetic-test-token","refresh_token":"synthetic-test-refresh","token_type":"Bearer","expires_in":3600})";
    qint64 offset=0;
};
class TokenNetwork final : public QNetworkAccessManager {
public:
    QList<QNetworkRequest> requests;QList<QByteArray> bodies;
protected:
    QNetworkReply* createRequest(Operation,const QNetworkRequest& request,QIODevice* outgoing) override {
        requests.append(request);bodies.append(outgoing?outgoing->readAll():QByteArray());return new TokenReply(request,this);
    }
};
OAuth2ServerInfo info() {
    return {.displayName="Ely.by",.clientId="lumen",.scopes="account_info offline_access minecraft_server_session",
        .authorizationUrl=QUrl("https://account.ely.by/oauth2/v1"),
        .accessTokenUrl=QUrl("https://account.ely.by/api/oauth2/v1/token"),
        .deviceCodeUrl=QUrl("https://account.ely.by/api/oauth2/v1/devicecode")};
}
}
class LumenOAuthTest : public QObject {
    Q_OBJECT
private slots:
    void usesConfiguredPublicRegistrations() {
        QCOMPARE(BuildConfig.ELYBY_CLIENT_ID,QString("lumen"));
        QCOMPARE(BuildConfig.MSA_CLIENT_ID,QString("c36a9fb6-4f2a-41ff-90bd-ae7cc92031eb"));
    }
    void publicClientUsesPkceAndRealLoopbackCallback() {
        TokenNetwork tokens;AccountData data;data.type=AccountType::Elyby;
        OAuth2AuthCodeStep step(&data,info(),false,&tokens);
        QSignalSpy browser(&step,&OAuth2AuthCodeStep::authorizeWithBrowser),finished(&step,&AuthStep::finished);
        step.perform();QTRY_COMPARE(browser.size(),1);
        const auto url=browser.at(0).at(0).toUrl();const QUrlQuery query(url);
        QCOMPARE(url.host(),QString("account.ely.by"));QCOMPARE(query.queryItemValue("client_id"),QString("lumen"));
        QCOMPARE(query.queryItemValue("code_challenge_method"),QString("S256"));
        QVERIFY(query.queryItemValue("code_challenge").size()>=43);QVERIFY(!query.hasQueryItem("client_secret"));
        QVERIFY(!query.queryItemValue("state").isEmpty());
        QUrl callback(query.queryItemValue("redirect_uri",QUrl::FullyDecoded));
        QCOMPARE(callback.host(),QString("127.0.0.1"));QCOMPARE(callback.path(),QString("/oauth/ely"));QVERIFY(callback.port()>0);
        QUrlQuery response;response.addQueryItem("code","synthetic-test-code");response.addQueryItem("state",query.queryItemValue("state"));
        callback.setQuery(response);QNetworkAccessManager loopback;loopback.setProxy(QNetworkProxy::NoProxy);
        auto* reply=loopback.get(QNetworkRequest(callback));
        QTRY_COMPARE(finished.size(),1);QTRY_VERIFY(reply->isFinished());reply->deleteLater();
        QCOMPARE(tokens.requests.size(),1);QCOMPARE(tokens.requests.first().url(),info().accessTokenUrl);
        QVERIFY(tokens.requests.first().rawHeader("Authorization").isEmpty());
        const QUrlQuery form(QString::fromUtf8(tokens.bodies.first()));
        QCOMPARE(form.queryItemValue("grant_type"),QString("authorization_code"));QVERIFY(!form.hasQueryItem("client_secret"));
        const auto verifier=form.queryItemValue("code_verifier").toUtf8();QVERIFY(verifier.size()>=43);
        const auto challenge=QCryptographicHash::hash(verifier,QCryptographicHash::Sha256).toBase64(QByteArray::Base64UrlEncoding|QByteArray::OmitTrailingEquals);
        QCOMPARE(QString::fromLatin1(challenge),query.queryItemValue("code_challenge"));
        QCOMPARE(data.msaToken.token,QString("synthetic-test-token"));QCOMPARE(data.clientID,QString("lumen"));
        QVERIFY(!step.findChild<QOAuthHttpServerReplyHandler*>()->isListening());
    }
    void cancelClosesTheCallbackAndDoesNotSaveTokens() {
        TokenNetwork tokens;AccountData data;data.type=AccountType::Elyby;
        OAuth2AuthCodeStep step(&data,info(),false,&tokens);QSignalSpy browser(&step,&OAuth2AuthCodeStep::authorizeWithBrowser);
        QSignalSpy finished(&step,&AuthStep::finished);step.perform();QTRY_COMPARE(browser.size(),1);step.abort();
        QVERIFY(!step.findChild<QOAuthHttpServerReplyHandler*>()->isListening());
        QVERIFY(tokens.requests.isEmpty());QVERIFY(data.msaToken.token.isEmpty());QVERIFY(finished.isEmpty());
    }
    void refreshUsesTheSameClientWithoutASecretOrBrowser() {
        TokenNetwork tokens;AccountData data;data.type=AccountType::Elyby;data.clientID="lumen";
        data.msaToken.refresh_token="synthetic-old-refresh";OAuth2AuthCodeStep step(&data,info(),true,&tokens);
        QSignalSpy finished(&step,&AuthStep::finished),browser(&step,&OAuth2AuthCodeStep::authorizeWithBrowser);
        step.perform();QTRY_COMPARE(finished.size(),1);QVERIFY(browser.isEmpty());QCOMPARE(tokens.requests.size(),1);
        QVERIFY(tokens.requests.first().rawHeader("Authorization").isEmpty());
        const QUrlQuery body(QString::fromUtf8(tokens.bodies.first()));QCOMPARE(body.queryItemValue("grant_type"),QString("refresh_token"));
        QVERIFY(!body.hasQueryItem("client_secret"));QCOMPARE(data.msaToken.refresh_token,QString("synthetic-test-refresh"));
    }
    void microsoftBrowserFlowUsesPkceAndXboxScopes() {
        auto microsoft = info();
        microsoft.displayName = "Microsoft";
        microsoft.clientId = BuildConfig.MSA_CLIENT_ID;
        microsoft.scopes = "XboxLive.SignIn XboxLive.offline_access";
        microsoft.authorizationUrl = QUrl("https://login.microsoftonline.com/consumers/oauth2/v2.0/authorize");
        microsoft.accessTokenUrl = QUrl("https://login.microsoftonline.com/consumers/oauth2/v2.0/token");
        TokenNetwork tokens;
        AccountData data;
        data.type = AccountType::MSA;
        OAuth2AuthCodeStep step(&data, microsoft, false, &tokens);
        QSignalSpy browser(&step, &OAuth2AuthCodeStep::authorizeWithBrowser);
        QSignalSpy finished(&step, &AuthStep::finished);
        step.perform();
        QTRY_COMPARE(browser.size(), 1);
        const auto url = browser.at(0).at(0).toUrl();
        const QUrlQuery query(url);
        QCOMPARE(url.host(), QString("login.microsoftonline.com"));
        QCOMPARE(query.queryItemValue("client_id"), microsoft.clientId);
        QCOMPARE(query.queryItemValue("scope", QUrl::FullyDecoded), microsoft.scopes);
        QCOMPARE(query.queryItemValue("prompt"), QString("select_account"));
        QCOMPARE(query.queryItemValue("code_challenge_method"), QString("S256"));
        QVERIFY(!query.queryItemValue("state").isEmpty());
        QUrl callback(query.queryItemValue("redirect_uri", QUrl::FullyDecoded));
        QCOMPARE(callback.host(), QString("127.0.0.1"));
        QUrlQuery response;
        response.addQueryItem("code", "synthetic-microsoft-code");
        response.addQueryItem("state", query.queryItemValue("state"));
        callback.setQuery(response);
        QNetworkAccessManager loopback;
        loopback.setProxy(QNetworkProxy::NoProxy);
        auto* reply = loopback.get(QNetworkRequest(callback));
        QTRY_COMPARE(finished.size(), 1);
        QTRY_VERIFY(reply->isFinished());
        reply->deleteLater();
        QCOMPARE(tokens.requests.size(), 1);
        QCOMPARE(tokens.requests.first().url(), microsoft.accessTokenUrl);
        QVERIFY(tokens.requests.first().rawHeader("Authorization").isEmpty());
        const QUrlQuery form(QString::fromUtf8(tokens.bodies.first()));
        QCOMPARE(form.queryItemValue("client_id"), microsoft.clientId);
        QVERIFY(!form.hasQueryItem("client_secret"));
        const auto verifier = form.queryItemValue("code_verifier").toUtf8();
        const auto challenge = QCryptographicHash::hash(verifier, QCryptographicHash::Sha256)
            .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
        QCOMPARE(QString::fromLatin1(challenge), query.queryItemValue("code_challenge"));
        QCOMPARE(data.clientID, microsoft.clientId);
    }
    void microsoftRefreshUsesTheConfiguredPublicRegistration() {
        auto microsoft = info();
        microsoft.displayName = "Microsoft";
        microsoft.clientId = BuildConfig.MSA_CLIENT_ID;
        microsoft.accessTokenUrl = QUrl("https://login.microsoftonline.com/consumers/oauth2/v2.0/token");
        TokenNetwork tokens;
        AccountData data;
        data.type = AccountType::MSA;
        data.clientID = microsoft.clientId;
        data.msaToken.refresh_token = "synthetic-microsoft-refresh";
        OAuth2AuthCodeStep step(&data, microsoft, true, &tokens);
        QSignalSpy browser(&step, &OAuth2AuthCodeStep::authorizeWithBrowser);
        QSignalSpy finished(&step, &AuthStep::finished);
        step.perform();
        QTRY_COMPARE(finished.size(), 1);
        QVERIFY(browser.isEmpty());
        QCOMPARE(tokens.requests.size(), 1);
        QCOMPARE(tokens.requests.first().url(), microsoft.accessTokenUrl);
        const QUrlQuery form(QString::fromUtf8(tokens.bodies.first()));
        QCOMPARE(form.queryItemValue("grant_type"), QString("refresh_token"));
        QCOMPARE(form.queryItemValue("client_id"), microsoft.clientId);
        QVERIFY(!form.hasQueryItem("client_secret"));
        QVERIFY(tokens.requests.first().rawHeader("Authorization").isEmpty());
    }
};
QTEST_MAIN(LumenOAuthTest)
#include "LumenOAuth_test.moc"
