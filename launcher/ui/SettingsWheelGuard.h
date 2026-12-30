// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QObject>

// Scroll the page, not the value under the pointer. Dropdown lists, keyboard
// navigation, typed values, arrow buttons and dragged sliders remain unchanged.
class SettingsWheelGuard final : public QObject {
public:
    explicit SettingsWheelGuard(QObject* parent = nullptr) : QObject(parent) {}
protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
};
