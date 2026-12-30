// SPDX-License-Identifier: GPL-3.0-only
#include "CustomFonts.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHash>
#include <QSaveFile>
#include <QObject>

namespace {
constexpr qint64 MaxFont=8*1024*1024,MaxTotal=32*1024*1024;
QHash<QByteArray,int> registered;
Result<QByteArray> read(const QString& path)
{
    const QFileInfo info(path);
    if(info.isSymLink()||info.isJunction()||!info.isFile()||info.size()>MaxFont)
        return std::unexpected(QObject::tr("Choose a TTF or OTF font up to 8 MiB."));
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly))return std::unexpected(file.errorString());
    const auto bytes=file.read(MaxFont+1);
    if(bytes.size()>MaxFont||(!bytes.startsWith(QByteArray::fromHex("00010000"))&&!bytes.startsWith("OTTO")))
        return std::unexpected(QObject::tr("Choose a TTF or OTF font up to 8 MiB."));
    return bytes;
}
Result<QStringList> add(const QByteArray& bytes)
{
    const auto hash=QCryptographicHash::hash(bytes,QCryptographicHash::Sha256);
    if(registered.contains(hash))return QFontDatabase::applicationFontFamilies(registered.value(hash));
    if(registered.size()>=64)return std::unexpected(QObject::tr("The custom font limit has been reached (64)."));
    const int id=QFontDatabase::addApplicationFontFromData(bytes);
    if(id<0)return std::unexpected(QObject::tr("This file could not be loaded as a font."));
    const auto families=QFontDatabase::applicationFontFamilies(id);
    if(families.isEmpty()){QFontDatabase::removeApplicationFont(id);return std::unexpected(QObject::tr("This file could not be loaded as a font."));}
    registered.insert(hash,id);return families;
}
}
Result<QStringList> CustomFonts::importFile(const QString& source,const QString& directory)
{
    TRY_INTO(auto bytes,read(source));
    for(QFileInfo info(QFileInfo(directory).absoluteFilePath());;info=QFileInfo(info.dir().absolutePath())){
        if(info.isSymLink()||info.isJunction())return std::unexpected(QObject::tr("Linked font directories are not supported."));
        if(info.absoluteFilePath()==info.dir().absolutePath())break;
    }
    QDir root(directory);qint64 total=0;
    const auto files=root.entryInfoList({"*.ttf","*.otf"},QDir::Files);
    for(const auto& file:files)total+=file.size();
    const auto filename=QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex())+(bytes.startsWith("OTTO")?".otf":".ttf");
    const auto target=root.filePath(filename);
    if((files.size()>=64||total+bytes.size()>MaxTotal)&&!QFileInfo::exists(target))
        return std::unexpected(QObject::tr("The custom font limit has been reached (64)."));
    if(QFileInfo(target).isSymLink()||QFileInfo(target).isJunction())return std::unexpected(QObject::tr("Linked font directories are not supported."));
    TRY_INTO(auto families,add(bytes));
    if(!QDir().mkpath(directory))return std::unexpected(QObject::tr("Could not save the custom font."));
    QSaveFile output(target);
    if(!output.open(QIODevice::WriteOnly)||output.write(bytes)!=bytes.size()||!output.commit())return std::unexpected(output.errorString());
    return families;
}
void CustomFonts::load(const QString& directory)
{
    for(QFileInfo info(QFileInfo(directory).absoluteFilePath());;info=QFileInfo(info.dir().absolutePath())){
        if(info.isSymLink()||info.isJunction())return;
        if(info.absoluteFilePath()==info.dir().absolutePath())break;
    }
    int count=0;qint64 total=0;
    for(const auto& file:QDir(directory).entryInfoList({"*.ttf","*.otf"},QDir::Files)){
        if(++count>64||(total+=file.size())>MaxTotal)break;
        const auto bytes=read(file.absoluteFilePath());if(bytes)(void)add(*bytes);
    }
}
