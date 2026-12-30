// SPDX-License-Identifier: GPL-3.0-only
#include "SettingsWheelGuard.h"
#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QDial>
#include <QSlider>
#include <QTabBar>
#include <QWheelEvent>

bool SettingsWheelGuard::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() != QEvent::Wheel) return false;
    auto* target = qobject_cast<QWidget*>(watched);
    QWidget* control = nullptr;
    for (auto* widget = target; widget; widget = widget->parentWidget()) {
        // An expanded popup is a scrollable list, not a closed selector.
        if (qobject_cast<QAbstractItemView*>(widget)) return false;
        if (qobject_cast<QComboBox*>(widget) || qobject_cast<QAbstractSpinBox*>(widget) ||
            qobject_cast<QSlider*>(widget) || qobject_cast<QDial*>(widget) || qobject_cast<QTabBar*>(widget)) {
            control = widget;
            break;
        }
    }
    if (!control) return false;
    auto* wheel = static_cast<QWheelEvent*>(event);
    for (auto* parent = control->parentWidget(); parent; parent = parent->parentWidget()) {
        if (auto* area = qobject_cast<QAbstractScrollArea*>(parent)) {
            const QPointF local = area->viewport()->mapFromGlobal(wheel->globalPosition().toPoint());
            QWheelEvent forwarded(local, wheel->globalPosition(), wheel->pixelDelta(), wheel->angleDelta(),
                                  wheel->buttons(), wheel->modifiers(), wheel->phase(), wheel->inverted(), wheel->source());
            QCoreApplication::sendEvent(area->viewport(), &forwarded);
            event->accept();
            return true;
        }
    }
    event->ignore();
    return true;
}
