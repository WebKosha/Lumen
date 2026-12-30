/// SPDX-License-Identifier: GPL-3.0-only
/*
 *  PrismLaucher - Minecraft Launcher
 *  Copyright (C) 2023 Rachel Powers <508861+Ryex@users.noreply.github.com>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, version 3.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 * This file incorporates work covered by the following copyright and
 * permission notice:
 *
 *      Copyright 2013-2021 MultiMC Contributors
 *
 *      Licensed under the Apache License, Version 2.0 (the "License");
 *      you may not use this file except in compliance with the License.
 *      You may obtain a copy of the License at
 *
 *          http://www.apache.org/licenses/LICENSE-2.0
 *
 *      Unless required by applicable law or agreed to in writing, software
 *      distributed under the License is distributed on an "AS IS" BASIS,
 *      WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *      See the License for the specific language governing permissions and
 *      limitations under the License.
 */

#include "ProgressDialog.h"
#include <QPoint>
#include "ui_ProgressDialog.h"

#include <QDebug>
#include <QKeyEvent>
#include <utility>

#include "tasks/Task.h"


ProgressDialog::ProgressDialog(QWidget* parent) : QDialog(parent), ui(new Ui::ProgressDialog)
{
    ui->setupUi(this);
    ui->globalStatusLabel->setTextFormat(Qt::PlainText);
    ui->globalStatusDetailsLabel->setTextFormat(Qt::PlainText);
    m_refresh.setInterval(80);
    m_refresh.setSingleShot(true);
    connect(&m_refresh, &QTimer::timeout, this, &ProgressDialog::refreshProgress);
    this->setWindowFlags(this->windowFlags() & ~Qt::WindowContextHelpButtonHint);
    setAttribute(Qt::WidgetAttribute::WA_QuitOnClose, true);
    changeProgress(0, 100);
    updateSize(true);
    hideSkipButton();
}

void ProgressDialog::hideSkipButton()
{
    ui->skipButton->setEnabled(false);
    ui->skipButton->setVisible(false);
    updateSize();
}

void ProgressDialog::showSkipButton(const QString& label)
{
    ui->skipButton->setAutoDefault(false);
    ui->skipButton->setDefault(false);
    ui->skipButton->setFocusPolicy(Qt::ClickFocus);
    ui->skipButton->setEnabled(true);
    ui->skipButton->setVisible(true);
    ui->skipButton->setText(label);
    updateSize();
}

void ProgressDialog::on_skipButton_clicked(bool checked)
{
    Q_UNUSED(checked);
    if (m_task && ui->skipButton->isEnabled())  // prevent other triggers from aborting
        m_task->abort();
}

ProgressDialog::~ProgressDialog()
{
    for (auto conn : this->m_taskConnections) {
        disconnect(conn);
    }
    delete ui;
}

void ProgressDialog::updateSize(bool recenterParent)
{
    setMinimumSize(480, 170);
    if (recenterParent && parentWidget())
        move(parentWidget()->geometry().center() - rect().center());
}

int ProgressDialog::execWithTask(Task* task)
{
    for (const auto& connection : std::as_const(m_taskConnections))
        disconnect(connection);
    m_taskConnections.clear();
    this->m_task = task;
    m_overall.reset();
    m_current = 0;
    m_total = 0;

    if (!task) {
        qDebug() << "Programmer error: Progress dialog created with null task.";
        return QDialog::DialogCode::Accepted;
    }

    QDialog::DialogCode result{};
    if (handleImmediateResult(result)) {
        return result;
    }

    // Connect signals.
    this->m_taskConnections.push_back(connect(task, &Task::started, this, &ProgressDialog::onTaskStarted));
    this->m_taskConnections.push_back(connect(task, &Task::failed, this, &ProgressDialog::onTaskFailed));
    this->m_taskConnections.push_back(connect(task, &Task::succeeded, this, &ProgressDialog::onTaskSucceeded));
    this->m_taskConnections.push_back(connect(task, &Task::status, this, &ProgressDialog::changeStatus));
    this->m_taskConnections.push_back(connect(task, &Task::details, this, &ProgressDialog::changeStatus));
    this->m_taskConnections.push_back(connect(task, &Task::stepProgress, this, &ProgressDialog::changeStepProgress));
    this->m_taskConnections.push_back(connect(task, &Task::progress, this, &ProgressDialog::changeProgress));
    this->m_taskConnections.push_back(connect(task, &Task::aborted, this, [this] {
        m_refresh.stop();
        reject();
    }));
    this->m_taskConnections.push_back(connect(task, &Task::abortStatusChanged, ui->skipButton, &QPushButton::setEnabled));
    this->m_taskConnections.push_back(connect(task, &Task::abortButtonTextChanged, ui->skipButton, &QPushButton::setText));

    ui->skipButton->setEnabled(task->canAbort());
    refreshProgress();

    // It's a good idea to start the task after we entered the dialog's event loop :^)
    if (!task->isRunning()) {
        QMetaObject::invokeMethod(task, &Task::start, Qt::QueuedConnection);
    } else {
        changeStatus(task->getStatus());
        changeProgress(task->getProgress(), task->getTotalProgress());
    }

    return QDialog::exec();
}

// TODO: only provide the unique_ptr overloads
int ProgressDialog::execWithTask(std::unique_ptr<Task>&& task)
{
    connect(this, &ProgressDialog::destroyed, task.get(), &Task::deleteLater);
    return execWithTask(task.release());
}
int ProgressDialog::execWithTask(std::unique_ptr<Task>& task)
{
    connect(this, &ProgressDialog::destroyed, task.get(), &Task::deleteLater);
    return execWithTask(task.release());
}

bool ProgressDialog::handleImmediateResult(QDialog::DialogCode& result)
{
    if (m_task->isFinished()) {
        if (m_task->wasSuccessful()) {
            result = QDialog::Accepted;
        } else {
            result = QDialog::Rejected;
        }
        return true;
    }
    return false;
}

Task* ProgressDialog::getTask()
{
    return m_task;
}

void ProgressDialog::onTaskStarted() {}

void ProgressDialog::onTaskFailed([[maybe_unused]] QString failure)
{
    m_refresh.stop();
    reject();
    hide();
}

void ProgressDialog::onTaskSucceeded()
{
    m_refresh.stop();
    ui->globalProgressBar->setRange(0, 1000);
    ui->globalProgressBar->setValue(1000);
    ui->globalPercentageLabel->setText(QStringLiteral("100%"));
    accept();
    hide();
}

void ProgressDialog::changeStatus([[maybe_unused]] const QString& status)
{
    if (!m_refresh.isActive())
        m_refresh.start();
}

void ProgressDialog::refreshProgress()
{
    const auto steps = m_task && m_task->isMultiStep() ? m_task->getStepProgress() : TaskStepProgressList{};
    const int value = m_overall.update(m_current, m_total, steps);
    ui->globalProgressBar->setRange(0, m_total > 0 || value > 0 ? 1000 : 0);
    ui->globalProgressBar->setValue(value);
    ui->globalPercentageLabel->setText(m_total > 0 ? QString::number(value / 10) + '%' : QStringLiteral("…"));
    if (m_task) {
        const auto status = m_task->getStatus();
        const auto description = m_task->getDetails();
        auto details = description;
        for (const auto& step : steps) {
            if (step && step->state == TaskStepState::Running) {
                details = step->status;
                if (!step->details.isEmpty() && details != step->details)
                    details += (details.isEmpty() ? QString() : QStringLiteral(" · ")) + step->details;
                break;
            }
        }
        const auto title = description.isEmpty() ? status : description;
        ui->globalStatusLabel->setText(title.isEmpty() ? tr("Working…") : title);
        ui->globalStatusLabel->setToolTip(status);
        if (details == title)
            details.clear();
        ui->globalStatusDetailsLabel->setText(ui->globalStatusDetailsLabel->fontMetrics().elidedText(
            details, Qt::ElideMiddle, std::max(150, ui->globalStatusDetailsLabel->width())));
        ui->globalStatusDetailsLabel->setToolTip(details);
    }
}

void ProgressDialog::changeStepProgress(const TaskStepProgress&)
{
    changeStatus({});
}

void ProgressDialog::changeProgress(qint64 current, qint64 total)
{
    m_current = current;
    m_total = total;
    changeStatus({});
}

void ProgressDialog::keyPressEvent(QKeyEvent* e)
{
    if (e->key() == Qt::Key_Escape && m_task && m_task->isRunning()) {
        if (ui->skipButton->isVisible() && ui->skipButton->isEnabled())
            on_skipButton_clicked(true);
        e->accept();
        return;
    }
    if (ui->skipButton->isVisible()) {
        if (e->key() == Qt::Key_Escape) {
            on_skipButton_clicked(true);
            return;
        } else if (e->key() == Qt::Key_Tab) {
            ui->skipButton->setFocusPolicy(Qt::StrongFocus);
            ui->skipButton->setFocus();
            ui->skipButton->setAutoDefault(true);
            ui->skipButton->setDefault(true);
            return;
        }
    }
    QDialog::keyPressEvent(e);
}

void ProgressDialog::closeEvent(QCloseEvent* e)
{
    if (m_task && m_task->isRunning()) {
        e->ignore();
    } else {
        QDialog::closeEvent(e);
    }
}
