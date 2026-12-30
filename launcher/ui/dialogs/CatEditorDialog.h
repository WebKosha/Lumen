// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "LivePreviewDialog.h"
#include "ui/themes/CatPainter.h"

class CatHandles;
class QLabel;
class QSlider;
class QSpinBox;
class QDoubleSpinBox;

class CatEditorDialog final : public LivePreviewDialog {
    Q_OBJECT
   public:
    CatEditorDialog(const CatPlacement& initial, const QSize& frame, QWidget* viewport, bool alreadyVisible, QWidget* parent);
    ~CatEditorDialog() override;
    CatPlacement placement() const { return m_placement; }
    void done(int result) override;

   signals:
    void placementChanged(const CatPlacement& placement);

   private:
    friend class CatHandles;
    void setPlacement(const CatPlacement& placement);
    void updateControls();

    CatPlacement m_placement;
    QSize m_frame;
    QPointer<CatHandles> m_handles;
    QLabel* m_dimensions;
    QSlider* m_scale;
    QSpinBox* m_percent;
    QDoubleSpinBox* m_x;
    QDoubleSpinBox* m_y;
};
