#include "SetupWizard.h"

#include "JavaWizardPage.h"
#include "LanguageWizardPage.h"

#include <Application.h>
#include <FileSystem.h>
#include "translations/TranslationsModel.h"

#include <BuildConfig.h>
#include <QAbstractButton>
#include <QVBoxLayout>
#include <QWizard>

SetupWizard::SetupWizard(QWidget* parent) : QDialog(parent), m_wizard(new QWizard(this))
{
    setObjectName(QStringLiteral("SetupWizard"));
    resize(620, 660);
    setMinimumSize(300, 400);
    m_wizard->setWindowFlags(Qt::Widget);
    m_wizard->setWizardStyle(QWizard::ClassicStyle);
    m_wizard->setOptions(QWizard::NoCancelButton | QWizard::IndependentPages | QWizard::HaveCustomButton1);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_wizard);

    retranslate();

    connect(m_wizard, &QWizard::currentIdChanged, this, &SetupWizard::pageChanged);
    connect(m_wizard, &QWizard::accepted, this, [this] { QDialog::accept(); });
    connect(m_wizard, &QWizard::rejected, this, [this] { QDialog::reject(); });
}

int SetupWizard::addPage(QWizardPage* page)
{
    return m_wizard->addPage(page);
}

void SetupWizard::reject()
{
    m_wizard->reject();
}

void SetupWizard::retranslate()
{
    m_wizard->setButtonText(QWizard::NextButton, tr("&Next >"));
    m_wizard->setButtonText(QWizard::BackButton, tr("< &Back"));
    m_wizard->setButtonText(QWizard::FinishButton, tr("&Finish"));
    m_wizard->setButtonText(QWizard::CustomButton1, tr("&Refresh"));
    setWindowTitle(tr("%1 Quick Setup").arg(BuildConfig.LAUNCHER_DISPLAYNAME));
}

BaseWizardPage* SetupWizard::getBasePage(int id)
{
    if (id == -1)
        return nullptr;
    auto pagePtr = m_wizard->page(id);
    if (!pagePtr)
        return nullptr;
    return dynamic_cast<BaseWizardPage*>(pagePtr);
}

BaseWizardPage* SetupWizard::getCurrentBasePage()
{
    return getBasePage(m_wizard->currentId());
}

void SetupWizard::pageChanged(int id)
{
    auto basePagePtr = getBasePage(id);
    if (!basePagePtr) {
        return;
    }
    if (basePagePtr->wantsRefreshButton()) {
        m_wizard->setButtonLayout({ QWizard::CustomButton1, QWizard::Stretch, QWizard::BackButton, QWizard::NextButton, QWizard::FinishButton });
        auto customButton = m_wizard->button(QWizard::CustomButton1);
        connect(customButton, &QAbstractButton::clicked, this, [this]() {
            auto basePagePtr = getCurrentBasePage();
            if (basePagePtr) {
                basePagePtr->refresh();
            }
        });
    } else {
        m_wizard->setButtonLayout({ QWizard::Stretch, QWizard::BackButton, QWizard::NextButton, QWizard::FinishButton });
    }
}

void SetupWizard::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange) {
        retranslate();
    }
    QDialog::changeEvent(event);
}

SetupWizard::~SetupWizard() {}
