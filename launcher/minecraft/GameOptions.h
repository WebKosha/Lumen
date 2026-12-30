// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QMap>
#include <QStringList>
#include <QVector>
#include "Result.h"

class SettingsObject;

// A sparse, typed template, never a shared options.txt or a copy of another
// version's file. Only options the user explicitly selects are managed.
namespace GameOptions {
enum class Kind { Boolean, Integer, Decimal, Choice, Key, Language, Packs, Fov };
struct Choice { QString value; const char* label; };
struct Option {
    QString key;
    const char* label;
    QString section;
    Kind kind;
    QString initial;
    double minimum = 0;
    double maximum = 1;
    int since = 10702;
    QVector<Choice> choices;
};
struct Section { QString id; const char* title; };
const QVector<Section>& sections();
const QVector<Option>& catalog();
const Option* find(const QString& key);
Result<> validateValue(const Option& option, const QString& value);

struct Profile {
    bool enabled = true;
    QMap<QString, QString> values;
    Result<> validate() const;
    QString encode() const;
    static Result<Profile> decode(const QString& json);
    static Result<Profile> read(SettingsObject* settings);
    void write(SettingsObject* settings) const;
};

struct Applied {
    bool changed = false;
    bool languageManaged = false;
    QStringList skipped;
};
// releaseVersion is the actual net.minecraft component, not a pack/loader name.
// Unknown snapshot formats are skipped conservatively. Errors never prevent launch.
Result<Applied> apply(const Profile& profile, const QString& gameRoot, const QString& releaseVersion, int clientDataVersion = 0);
// Reads only the small version.json entry from an already installed game JAR.
// Does not extract, execute, download or modify the archive.
int dataVersionFromJar(const QString& jarPath);
}
