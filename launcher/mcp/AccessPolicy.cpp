// SPDX-License-Identifier: GPL-3.0-only
#include "AccessPolicy.h"

#include <QCoreApplication>
#include "settings/SettingsObject.h"

QString MCP::settingKey(Capability capability)
{
    switch (capability) {
        case Capability::LauncherSettings: return "McpPermissionLauncherSettings";
        case Capability::LauncherTheme: return "McpPermissionLauncherTheme";
        case Capability::CreateVersions: return "McpPermissionCreateVersions";
        case Capability::ManageMods: return "McpPermissionManageMods";
        case Capability::ReadLogs: return "McpPermissionReadLogs";
    }
    return {};
}

QString MCP::capabilityName(Capability capability)
{
    switch (capability) {
        case Capability::LauncherSettings: return QCoreApplication::translate("MCP", "Change launcher settings");
        case Capability::LauncherTheme: return QCoreApplication::translate("MCP", "Change launcher theme");
        case Capability::CreateVersions: return QCoreApplication::translate("MCP", "Create versions");
        case Capability::ManageMods: return QCoreApplication::translate("MCP", "Manage mods in installed versions");
        case Capability::ReadLogs: return QCoreApplication::translate("MCP", "Read logs");
    }
    return QCoreApplication::translate("MCP", "Unknown operation");
}

QString MCP::permissionId(Permission permission)
{
    switch (permission) {
        case Permission::Confirm: return "confirm";
        case Permission::Allow: return "allow";
        default: return "deny";
    }
}

MCP::Permission MCP::parsePermission(const QString& id)
{
    if (id == "confirm") return Permission::Confirm;
    if (id == "allow") return Permission::Allow;
    return Permission::Deny;
}

QVariantMap MCP::AccessPolicy::defaults()
{
    QVariantMap result{ { "McpServerEnabled", false }, { "McpServerPort", 39570 } };
    for (const auto capability : capabilities)
        result.insert(settingKey(capability), "deny");
    return result;
}

void MCP::registerSettings(SettingsObject* settings)
{
    if (!settings)
        return;
    const auto defaults = AccessPolicy::defaults();
    for (auto it = defaults.cbegin(); it != defaults.cend(); ++it)
        settings->getOrRegisterSetting(it.key(), it.value());
}

MCP::AccessPolicy MCP::AccessPolicy::read(SettingsObject* settings)
{
    AccessPolicy policy;
    if (!settings)
        return policy;
    // The INI backend may return a string. A typo must not enable a server.
    const auto enabled = settings->get("McpServerEnabled").toString();
    policy.serverEnabled = enabled == "true" || enabled == "1";
    for (const auto capability : capabilities)
        policy.permissions.insert(capability, parsePermission(settings->get(settingKey(capability)).toString()));
    return policy;
}

void MCP::AccessPolicy::write(SettingsObject* settings) const
{
    if (!settings)
        return;
    settings->set("McpServerEnabled", serverEnabled);
    for (const auto capability : capabilities)
        settings->set(settingKey(capability), permissionId(permission(capability)));
}

MCP::Permission MCP::AccessPolicy::permission(Capability capability) const
{
    if (settingKey(capability).isEmpty())
        return Permission::Deny;
    const auto value = permissions.value(capability, Permission::Deny);
    return parsePermission(permissionId(value));
}

MCP::Decision MCP::AccessPolicy::decide(Capability capability) const
{
    if (!serverEnabled)
        return Decision::Denied;
    switch (permission(capability)) {
        case Permission::Allow: return Decision::Allowed;
        case Permission::Confirm: return Decision::NeedsConfirmation;
        default: return Decision::Denied;
    }
}
