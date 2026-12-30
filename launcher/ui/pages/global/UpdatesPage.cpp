// SPDX-License-Identifier: GPL-3.0-only
#include "UpdatesPage.h"

#include <QCheckBox>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>
#include "BuildConfig.h"
#include "settings/SettingsObject.h"
#include "updates/Client.h"

UpdatesPage::UpdatesPage(SettingsObject* settings, LumenUpdates::Client* client, bool installed, QWidget* parent)
    : QWidget(parent), m_settings(settings), m_client(client), m_installed(installed)
{
    setObjectName("lumenUpdatesPage");
    auto* layout = new QVBoxLayout(this);
    m_source = new QLabel(this);
    m_source->setTextFormat(Qt::PlainText);
    m_source->setWordWrap(true);
    layout->addWidget(m_source);
    m_automatic = new QCheckBox(this);
    m_automatic->setObjectName("lumenAutomaticUpdates");
    m_automatic->setChecked(settings->get("LumenCheckUpdates").toBool());
    layout->addWidget(m_automatic);
    m_policy = new QLabel(this);
    m_policy->setTextFormat(Qt::PlainText);
    m_policy->setWordWrap(true);
    layout->addWidget(m_policy);
    m_status = new QLabel(this);
    m_status->setObjectName("lumenUpdateStatus");
    m_status->setTextFormat(Qt::PlainText);
    m_status->setWordWrap(true);
    m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_status);
    m_notes = new QPlainTextEdit(this);
    m_notes->setObjectName("lumenReleaseNotes");
    m_notes->setReadOnly(true);
    m_notes->setMaximumHeight(160);
    layout->addWidget(m_notes);
    m_progress = new QProgressBar(this);
    m_progress->setRange(0, 100);
    layout->addWidget(m_progress);
    auto* buttons = new QHBoxLayout;
    m_check = new QPushButton(this);
    m_check->setObjectName("lumenCheckUpdates");
    m_download = new QPushButton(this);
    m_download->setObjectName("lumenDownloadUpdate");
    m_install = new QPushButton(this);
    m_install->setObjectName("lumenInstallUpdate");
    m_cancel = new QPushButton(this);
    m_releases = new QPushButton(this);
    for (auto* button : { m_check, m_download, m_install, m_cancel, m_releases }) {
        button->setAutoDefault(false);
        buttons->addWidget(button);
    }
    buttons->addStretch();
    layout->addLayout(buttons);
    layout->addStretch();
    connect(m_check, &QPushButton::clicked, client, &LumenUpdates::Client::check);
    connect(m_download, &QPushButton::clicked, client, &LumenUpdates::Client::download);
    connect(m_cancel, &QPushButton::clicked, client, &LumenUpdates::Client::cancel);
    connect(m_install, &QPushButton::clicked, this, &UpdatesPage::installRequested);
    connect(m_releases, &QPushButton::clicked, this, [] { QDesktopServices::openUrl(LumenUpdates::releasesPage()); });
    connect(client, &LumenUpdates::Client::changed, this, &UpdatesPage::refresh);
    retranslate();
}

bool UpdatesPage::apply()
{
    m_settings->set("LumenCheckUpdates", m_automatic->isChecked());
    return true;
}
void UpdatesPage::retranslate()
{
    m_source->setText(tr("Lumen %1 · Updates: WebKosha/Lumen").arg(BuildConfig.printableVersionString()));
    m_automatic->setText(tr("Automatically check for stable updates"));
    m_policy->setText(m_installed
        ? tr("Checks once a day. Downloads and installation require your confirmation. Accounts and worlds are kept.")
        : tr("Checks once a day. This portable copy is not replaced automatically. Download portable updates from Releases."));
    m_check->setText(tr("Check now"));
    m_download->setText(tr("Download update"));
    m_install->setText(tr("Install update"));
    m_cancel->setText(tr("Cancel"));
    m_releases->setText(tr("Releases"));
    refresh();
}
void UpdatesPage::refresh()
{
    using State = LumenUpdates::Client::State;
    m_status->setText(m_client->message().isEmpty() ? tr("Updates have not been checked yet.") : m_client->message());
    m_check->setEnabled(!m_client->busy());
    m_cancel->setVisible(m_client->busy());
    m_download->setVisible(m_installed && m_client->release().has_value() &&
                           m_client->state() != State::Ready && m_client->state() != State::Checking);
    m_download->setEnabled(!m_client->busy());
    m_install->setVisible(m_installed && m_client->state() == State::Ready);
    m_notes->setVisible(m_client->release() && !m_client->release()->notes.isEmpty());
    const auto notes = m_client->release() ? m_client->release()->notes : QString();
    if (m_notes->toPlainText() != notes) m_notes->setPlainText(notes);
    m_progress->setVisible(m_client->state() == State::Downloading);
    m_progress->setValue(m_client->progress());
}
