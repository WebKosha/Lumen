// SPDX-License-Identifier: GPL-3.0-only
#include "LocalSkin.h"
#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QRegularExpression>
#include <QSaveFile>

namespace LocalSkin {
namespace {
Result<> safePath(const QString& path)
{
    for (QFileInfo info(QDir::cleanPath(QFileInfo(path).absoluteFilePath())); ; info = QFileInfo(info.dir().absolutePath())) {
        if (info.isSymLink() || info.isJunction()) return std::unexpected(QStringLiteral("Linked skin paths are not supported"));
        if (info.absoluteFilePath() == info.dir().absolutePath()) break;
    }
    return {};
}
Result<> write(const QString& path, const QByteArray& bytes)
{
    TRY(safePath(path));
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) return std::unexpected(QStringLiteral("Cannot create the local skin directory"));
    QSaveFile output(path);
    if (!output.open(QIODevice::WriteOnly) || output.write(bytes) != bytes.size() || !output.commit())
        return std::unexpected(output.errorString());
    return {};
}
}

QString profileKey(const QString& id)
{
    auto normalized=id.toLower();normalized.remove('-');normalized.remove('{');normalized.remove('}');
    return QString::fromLatin1(QCryptographicHash::hash(normalized.toUtf8(), QCryptographicHash::Sha256).toHex());
}

Result<QImage> decode(const QByteArray& bytes)
{
    if (bytes.size() > MaxPngBytes || !bytes.startsWith(QByteArray::fromHex("89504e470d0a1a0a")))
        return std::unexpected(QStringLiteral("Choose a PNG skin up to 64 KiB (64×64 or 64×32 pixels)"));
    QBuffer buffer;
    buffer.setData(bytes); buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer, "png");
    const auto size = reader.size();
    if (size != QSize(64, 64) && size != QSize(64, 32))
        return std::unexpected(QStringLiteral("A skin must be exactly 64×64 or 64×32 pixels"));
    auto source = reader.read().convertToFormat(QImage::Format_ARGB32);
    if (source.isNull()) return std::unexpected(QStringLiteral("Cannot decode the PNG skin"));
    QImage image(64, 64, QImage::Format_ARGB32); image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.drawImage(0, 0, source);
    if (size.height() == 32) {
        // Legacy skins mirror the right limbs onto the modern left-limb atlas.
        // Coordinates follow SkinModel.cpp's existing GPL implementation.
        const int faces[][6] = {
            {4,16,16,32,4,4},{8,16,16,32,4,4},{0,20,24,32,4,12},{4,20,16,32,4,12},
            {8,20,8,32,4,12},{12,20,16,32,4,12},{44,16,-8,32,4,4},{48,16,-8,32,4,4},
            {40,20,0,32,4,12},{44,20,-8,32,4,12},{48,20,-16,32,4,12},{52,20,-8,32,4,12}
        };
        for (const auto& f : faces) painter.drawImage(f[0]+f[2], f[1]+f[3], source.copy(f[0],f[1],f[4],f[5]).mirrored(true,false));
        bool opaqueHat = true;
        for (int y=0;y<16;++y) for (int x=32;x<64;++x) opaqueHat &= qAlpha(source.pixel(x,y)) == 255;
        if (opaqueHat) painter.fillRect(32,0,32,16,Qt::transparent);
    }
    painter.end();
    // Minecraft does not allow holes through the base body. Preserve alpha on
    // the outer layer; erasing the base resets it to opaque rather than a hole.
    for (const auto& r : { QRect(0,0,32,16), QRect(0,16,64,16), QRect(16,48,32,16) })
        for (int y=r.top();y<=r.bottom();++y) for (int x=r.left();x<=r.right();++x)
            image.setPixel(x,y,image.pixel(x,y) | 0xff000000u);
    return image;
}

Result<QImage> importPng(const QString& path)
{
    TRY(safePath(path));
    QFile input(path);
    if (!input.open(QIODevice::ReadOnly)) return std::unexpected(input.errorString());
    return decode(input.read(MaxPngBytes+1));
}

QImage blank()
{
    QImage image(64,64,QImage::Format_ARGB32); image.fill(Qt::transparent);
    for (const auto& r : { QRect(0,0,32,16), QRect(0,16,64,16), QRect(16,48,32,16) })
        for (int y=r.top();y<=r.bottom();++y) for (int x=r.left();x<=r.right();++x) image.setPixelColor(x,y,QColor("#b4b4b4"));
    return image;
}

Result<Skin> read(const QString& directory)
{
    const auto path = QDir(directory).filePath("current.json");
    TRY(safePath(path));
    if (!QFileInfo::exists(path)) return Skin{ blank(), false, false };
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return std::unexpected(file.errorString());
    const auto bytes = file.read(4097);
    const auto json = QJsonDocument::fromJson(bytes).object();
    if (bytes.size()>4096 || json.value("schema")!=QJsonValue(1) || !json.value("enabled").isBool())
        return std::unexpected(QStringLiteral("Invalid local skin manifest"));
    if (!json.value("enabled").toBool()) return Skin{ blank(), false, false };
    const auto model = json.value("model").toString();
    const auto hash = json.value("sha256").toString();
    static const QRegularExpression digest("\\A[0-9a-f]{64}\\z");
    if ((model!="classic" && model!="slim") || !digest.match(hash).hasMatch() || json.value("image").toString()!=hash+".png")
        return std::unexpected(QStringLiteral("Invalid local skin manifest"));
    const auto imagePath = QDir(directory).filePath(hash+".png");
    TRY(safePath(imagePath));
    QFile png(imagePath);
    if (!png.open(QIODevice::ReadOnly)) return std::unexpected(png.errorString());
    const auto contents = png.read(MaxPngBytes+1);
    if (QCryptographicHash::hash(contents,QCryptographicHash::Sha256).toHex()!=hash.toLatin1())
        return std::unexpected(QStringLiteral("Local skin checksum mismatch"));
    TRY_INTO(auto image, decode(contents));
    return Skin{ image, model=="slim", true };
}

Result<> save(const QString& directory, const Skin& skin)
{
    QJsonObject json{ {"schema",1}, {"enabled",skin.enabled} };
    if (skin.enabled) {
        if (skin.image.size()!=QSize(64,64)) return std::unexpected(QStringLiteral("Invalid skin dimensions"));
        QByteArray bytes; QBuffer buffer(&bytes); buffer.open(QIODevice::WriteOnly);
        if (!skin.image.save(&buffer,"PNG")) return std::unexpected(QStringLiteral("Cannot encode the skin"));
        TRY_INTO(auto canonical,decode(bytes));
        bytes.clear(); buffer.seek(0);
        if (!canonical.save(&buffer,"PNG") || bytes.size()>MaxPngBytes) return std::unexpected(QStringLiteral("Cannot encode the skin"));
        const auto hash = QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex());
        TRY(write(QDir(directory).filePath(hash+".png"),bytes));
        json.insert("model",skin.slim?"slim":"classic"); json.insert("image",hash+".png"); json.insert("sha256",hash);
    }
    return write(QDir(directory).filePath("current.json"),QJsonDocument(json).toJson(QJsonDocument::Compact));
}

Result<> prepare(const QString& directory, const QString& gameRoot, bool enabled)
{
    Skin skin{blank(),false,false};
    if (enabled) { TRY_INTO(auto stored, read(directory)); skin=stored; }
    return save(QDir(gameRoot).filePath("config/lumen-skins"),skin);
}
}
