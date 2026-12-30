// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "LivePreviewDialog.h"
#include "ui/themes/Wallpaper.h"

class SettingsObject;
class BackgroundSettingsWidget;

class BackgroundEditorDialog final : public LivePreviewDialog {
    Q_OBJECT
public:
    BackgroundEditorDialog(SettingsObject* settings, const WallpaperConfig& initial, QWidget* parent = nullptr);
    WallpaperConfig config() const;
    void requestPreview();
signals:
    void previewRequested(const WallpaperConfig& config);
private:
    BackgroundSettingsWidget* m_controls;
};
