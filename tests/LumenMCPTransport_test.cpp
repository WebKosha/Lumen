// SPDX-License-Identifier: GPL-3.0-only
#include <QtTest>
#include <QEventLoop>
#include <QFile>
#include <QJsonDocument>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include "mcp/LocalServer.h"
#include "mcp/CatalogClient.h"
#include "mcp/Safety.h"
#include "mcp/PackArchive.h"
#include "mcp/ToolService.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"
#include "settings/INISettingsObject.h"

class LumenMCPTransportTest : public QObject {
    Q_OBJECT
   private:
    QByteArray token=QByteArray(64,'a');
    struct Response { int status=0; QMap<QByteArray,QByteArray> headers; QJsonObject body; };
    Response exchange(MCP::LocalServer& server,const QJsonObject& rpc,QMap<QByteArray,QByteArray> headers={},const QByteArray& method="POST",const QByteArray& raw={})
    {
        const auto body=raw.isEmpty() ? QJsonDocument(rpc).toJson(QJsonDocument::Compact) : raw;
        const QMap<QByteArray,QByteArray> defaults{{"Host","127.0.0.1:"+QByteArray::number(server.port())},{"Authorization","Bearer "+token},
            {"Content-Type","application/json"},{"Accept","application/json, text/event-stream"},{"Content-Length",QByteArray::number(body.size())}};
        for (auto it=defaults.cbegin();it!=defaults.cend();++it) if (!headers.contains(it.key())) headers.insert(it.key(),it.value());
        QByteArray request=method+" /mcp HTTP/1.1\r\n";
        for (auto it=headers.cbegin();it!=headers.cend();++it) request+=it.key()+": "+it.value()+"\r\n";
        request+="\r\n"+body;
        QTcpSocket socket;
        QEventLoop loop;
        QTimer timeout;
        timeout.setSingleShot(true);
        timeout.start(4000);
        connect(&timeout,&QTimer::timeout,&loop,&QEventLoop::quit);
        connect(&socket,&QTcpSocket::connected,&loop,[&]{socket.write(request);});
        connect(&socket,&QTcpSocket::disconnected,&loop,&QEventLoop::quit);
        socket.connectToHost(QHostAddress::LocalHost,server.port());
        loop.exec();
        const auto bytes=socket.readAll();
        const auto split=bytes.indexOf("\r\n\r\n");
        Response result;
        if (split<0) return result;
        const auto lines=bytes.left(split).split('\n');
        result.status=lines.first().split(' ').value(1).toInt();
        for (const auto& rawLine : lines.mid(1)) {
            const auto line=rawLine.trimmed();
            const auto colon=line.indexOf(':');
            result.headers.insert(line.left(colon).toLower(),line.mid(colon+1).trimmed());
        }
        result.body=QJsonDocument::fromJson(bytes.mid(split+4)).object();
        return result;
    }
    QJsonObject modern(const QString& method,const QJsonObject& fields={}) {
        QJsonObject params=fields;
        params.insert("_meta",QJsonObject{{"io.modelcontextprotocol/protocolVersion","2026-07-28"},
            {"io.modelcontextprotocol/clientInfo",QJsonObject{{"name","Protocol test"},{"version","1"}}},
            {"io.modelcontextprotocol/clientCapabilities",QJsonObject{}}});
        return {{"jsonrpc","2.0"},{"id",1},{"method",method},{"params",params}};
    }
    QMap<QByteArray,QByteArray> modernHeaders(const QByteArray& method,const QByteArray& name={}) {
        QMap<QByteArray,QByteArray> result{{"MCP-Protocol-Version","2026-07-28"},{"Mcp-Method",method}};
        if (!name.isEmpty()) result.insert("Mcp-Name",name);
        return result;
    }
   private slots:
    void pinnedComponentsAreReadableBeforeTheFirstMetadataResolve()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        INISettingsObject global(dir.filePath("global.cfg"));
        for (const auto* key : {"ShowGameTime","RecordGameTime","PreLoadCommand","PreLaunchCommand","WrapperCommand","PostExitCommand",
                               "ShowConsole","AutoCloseConsole","ShowConsoleOnError","LogPrePostOutput","ConsoleMaxLines",
                               "ConsoleOverflowStop","EnableDiscordRichPresence"})
            global.registerSetting(key,false);
        const QByteArray saved=R"({"formatVersion":1,"components":[
            {"uid":"net.minecraft","version":"1.20.1","important":true},
            {"uid":"net.fabricmc.fabric-loader","version":"0.16.10","cachedVersion":""},
            {"uid":"custom.component","version":"base-version","cachedVersion":"custom-version"}]})";
        QFile file(dir.filePath("mmc-pack.json"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(saved),saved.size());
        file.close();
        MinecraftInstance item(&global,std::make_unique<INISettingsObject>(dir.filePath("instance.cfg")),dir.path());
        auto* profile=item.getPackProfile();
        QVERIFY(profile->ensureLoaded());
        QCOMPARE(profile->getComponentVersion("net.minecraft"),QString("1.20.1"));
        QCOMPARE(profile->getComponentVersion("net.fabricmc.fabric-loader"),QString("0.16.10"));
        QCOMPARE(profile->getComponentVersion("custom.component"),QString("custom-version"));
        profile->saveNow();
        QVERIFY(profile->ensureLoaded());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(),saved);
    }
    void modernDiscoveryAndToolsWorkWithoutAnInitializationSession()
    {
        MCP::LocalServer server;
        QVERIFY(server.start(0,token));
        server.tools=[] { return QJsonArray{QJsonObject{{"name","test"},{"inputSchema",QJsonObject{{"type","object"}}}}}; };
        server.call=[](const QString& name,const QJsonObject& args,MCP::Context context,MCP::Reply reply) {
            reply(MCP::toolResult({{"name",name},{"arguments",args},{"client",context->client}}));
        };
        const auto discovery=exchange(server,modern("server/discover"),modernHeaders("server/discover"));
        QCOMPARE(discovery.status,200);
        QVERIFY(discovery.body["result"].toObject()["supportedVersions"].toArray().contains("2026-07-28"));
        QVERIFY(!discovery.headers.contains("mcp-session-id"));
        const auto list=exchange(server,modern("tools/list"),modernHeaders("tools/list"));
        QCOMPARE(list.body["result"].toObject()["tools"].toArray().size(),1);
        QCOMPARE(list.body["result"].toObject()["cacheScope"].toString(),QString("private"));
        QVERIFY(list.body["result"].toObject().contains("ttlMs"));
        QCOMPARE(list.body["result"].toObject()["ttlMs"].toInt(),0);
        const auto called=exchange(server,modern("tools/call",{{"name","test"},{"arguments",QJsonObject{{"value",true}}}}),modernHeaders("tools/call","test"));
        QCOMPARE(called.status,200);
        QCOMPARE(called.body["result"].toObject()["resultType"].toString(),QString("complete"));
        QCOMPARE(called.body["result"].toObject()["structuredContent"].toObject()["client"].toString(),QString("Protocol test"));
        QCOMPARE(exchange(server,modern("unknown"),modernHeaders("unknown")).status,404);
    }
    void legacyInitializeAndSessionLifecycleRemainCompatible()
    {
        MCP::LocalServer server;
        QVERIFY(server.start(0,token));
        const auto initialized=exchange(server,{{"jsonrpc","2.0"},{"id",1},{"method","initialize"},
            {"params",QJsonObject{{"protocolVersion","2025-11-25"},{"capabilities",QJsonObject{}},{"clientInfo",QJsonObject{{"name","Old client"},{"version","1"}}}}}});
        QCOMPARE(initialized.status,200);
        const auto sid=initialized.headers.value("mcp-session-id");
        QVERIFY(!sid.isEmpty());
        QMap<QByteArray,QByteArray> headers{{"Mcp-Session-Id",sid},{"MCP-Protocol-Version","2025-11-25"}};
        QCOMPARE(exchange(server,{{"jsonrpc","2.0"},{"method","notifications/initialized"}},headers).status,202);
        const auto listed=exchange(server,{{"jsonrpc","2.0"},{"id",2},{"method","tools/list"}},headers);
        QCOMPARE(listed.status,200);
        QVERIFY(!listed.body["result"].toObject().contains("resultType"));
        QCOMPARE(exchange(server,{},headers,"DELETE").status,200);
        QCOMPARE(exchange(server,{{"jsonrpc","2.0"},{"id",3},{"method","ping"}},headers).status,404);
    }
    void browserOriginsAndWrongCredentialsAreRejectedBeforeDispatch()
    {
        MCP::LocalServer server;
        QVERIFY(server.start(0,token));
        const auto request=modern("tools/list");
        auto headers=modernHeaders("tools/list");
        headers.insert("Origin","https://untrusted.example");
        QCOMPARE(exchange(server,request,headers).status,403);
        headers["Origin"]="http://localhost:1234";
        QCOMPARE(exchange(server,request,headers).status,403);
        headers.remove("Origin");
        headers.insert("Authorization","Bearer wrong");
        QCOMPARE(exchange(server,request,headers).status,401);
        headers.remove("Authorization"); headers.insert("Host","untrusted.example");
        QCOMPARE(exchange(server,request,headers).status,403);
        headers.remove("Host"); headers.insert("Transfer-Encoding","chunked");
        QCOMPARE(exchange(server,request,headers).status,400);
        headers.remove("Transfer-Encoding"); headers.insert("Content-Length","99999999");
        QCOMPARE(exchange(server,request,headers).status,413);
    }
    void metadataMismatchAndMalformedJsonNeverCallTools()
    {
        MCP::LocalServer server;
        QVERIFY(server.start(0,token));
        int calls=0;
        server.call=[&](const auto&,const auto&,auto,auto reply){++calls;reply(MCP::toolResult({}));};
        const auto rpc=modern("tools/call",{{"name","test"},{"arguments",QJsonObject{}}});
        auto headers=modernHeaders("tools/call","other");
        auto response=exchange(server,rpc,headers);
        QCOMPARE(response.status,400);
        QCOMPARE(response.body["error"].toObject()["code"].toInt(),-32020);
        headers=modernHeaders("tools/call","test");
        QCOMPARE(exchange(server,rpc,headers,"POST","not json").status,400);
        QCOMPARE(exchange(server,rpc,headers,"POST","[]").status,400);
        headers["MCP-Protocol-Version"]="2099-01-01";
        response=exchange(server,rpc,headers);
        QCOMPARE(response.body["error"].toObject()["code"].toInt(),-32022);
        QCOMPARE(calls,0);
    }
    void pathConfinementRejectsWindowsDevicesTraversalAndStreams()
    {
        QTemporaryDir dir;
        QVERIFY(QDir().mkpath(dir.filePath("logs")));
        QFile file(dir.filePath("logs/latest.log"));
        QVERIFY(file.open(QIODevice::WriteOnly)); file.write("example"); file.close();
        QVERIFY(MCP::confinedPath(dir.path(),"logs/latest.log"));
        for (const auto* path : {"../accounts.json","logs/../latest.log","C:/Windows/win.ini","logs\\latest.log","logs/latest.log:secret","CON","aux.txt","logs/trailing.","/etc/passwd"})
            QVERIFY2(!MCP::confinedPath(dir.path(),path,false),path);
        QVERIFY(!MCP::safeFileName("NUL.json"));
        QVERIFY(!MCP::safeFileName(QStringLiteral("COM¹.jar")));
        QVERIFY(!MCP::safeFileName("CONOUT$.log"));
        QVERIFY(!MCP::safeFileName("AUX .json"));
    }
    void tokenIsPersistentAndProtectedOnWindows()
    {
        QTemporaryDir dir;
        const auto path=dir.filePath("mcp-access.dat");
        auto first=MCP::localToken(path);
        QVERIFY(first && first->size()==64);
        auto second=MCP::localToken(path);
        QVERIFY(second && *first==*second);
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
#ifdef Q_OS_WIN
        QVERIFY(!file.readAll().contains(*first));
#endif
        file.close();
        auto rotated=MCP::localToken(path,true);
        QVERIFY(rotated && *rotated!=*first);
    }
    void logSecretsAreRedactedAndCatalogDestinationsAreRestricted()
    {
        const auto text=MCP::redactLog("--accessToken secret123 Authorization: Bearer hidden123 password=secret456 email@example.com");
        QVERIFY(!text.contains("secret123") && !text.contains("hidden123") && !text.contains("secret456") && !text.contains("email@example.com"));
        QVERIFY(MCP::CatalogClient::allowedDownload(QUrl("https://cdn.modrinth.com/data/x/file.jar")));
        for (const auto* url : {"http://cdn.modrinth.com/file.jar","https://cdn.modrinth.com.attacker.example/file.jar","http://127.0.0.1/file.jar","https://user:pass@cdn.modrinth.com/file.jar","https://cdn.modrinth.com:444/file.jar"})
            QVERIFY(!MCP::CatalogClient::allowedDownload(QUrl(url)));
    }
    void toolAllowlistCannotChangePermissionsOrCommands()
    {
        QTemporaryDir dir;
        INISettingsObject settings(dir.filePath("settings.cfg"));
        MCP::registerSettings(&settings);
        settings.registerSetting("McpCanary","unchanged");
        MCP::ToolService service(&settings,nullptr,nullptr);
        auto context=std::make_shared<MCP::RequestContext>(); context->client="Test client";
        settings.set("McpServerEnabled",true);
        settings.set("McpPermissionLauncherSettings","allow");
        QJsonObject result;
        for (const auto* key : {"McpPermissionReadLogs","PreLaunchCommand","JavaPath","ModrinthToken","McpCanary"}) {
            service.call("settings.update",{{key,"injected"}},context,[&](const auto& reply){result=reply;});
            QVERIFY(result.value("isError").toBool());
        }
        QCOMPARE(settings.get("McpCanary").toString(),QString("unchanged"));
        service.call("lumen.status",{},context,[&](const auto& reply){result=reply;});
        QVERIFY(!result.value("isError").toBool());
        settings.set("McpServerEnabled",false);
        service.call("lumen.status",{},context,[&](const auto& reply){result=reply;});
        QVERIFY(result.value("isError").toBool());
    }
};

QTEST_MAIN(LumenMCPTransportTest)
#include "LumenMCPTransport_test.moc"
