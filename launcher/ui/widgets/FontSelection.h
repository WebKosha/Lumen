// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QString>
#include <functional>

class QFontComboBox;
class QWidget;

namespace FontSelection {
// Wrap an existing font field without changing its currentFontChanged contract.
QWidget* wrap(QFontComboBox* combo, const QString& directory, std::function<void(const QString&)> showError, QWidget* parent);
}
