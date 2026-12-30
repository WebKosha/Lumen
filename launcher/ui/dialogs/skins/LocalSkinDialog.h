// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QDialog>

class LocalSkinDialog final : public QDialog {
    Q_OBJECT
public:
    explicit LocalSkinDialog(const QString& directory, const QString& playerName, QWidget* parent = nullptr);
};
