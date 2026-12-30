// SPDX-License-Identifier: GPL-3.0-only
#include "FontSelection.h"

#include <QFileDialog>
#include <QFontComboBox>
#include <QHBoxLayout>
#include <QStyle>
#include <QToolButton>
#include "ui/themes/CustomFonts.h"

QWidget* FontSelection::wrap(QFontComboBox* combo, const QString& directory,
                             std::function<void(const QString&)> showError, QWidget* parent)
{
    auto* row = new QWidget(parent);
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    combo->setEditable(false);
    combo->setMaxVisibleItems(12);
    combo->setMinimumContentsLength(10);
    combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    // A real button draws the arrow in both dark and custom themes. Do not rely
    // on a theme's optional QComboBox arrow image or leave a second empty gutter.
    combo->setStyleSheet("QFontComboBox { padding-right: 8px; }"
                        "QFontComboBox::drop-down { width: 0px; min-width: 0px; max-width: 0px; border: none; }"
                        "QFontComboBox::down-arrow { image: none; width: 0px; height: 0px; }");
    layout->addWidget(combo, 1);

    auto* arrow = new QToolButton(row);
    arrow->setObjectName(combo->objectName() + "Popup");
    arrow->setArrowType(Qt::DownArrow);
    arrow->setToolTip(QObject::tr("Show available fonts"));
    arrow->setAccessibleName(arrow->toolTip());
    arrow->setMinimumSize(28, 28);
    layout->addWidget(arrow);
    QObject::connect(arrow, &QToolButton::clicked, combo, &QFontComboBox::showPopup);

    auto* importFont = new QToolButton(row);
    importFont->setObjectName(combo->objectName() + "Import");
    importFont->setIcon(QIcon::fromTheme("viewfolder", row->style()->standardIcon(QStyle::SP_DirOpenIcon)));
    importFont->setToolTip(QObject::tr("Import a TTF or OTF font"));
    importFont->setAccessibleName(importFont->toolTip());
    importFont->setMinimumSize(28, 28);
    layout->addWidget(importFont);
    QObject::connect(importFont, &QToolButton::clicked, row, [combo, directory, showError, row] {
        const auto path = QFileDialog::getOpenFileName(row, QObject::tr("Import a font"), {}, QObject::tr("Fonts (*.ttf *.otf)"));
        if (path.isEmpty())
            return;
        const auto imported = CustomFonts::importFile(path, directory);
        if (!imported) {
            showError(imported.error());
            return;
        }
        combo->setCurrentFont(QFont(imported->first()));
    });
    return row;
}
