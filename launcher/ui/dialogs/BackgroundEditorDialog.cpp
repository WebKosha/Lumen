// SPDX-License-Identifier: GPL-3.0-only
#include "BackgroundEditorDialog.h"

#include <QDialogButtonBox>
#include <QApplication>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>
#include "ui/SettingsWheelGuard.h"
#include "ui/widgets/BackgroundSettingsWidget.h"

BackgroundEditorDialog::BackgroundEditorDialog(SettingsObject* settings, const WallpaperConfig& initial, QWidget* parent)
    : LivePreviewDialog(parent)
{
    setObjectName("backgroundEditor");
    setWindowTitle(tr("Background editor"));
    resize(480, 720);
    setMinimumSize(390, 400);
    auto* layout = new QVBoxLayout(this);
    auto* hint = new QLabel(tr("Changes appear live in the main Lumen window. Save to keep them; Cancel restores the previous background and colors."), this);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    auto* scroll = new QScrollArea(this);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    m_controls = new BackgroundSettingsWidget(settings, scroll);
    m_controls->setConfig(initial);
    scroll->setWidget(m_controls);
    layout->addWidget(scroll, 1);
    auto* error = new QLabel(this);
    error->setObjectName("backgroundEditorError");
    error->setWordWrap(true);
    error->setTextFormat(Qt::PlainText);
    layout->addWidget(error);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Save)->setObjectName("saveBackground");
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, this, [this, error] {
        const auto result = m_controls->applySettings();
        error->setText(result ? QString() : result.error());
        if (result) accept();
    });
    connect(m_controls, &BackgroundSettingsWidget::configurationChanged, this, &BackgroundEditorDialog::previewRequested);
    qApp->installEventFilter(new SettingsWheelGuard(this));
}

WallpaperConfig BackgroundEditorDialog::config() const { return m_controls->config(); }
void BackgroundEditorDialog::requestPreview() { emit previewRequested(config()); }
