// SPDX-License-Identifier: GPL-3.0-only
#include "GameOptions.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScopeGuard>
#include <QSet>
#include <archive.h>
#include <archive_entry.h>
#include "GameLanguage.h"
#include "settings/SettingsObject.h"

namespace GameOptions {
Result<> Profile::validate() const
{
    if (values.size() > catalog().size()) return std::unexpected(QStringLiteral("Too many Minecraft options"));
    for (auto it = values.cbegin(); it != values.cend(); ++it) {
        const auto* option = find(it.key());
        if (!option) return std::unexpected(QString("Unknown Minecraft option: %1").arg(it.key()));
        TRY(validateValue(*option, it.value()));
    }
    return {};
}

QString Profile::encode() const
{
    QJsonObject json;
    for (auto it = values.cbegin(); it != values.cend(); ++it) json.insert(it.key(), it.value());
    return QString::fromUtf8(QJsonDocument(QJsonObject{ { "schema", 1 }, { "enabled", enabled }, { "values", json } }).toJson(QJsonDocument::Compact));
}

Result<Profile> Profile::decode(const QString& json)
{
    if (json.size() > 64 * 1024) return std::unexpected(QStringLiteral("Common Minecraft settings exceed 64 KiB"));
    const auto document = QJsonDocument::fromJson(json.toUtf8());
    const auto object = document.object();
    if (!document.isObject() || object.value("schema") != QJsonValue(1) ||
        !object.value("enabled").isBool() || !object.value("values").isObject())
        return std::unexpected(QStringLiteral("Invalid common Minecraft settings; nothing was changed"));
    Profile profile;
    profile.enabled = object.value("enabled").toBool();
    const auto values = object.value("values").toObject();
    for (auto it = values.begin(); it != values.end(); ++it) {
        if (!it.value().isString()) return std::unexpected(QStringLiteral("Invalid common Minecraft setting type"));
        profile.values.insert(it.key(), it.value().toString());
    }
    TRY(profile.validate());
    return profile;
}

Result<Profile> Profile::read(SettingsObject* settings) { return decode(settings->get("MinecraftCommonOptions").toString()); }
void Profile::write(SettingsObject* settings) const { settings->set("MinecraftCommonOptions", encode()); }

namespace {
int versionNumber(const QString& version)
{
    static const QRegularExpression pattern("\\A(1|2[6-9]|[3-9][0-9])\\.([0-9]{1,2})(?:\\.([0-9]{1,2}))?(?:-(?:pre|rc)[0-9]+)?\\z");
    const auto match = pattern.match(version);
    if (!match.hasMatch()) return 0;
    return match.captured(1).toInt() * 10000 + match.captured(2).toInt() * 100 + match.captured(3).toInt();
}

QByteArray quoted(const QString& text)
{
    auto json = QJsonDocument(QJsonArray{ text }).toJson(QJsonDocument::Compact);
    return json.mid(1, json.size() - 2);
}

// LWJGL 2 and GLFW use different key representations. Do not write a GLFW
// string into an old instance. Unsupported keys are skipped, not rebound.
QString legacyKey(const QString& value)
{
    static const QStringList rows{
        "unknown:0", "escape:1", "1:2", "2:3", "3:4", "4:5", "5:6", "6:7", "7:8", "8:9", "9:10", "0:11",
        "minus:12", "equal:13", "backspace:14", "tab:15", "q:16", "w:17", "e:18", "r:19", "t:20", "y:21", "u:22",
        "i:23", "o:24", "p:25", "left.bracket:26", "right.bracket:27", "enter:28", "left.control:29", "a:30", "s:31",
        "d:32", "f:33", "g:34", "h:35", "j:36", "k:37", "l:38", "semicolon:39", "apostrophe:40", "grave.accent:41",
        "left.shift:42", "backslash:43", "z:44", "x:45", "c:46", "v:47", "b:48", "n:49", "m:50", "comma:51",
        "period:52", "slash:53", "right.shift:54", "left.alt:56", "space:57", "caps.lock:58", "f1:59", "f2:60",
        "f3:61", "f4:62", "f5:63", "f6:64", "f7:65", "f8:66", "f9:67", "f10:68", "f11:87", "f12:88",
        "right.control:157", "right.alt:184", "home:199", "up:200", "page.up:201", "left:203", "right:205",
        "end:207", "down:208", "page.down:209", "insert:210", "delete:211"
    };
    if (value.startsWith("key.mouse.")) {
        const auto button = value.mid(10);
        if (button == "left") return "-100";
        if (button == "right") return "-99";
        if (button == "middle") return "-98";
        return QString::number(-101 + button.toInt());
    }
    const auto name = value.mid(13);
    for (const auto& row : rows) if (row.section(':', 0, 0) == name) return row.section(':', 1);
    return {};
}
}

int dataVersionFromJar(const QString& jarPath)
{
    if (jarPath.isEmpty()) return 0;
    auto* archive = archive_read_new();
    if (!archive) return 0;
    const auto release = qScopeGuard([&] { archive_read_free(archive); });
    archive_read_support_format_zip(archive);
    if (archive_read_open_filename_w(archive, jarPath.toStdWString().c_str(), 10240) != ARCHIVE_OK) return 0;
    archive_entry* entry = nullptr;
    for (int count = 0; count < 100000 && archive_read_next_header(archive, &entry) == ARCHIVE_OK; ++count) {
        const auto* name = archive_entry_pathname_utf8(entry);
        if (!name || QByteArray(name) != "version.json") { archive_read_data_skip(archive); continue; }
        if (archive_entry_size(entry) < 0 || archive_entry_size(entry) > 65536) return 0;
        QByteArray contents;
        char buffer[4096];
        la_ssize_t read;
        while ((read = archive_read_data(archive, buffer, sizeof(buffer))) > 0) {
            if (contents.size() + read > 65536) return 0;
            contents.append(buffer, read);
        }
        if (read < 0) return 0;
        const auto version = QJsonDocument::fromJson(contents).object().value("world_version").toInt();
        return version > 0 && version < 1000000 ? version : 0;
    }
    return 0;
}

Result<Applied> apply(const Profile& profile, const QString& gameRoot, const QString& releaseVersion, int clientDataVersion)
{
    Applied report;
    if (!profile.enabled || profile.values.isEmpty()) return report;
    TRY(profile.validate());
    const int version = versionNumber(releaseVersion);
    if (version < 10702) {
        report.skipped = profile.values.keys();
        return report;
    }
    // 1.13 predates version.json in the client JAR. These released data versions
    // are fixed; newer clients provide their own value, so no rolling table is used.
    if (clientDataVersion == 0) {
        static const QMap<QString, int> preVersionJson{ { "1.13", 1519 }, { "1.13.1", 1628 }, { "1.13.2", 1631 } };
        clientDataVersion = preVersionJson.value(releaseVersion);
    }
    const auto path = QDir(gameRoot).filePath("options.txt");
    QFile input(path);
    const QFileInfo info(path);
    QByteArray original;
    if (info.isSymLink() || (info.exists() && !info.isFile()))
        return std::unexpected(QStringLiteral("Linked or non-file options.txt was left unchanged"));
    if (info.exists()) {
        if (!input.open(QIODevice::ReadOnly) || input.size() > 4 * 1024 * 1024)
            return std::unexpected(QStringLiteral("Cannot read options.txt, or file exceeds 4 MiB"));
        original = input.read(4 * 1024 * 1024 + 1);
        if (original.size() > 4 * 1024 * 1024)
            return std::unexpected(QStringLiteral("Cannot read options.txt, or file exceeds 4 MiB"));
        if (input.error() != QFileDevice::NoError) return std::unexpected(input.errorString());
        input.close();
    }
    else if (QFileInfo::exists(path)) {
        return std::unexpected(QStringLiteral("options.txt appeared during preparation; try again"));
    }
    if (original.contains('\0')) return std::unexpected(QStringLiteral("Unrecognized options.txt encoding; file was left unchanged"));
    QByteArray body = original, bom;
    if (body.startsWith("\xEF\xBB\xBF")) { bom = body.first(3); body.remove(0, 3); }
    const bool crlf = body.contains("\r\n");
    QMap<QByteArray, QByteArray> existing;
    for (auto line : body.split('\n')) {
        if (line.endsWith('\r')) line.chop(1);
        const auto colon = line.indexOf(':');
        if (colon > 0) existing.insert(line.first(colon), line.mid(colon + 1));
    }
    // Never relabel an old options file as new: that would suppress Minecraft's
    // own data fixes for all the options we deliberately leave untouched.
    if (version >= 11300) {
        const auto stored = existing.value("version").toInt();
        const auto format = [](int data) { return data < 1519 ? 0 : data < 2566 ? 1 : data < 3218 ? 2 : data < 4671 ? 3 : 4; };
        if (clientDataVersion <= 0 || (info.exists() && format(stored) != format(clientDataVersion)))
            return std::unexpected(QStringLiteral("Minecraft must save this options.txt once before common settings can be applied safely"));
    }
    QMap<QByteArray, QByteArray> changes;
    for (auto it = profile.values.cbegin(); it != profile.values.cend(); ++it) {
        const auto& option = *find(it.key());
        if (version < option.since) { report.skipped.append(it.key()); continue; }
        auto key = it.key().toUtf8();
        QByteArray value = it.value().toUtf8();
        if (option.kind == Kind::Fov) value = QByteArray::number((it.value().toDouble() - 70.0) / 40.0, 'g', 12);
        if (option.kind == Kind::Integer || option.kind == Kind::Decimal) value = QByteArray::number(it.value().toDouble(), 'g', 12);
        if (option.kind == Kind::Key && version < 11300) {
            value = legacyKey(it.value()).toUtf8();
            if (value.isEmpty()) { report.skipped.append(it.key()); continue; }
        }
        if (it.key() == "lang") {
            value = GameLanguage::codeFor(it.value(), releaseVersion).toUtf8();
            report.languageManaged = true;
        }
        if (it.key() == "ao") {
            const bool old = existing.contains("ao") ? existing.value("ao") != "true" && existing.value("ao") != "false" : version < 11903;
            if (old) value = it.value() == "true" ? "2" : "0";
        }
        if (it.key() == "graphicsMode") {
            if (version >= 12111) { key = "graphicsPreset"; value = quoted(QStringList{ "fast", "fancy", "fabulous" }.at(it.value().toInt())); }
            else if (version < 11600) { key = "fancyGraphics"; value = it.value() == "0" ? "false" : "true"; }
        }
        if (it.key() == "renderClouds" && version < 10800) { key = "clouds"; value = it.value() == "false" ? "false" : "true"; }
        else if (it.key() == "mainHand" || it.key() == "renderClouds") {
            // Respect an existing string codec when possible.
            if (existing.value(key).startsWith('"') || (!existing.contains(key) && version >= 11903)) value = quoted(it.value());
        }
        if (option.kind == Kind::Packs) {
            QJsonArray available;
            const auto names = QJsonDocument::fromJson(value).array();
            for (const auto& entry : names) {
                const auto pack = QDir(gameRoot).filePath("resourcepacks/" + entry.toString());
                const QFileInfo packInfo(pack);
                if (packInfo.exists() && !packInfo.isSymLink()) available.append((version >= 11300 ? QStringLiteral("file/") : QString()) + entry.toString());
                else report.skipped.append("resourcePacks/" + entry.toString());
            }
            // Missing common packs must not silently disable a modpack's own packs.
            if (!names.isEmpty() && available.isEmpty()) continue;
            value = QJsonDocument(available).toJson(QJsonDocument::Compact);
        }
        changes.insert(key, value);
    }
    if (changes.isEmpty()) return report;
    if (!info.exists() && clientDataVersion > 0) changes.insert("version", QByteArray::number(clientDataVersion));
    QList<QByteArray> lines;
    QSet<QByteArray> replaced;
    for (const auto& line : body.split('\n')) {
        const auto key = line.first(qMax(qsizetype(0), line.indexOf(':')));
        if (changes.contains(key)) {
            if (!replaced.contains(key)) lines.append(key + ':' + changes.value(key) + (crlf ? "\r" : ""));
            replaced.insert(key);
        } else lines.append(line);
    }
    for (auto it = changes.cbegin(); it != changes.cend(); ++it) {
        if (replaced.contains(it.key())) continue;
        const auto index = !lines.isEmpty() && lines.last().isEmpty() ? lines.size() - 1 : lines.size();
        lines.insert(index, it.key() + ':' + it.value() + (crlf ? "\r" : ""));
    }
    auto updated = bom + lines.join('\n');
    if (updated == original) return report;
    if (!QDir().mkpath(gameRoot)) return std::unexpected(QStringLiteral("Cannot create the instance game directory"));
    if (info.exists()) {
        const auto backup = path + ".lumen-before-common.bak";
        const QFileInfo backupInfo(backup);
        if (backupInfo.isSymLink() || (backupInfo.exists() && !backupInfo.isFile()))
            return std::unexpected(QStringLiteral("Unsafe Minecraft settings backup path; file was left unchanged"));
        if (!backupInfo.exists() && !QFile::copy(path, backup))
            return std::unexpected(QStringLiteral("Cannot back up options.txt; file was left unchanged"));
        // Do not replace a concurrently modified options.txt.
        if (!input.open(QIODevice::ReadOnly) || input.read(4 * 1024 * 1024 + 1) != original)
            return std::unexpected(QStringLiteral("options.txt changed during preparation; try again"));
        input.close();
    }
    else if (QFileInfo::exists(path) || QFileInfo(path).isSymLink()) {
        return std::unexpected(QStringLiteral("options.txt appeared during preparation; try again"));
    }
    QSaveFile output(path);
    if (!output.open(QIODevice::WriteOnly) || output.write(updated) != updated.size() || !output.commit())
        return std::unexpected(QStringLiteral("Could not save common Minecraft settings: ") + output.errorString());
    report.changed = true;
    return report;
}

}
