// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QColor>
#include <QObject>

class QWidget;

// The main window retains native move/resize/Snap, with explicit Lumen colors.
// Auxiliary captions and outlines are application-drawn, independent of the
// Windows theme/accent. No global Windows settings are read or changed.
class WindowTheme final : public QObject {
   public:
    explicit WindowTheme(QObject* parent = nullptr);
    void setColors(const QColor& background, const QColor& foreground, const QColor& border);
    bool applyTo(QWidget* window) const;

   protected:
    bool eventFilter(QObject* object, QEvent* event) override;

   private:
    QColor m_background{ "#000000" };
    QColor m_foreground{ "#f5f5f5" };
    QColor m_border{ "#292929" };
};
