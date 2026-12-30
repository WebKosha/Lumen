// SPDX-License-Identifier: GPL-3.0-only
#include "MCPApprovalDialog.h"

#include <QDialogButtonBox>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>
#include <QApplication>
#include <QTimer>

bool MCP::ApprovalRequest::hasCompletePreview() const
{
    if (settingKey(capability).isEmpty() || agent.trimmed().isEmpty() || agent.size() > 256 || version.size() > 256)
        return false;
    if ((capability == Capability::CreateVersions || capability == Capability::ManageMods) && version.trimmed().isEmpty())
        return false;
    qsizetype size = agent.size() + version.size();
    if (capability == Capability::ReadLogs) {
        if (logFiles.isEmpty() || !changes.isEmpty() || logFiles.size() > 256)
            return false;
        for (const auto& file : logFiles) {
            if (file.trimmed().isEmpty())
                return false;
            size += file.size();
            if (size > 64 * 1024)
                return false;
        }
        return true;
    }
    if (changes.isEmpty() || !logFiles.isEmpty() || changes.size() > 256)
        return false;
    for (const auto& change : changes) {
        if (change.target.trimmed().isEmpty())
            return false;
        size += change.target.size() + change.before.size() + change.after.size();
        if (size > 64 * 1024)
            return false;
    }
    return true;
}

MCPApprovalDialog::MCPApprovalDialog(const MCP::ApprovalRequest& request, QWidget* parent) : QDialog(parent)
{
    setObjectName("mcpApprovalDialog");
    setWindowTitle(tr("MCP operation approval"));
    resize(600, 430);
    auto* layout = new QVBoxLayout(this);
    auto* summary = new QLabel(tr("Agent: %1\nOperation: %2").arg(request.agent, MCP::capabilityName(request.capability)), this);
    summary->setTextFormat(Qt::PlainText);
    summary->setWordWrap(true);
    layout->addWidget(summary);
    const bool complete = request.hasCompletePreview();
    auto* explanation = new QLabel(complete
        ? tr("Review this operation before allowing it. Nothing has been changed or read yet.")
        : tr("The operation preview is incomplete or too large. This request cannot be approved."), this);
    explanation->setWordWrap(true);
    layout->addWidget(explanation);
    auto* preview = new QPlainTextEdit(this);
    preview->setObjectName("mcpOperationPreview");
    preview->setReadOnly(true);
    QStringList lines;
    if (complete) {
        if (!request.version.isEmpty())
            lines << tr("Version: %1").arg(request.version) << QString();
        if (request.capability == MCP::Capability::ReadLogs) {
            lines << tr("Log files requested for reading:");
            lines << request.logFiles;
        } else {
            for (const auto& change : request.changes)
                lines << tr("Target: %1").arg(change.target) << tr("Before: %1").arg(change.before)
                      << tr("After: %1").arg(change.after) << QString();
        }
    }
    preview->setPlainText(lines.join('\n'));
    layout->addWidget(preview, 1);
    auto* buttons = new QDialogButtonBox(this);
    auto* reject = buttons->addButton(tr("Reject"), QDialogButtonBox::RejectRole);
    reject->setObjectName("mcpRejectRequest");
    reject->setDefault(true);
    auto* approve = buttons->addButton(tr("Allow this operation"), QDialogButtonBox::AcceptRole);
    approve->setObjectName("mcpApproveRequest");
    approve->setAutoDefault(false);
    approve->setEnabled(complete);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

bool requestMCPPermission(SettingsObject* settings, const MCP::ApprovalRequest& request, QWidget* parent,
    const std::function<bool()>& requestStillValid)
{
    if (!request.hasCompletePreview())
        return false;
    const auto valid=[&] { return (!requestStillValid || requestStillValid()) &&
        MCP::AccessPolicy::read(settings).decide(request.capability)!=MCP::Decision::Denied; };
    if (!valid()) return false;
    const auto decision = MCP::AccessPolicy::read(settings).decide(request.capability);
    if (decision == MCP::Decision::Denied)
        return false;
    if (decision == MCP::Decision::Allowed)
        return true;
    if (QApplication::activeModalWidget()) return false;
    MCPApprovalDialog dialog(request, parent);
    QTimer check,deadline;
    check.start(100);
    deadline.setSingleShot(true);
    deadline.start(120000);
    QObject::connect(&check,&QTimer::timeout,&dialog,[&] { if (!valid()) dialog.reject(); });
    QObject::connect(&deadline,&QTimer::timeout,&dialog,&QDialog::reject);
    if (dialog.exec() != QDialog::Accepted)
        return false;
    // A previous approval is not reusable, nor may it revive a disabled server.
    return valid();
}
