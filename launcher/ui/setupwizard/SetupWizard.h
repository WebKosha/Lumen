/* Copyright 2017-2021 MultiMC Contributors
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#pragma once

#include <QDialog>

namespace Ui {
class SetupWizard;
}

class BaseWizardPage;
class QWizard;
class QWizardPage;

// QWizard manages its content in a private child, not a top-level layout.
// A regular dialog shell lets the shared application chrome own the caption
// without depending on Qt's private widgets or covering the wizard's pages.
class SetupWizard : public QDialog {
    Q_OBJECT

   public: /* con/destructors */
    explicit SetupWizard(QWidget* parent = 0);
    virtual ~SetupWizard();

    int addPage(QWizardPage* page);
    void reject() override;
    void changeEvent(QEvent* event) override;
    BaseWizardPage* getBasePage(int id);
    BaseWizardPage* getCurrentBasePage();

   private slots:
    void pageChanged(int id);

   private: /* methods */
    void retranslate();
    QWizard* m_wizard;
};
