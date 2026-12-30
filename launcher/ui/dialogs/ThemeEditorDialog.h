// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "LivePreviewDialog.h"
#include <QMap>
#include <QPointer>
#include "ui/themes/LumenTheme.h"
#include "ui/themes/ThemePreviewSession.h"

class QDialogButtonBox;
class QFontComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;

class ThemeEditorDialog final : public LivePreviewDialog {
    Q_OBJECT
   public:
    ThemeEditorDialog(LumenThemeData definition, QString themesDirectory, QString editingId = {}, QWidget* parent = nullptr,
                      ThemeManager* manager = nullptr);
    ~ThemeEditorDialog() override;
    void done(int result) override;
    QString savedThemeId() const { return m_savedId; }

   private:
    Result<LumenThemeData> readControls() const;
    void loadControls(const LumenThemeData& definition);
    void updatePreview();
    void saveTheme(bool copy);
    QString m_directory;
    QString m_editingId;
    QString m_savedId;
    QLineEdit* m_name;
    QFontComboBox* m_font;
    QSpinBox* m_size;
    QSpinBox* m_radius;
    QSpinBox* m_spacing;
    QMap<QString, QLineEdit*> m_colors;
    QLabel* m_error;
    QDialogButtonBox* m_buttons;
    ThemePreviewSession m_session;
};
