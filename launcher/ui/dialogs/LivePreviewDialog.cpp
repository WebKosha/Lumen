// SPDX-License-Identifier: GPL-3.0-only
#include "LivePreviewDialog.h"

#include <QEvent>
#include <QScreen>

LivePreviewDialog::LivePreviewDialog(QWidget* parent) : QDialog(parent)
{
    setWindowModality(Qt::NonModal);
}

void LivePreviewDialog::showAlongside(QWidget* mainWindow, QDialog* settingsWindow)
{
    m_mainWindow = mainWindow;
    m_settingsWindow = settingsWindow;
    m_resumeSettings = settingsWindow && settingsWindow->isVisible();
    if (m_settingsWindow) {
        connect(m_settingsWindow, &QDialog::finished, this, [this] {
            m_resumeSettings = false;
            if (isVisible()) reject();
        });
        m_settingsWindow->hide();
    }
    if (m_mainWindow) {
        m_mainWindow->installEventFilter(this);
        m_mainWindow->setWindowState(m_mainWindow->windowState() & ~Qt::WindowMinimized);
        m_mainWindow->show();
        const auto available = m_mainWindow->screen()->availableGeometry();
        resize(qMin(width(), available.width()), qMin(height(), available.height() - 32));
        const auto main = m_mainWindow->frameGeometry();
        int x = main.right() + 12;
        if (x + width() > available.right() + 1) {
            x = main.left() - width() - 12;
            if (x < available.left()) x = available.right() - width() - 12;
        }
        move(qBound(available.left(), x, qMax(available.left(), available.right() - width() + 1)),
             qBound(available.top(), main.top(), qMax(available.top(), available.bottom() - height() + 1)));
    }
    show();
    raise();
    activateWindow();
}

void LivePreviewDialog::done(int result)
{
    QDialog::done(result);
    if (m_resumeSettings && m_settingsWindow) {
        m_resumeSettings = false;
        m_settingsWindow->show();
        m_settingsWindow->raise();
        m_settingsWindow->activateWindow();
    }
}

bool LivePreviewDialog::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_mainWindow && event->type() == QEvent::Close) {
        m_resumeSettings = false;
        reject();
        if (m_settingsWindow) m_settingsWindow->reject();
    }
    return QDialog::eventFilter(watched, event);
}
