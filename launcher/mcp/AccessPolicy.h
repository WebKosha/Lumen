// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QMap>
#include <QString>
#include <QVariantMap>
#include <array>

class SettingsObject;

namespace MCP {
enum class Capability { LauncherSettings, LauncherTheme, CreateVersions, ManageMods, ReadLogs };
enum class Permission { Deny, Confirm, Allow };
enum class Decision { Denied, NeedsConfirmation, Allowed };

inline constexpr std::array capabilities{ Capability::LauncherSettings, Capability::LauncherTheme,
    Capability::CreateVersions, Capability::ManageMods, Capability::ReadLogs };

QString settingKey(Capability capability);
QString capabilityName(Capability capability);
QString permissionId(Permission permission);
Permission parsePermission(const QString& id);
void registerSettings(SettingsObject* settings);

// Stored preferences, not a transport or a running MCP server. Unknown values
// fail closed. Every future tool request must be classified and checked anew.
struct AccessPolicy {
    bool serverEnabled = false;
    QMap<Capability, Permission> permissions;
    static QVariantMap defaults();
    static AccessPolicy read(SettingsObject* settings);
    void write(SettingsObject* settings) const;
    Permission permission(Capability capability) const;
    Decision decide(Capability capability) const;
};
}
