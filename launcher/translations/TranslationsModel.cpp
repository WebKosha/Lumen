// SPDX-License-Identifier: GPL-3.0-only AND Apache-2.0
// Derived from Prism Launcher / MultiMC's TranslationsModel.
// Copyright 2013-2021 MultiMC Contributors
// Copyright 2022 flowln <flowlnlnln@gmail.com>
// Copyright 2022 Sefa Eyeoglu <contact@scrumplex.net>
// Copyright 2024 TheKodeToad <TheKodeToad@proton.me>
#include "TranslationsModel.h"

#include <QCoreApplication>
#include <QLocale>
#include "Application.h"
#include "CatalogTranslator.h"
#include "LumenTranslator.h"
#include "settings/SettingsObject.h"

struct TranslationsModel::Private {
    SettingsObject* settings = nullptr;
    QStringList languages = CatalogTranslator::supportedLanguages();
    QString selected = "en_US";
    std::unique_ptr<QTranslator> translator;
};

TranslationsModel::TranslationsModel(QObject* parent, SettingsObject* settings)
    : QAbstractListModel(parent), d(std::make_unique<Private>())
{
    d->settings = settings ? settings : APPLICATION->settings();
    const auto stored = d->settings->get("Language").toString();
    selectLanguage(stored.isEmpty() ? QLocale::system().name() : stored);
    if (!stored.isEmpty() && stored != d->selected)
        d->settings->set("Language", d->selected);
}

TranslationsModel::~TranslationsModel()
{
    if (d->translator)
        QCoreApplication::removeTranslator(d->translator.get());
}

QVariant TranslationsModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= d->languages.size())
        return {};
    const auto language = d->languages[index.row()];
    if (role == Qt::UserRole)
        return language;
    if (role == Qt::DisplayRole) {
        if (index.column() == 1)
            return QStringLiteral("100%");
        return language == "ru" ? QStringLiteral("Русский") : language == "uk" ? QStringLiteral("Українська") : QStringLiteral("English");
    }
    if (role == Qt::ToolTipRole)
        return tr("Bundled offline translation. No language downloads are required.");
    return {};
}

QVariant TranslationsModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation == Qt::Horizontal && role == Qt::DisplayRole)
        return section == 0 ? tr("Language") : tr("Completeness");
    return {};
}

int TranslationsModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : int(d->languages.size());
}

int TranslationsModel::columnCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : 2;
}

bool TranslationsModel::selectLanguage(QString key) const
{
    const auto normalized = CatalogTranslator::normalizeLanguage(key);
    if (d->translator && normalized == d->selected)
        return true;
    if (d->translator)
        QCoreApplication::removeTranslator(d->translator.get());
    d->selected = normalized;
    d->translator = std::make_unique<LumenTranslator>(std::make_unique<CatalogTranslator>(normalized));
    const bool installed = QCoreApplication::installTranslator(d->translator.get());
    const bool system = d->settings->get("UseSystemLocale").toBool();
    QLocale::setDefault(system ? QLocale::system() : QLocale(normalized));
    return installed;
}

void TranslationsModel::setUseSystemLocale(bool useSystemLocale) const
{
    d->settings->set("UseSystemLocale", useSystemLocale);
    QLocale::setDefault(useSystemLocale ? QLocale::system() : QLocale(d->selected));
}

QModelIndex TranslationsModel::selectedIndex() const
{
    return index(d->languages.indexOf(d->selected), 0);
}

QString TranslationsModel::selectedLanguage() const
{
    return d->selected;
}

