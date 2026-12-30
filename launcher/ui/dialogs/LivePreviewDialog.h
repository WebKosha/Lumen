// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QDialog>
#include <QPointer>

// The actual main window is the preview. Keep the settings transaction alive,
// hide it temporarily, then return to exactly the same unsaved form.
class LivePreviewDialog : public QDialog {
    Q_OBJECT
public:
    explicit LivePreviewDialog(QWidget* parent = nullptr);
    void showAlongside(QWidget* mainWindow, QDialog* settingsWindow = nullptr);
    void done(int result) override;
protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
private:
    QPointer<QWidget> m_mainWindow;
    QPointer<QDialog> m_settingsWindow;
    bool m_resumeSettings = false;
};
