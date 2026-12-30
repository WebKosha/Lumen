// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2022 Sefa Eyeoglu <contact@scrumplex.net>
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

#include "ElybyLoginDialog.h"
#include "Application.h"

#include "ui_ElybyLoginDialog.h"

#include "DesktopServices.h"
#include "minecraft/auth/AuthFlow.h"
#include "settings/SettingsObject.h"

#include <QApplication>
#include <QClipboard>
#include <QPixmap>
#include <QUrl>
#include <QtWidgets/QPushButton>

ElybyLoginDialog::ElybyLoginDialog(QWidget* parent) : QDialog(parent), ui(new Ui::ElybyLoginDialog)
{
    ui->setupUi(this);

    connect(ui->loginButton, &QPushButton::clicked, this, [this] {
        if (m_url.isValid()) {
            if (!DesktopServices::openUrl(m_url)) {
                ui->status2->setText(tr("Could not open the browser. Please try again."));
                ui->stackedWidget2->setCurrentIndex(0);
            }
        }
    });

    ui->buttonBox->button(QDialogButtonBox::Cancel)->setText(tr("Cancel"));
    connect(this, &QDialog::rejected, this, [this] {
        if (m_authflow_task && m_authflow_task->isRunning()) {
            disconnect(m_authflow_task.get(), &Task::aborted, this, &ElybyLoginDialog::reject);
            m_authflow_task->abort();
        }
    });
}

int ElybyLoginDialog::exec()
{
    // Setup the login task and start it
    m_account = MinecraftAccount::createBlankElyby();
    m_authflow_task = m_account->login(false);
    connect(m_authflow_task.get(), &Task::failed, this, &ElybyLoginDialog::onTaskFailed);
    connect(m_authflow_task.get(), &Task::succeeded, this, &QDialog::accept);
    connect(m_authflow_task.get(), &Task::aborted, this, &ElybyLoginDialog::reject);
    connect(m_authflow_task.get(), &Task::status, this, &ElybyLoginDialog::onAuthFlowStatus);
    connect(m_authflow_task.get(), &AuthFlow::authorizeWithBrowser, this, &ElybyLoginDialog::authorizeWithBrowser);

    QMetaObject::invokeMethod(m_authflow_task.get(), &Task::start, Qt::QueuedConnection);

    return QDialog::exec();
}

ElybyLoginDialog::~ElybyLoginDialog()
{
    delete ui;
}

void ElybyLoginDialog::onTaskFailed(QString reason)
{
    // Set message
    m_authflow_task->disconnect();
    ui->stackedWidget2->setCurrentIndex(0);
    ui->status2->setTextFormat(Qt::PlainText);
    ui->status2->setText(reason);
    ui->loadingLabel2->setText(tr("Sign-in failed"));
}

void ElybyLoginDialog::authorizeWithBrowser(const QUrl& url)
{
    ui->stackedWidget2->setCurrentIndex(1);
    ui->loginButton->setToolTip("https://account.ely.by");
    m_url = url;
}

void ElybyLoginDialog::onAuthFlowStatus(QString status)
{
    ui->stackedWidget2->setCurrentIndex(0);
    ui->status2->setText(status);
}

// Public interface
MinecraftAccountPtr ElybyLoginDialog::newAccount(QWidget* parent)
{
    ElybyLoginDialog dlg(parent);
    if (dlg.exec() == QDialog::Accepted) {
        return dlg.m_account;
    }
    return nullptr;
}
