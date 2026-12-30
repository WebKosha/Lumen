// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QDialog>
#include <QList>
#include <QStringList>
#include <functional>
#include "mcp/AccessPolicy.h"

class SettingsObject;

namespace MCP {
struct ProposedChange {
    QString target;
    QString before;
    QString after;
};

struct ApprovalRequest {
    Capability capability = Capability::LauncherSettings;
    QString agent;
    QString version;
    QList<ProposedChange> changes;
    QStringList logFiles;
    bool hasCompletePreview() const;
};
}

// Prepared for the future dispatcher: only shows a plain-text, immutable
// preview. It never reads logs, modifies settings or executes the request.
class MCPApprovalDialog final : public QDialog {
    Q_OBJECT
   public:
    explicit MCPApprovalDialog(const MCP::ApprovalRequest& request, QWidget* parent = nullptr);
};

// Checks the current policy per request and checks it again after confirmation.
// The future transport must still validate paths, redact secrets and execute
// exactly the immutable operation that the user reviewed. No transport is
// implemented or started by this helper.
bool requestMCPPermission(SettingsObject* settings, const MCP::ApprovalRequest& request, QWidget* parent = nullptr,
    const std::function<bool()>& requestStillValid = {});
