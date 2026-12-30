// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QDialog>
#include <functional>
#include "minecraft/GameOptions.h"

class QCheckBox;

class MinecraftOptionsDialog final : public QDialog {
    Q_OBJECT
public:
    explicit MinecraftOptionsDialog(const GameOptions::Profile& profile, QWidget* parent = nullptr);
    GameOptions::Profile profile() const;
private:
    struct Field {
        QString key;
        QCheckBox* common;
        std::function<QString()> read;
    };
    QVector<Field> m_fields;
    QCheckBox* m_enabled;
};
