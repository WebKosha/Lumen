// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QWidget>

class SettingsObject;
class QCheckBox;
class QLabel;
class QPushButton;
class QPlainTextEdit;
class QProgressBar;
namespace LumenUpdates { class Client; }

class UpdatesPage final : public QWidget {
    Q_OBJECT
public:
    UpdatesPage(SettingsObject* settings, LumenUpdates::Client* client, bool installed, QWidget* parent = nullptr);
    bool apply();
    void retranslate();
signals:
    void installRequested();
private:
    void refresh();
    SettingsObject* m_settings;
    LumenUpdates::Client* m_client;
    bool m_installed;
    QCheckBox* m_automatic;
    QLabel* m_source;
    QLabel* m_status;
    QLabel* m_policy;
    QPlainTextEdit* m_notes;
    QProgressBar* m_progress;
    QPushButton* m_check;
    QPushButton* m_download;
    QPushButton* m_install;
    QPushButton* m_cancel;
    QPushButton* m_releases;
};
