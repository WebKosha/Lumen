// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QWidget>
#include "ui/themes/Wallpaper.h"

class QComboBox;
class QCheckBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class QGroupBox;
class QFormLayout;
class QPushButton;
class SettingsObject;
class WallpaperPreview;

class BackgroundSettingsWidget final : public QWidget {
    Q_OBJECT
   public:
    explicit BackgroundSettingsWidget(SettingsObject* settings, QWidget* parent = nullptr);
    Result<> applySettings();
    void retranslateUi();
    WallpaperConfig config() const { return readControls(); }
    void setAutoTheme(bool enabled);
    void setConfig(const WallpaperConfig& config);

   signals:
    void configurationChanged(const WallpaperConfig& config);

   protected:
    void changeEvent(QEvent* event) override;

   private:
    WallpaperConfig readControls() const;
    void updatePreview();
    SettingsObject* m_settings;
    QComboBox* m_mode;
    QLineEdit* m_image;
    QLineEdit* m_color;
    QComboBox* m_fit;
    QSpinBox* m_opacity;
    QSpinBox* m_dim;
    QCheckBox* m_autoTheme;
    QLabel* m_error;
    WallpaperPreview* m_preview;
    QGroupBox* m_box;
    QFormLayout* m_form;
    QLabel* m_hint;
    QLabel* m_dimLabel;
    QPushButton* m_browse;
    QPushButton* m_picker;
};
