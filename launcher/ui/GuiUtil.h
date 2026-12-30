#pragma once

#include <QFileInfo>
#include <QWidget>
#include <optional>

#include "Result.h"

class QDialog;

namespace GuiUtil {
// Unlike QDialog::exec(), temporarily hiding settings for the nonmodal theme
// editor must not destroy them or discard the user's other unsaved form values.
int execDialogUntilFinished(QDialog& dialog);
QString fetchFlameKey(QWidget* parentWidget = nullptr);
Result<std::optional<QString>> uploadPaste(const QString& name, const QFileInfo& filePath, QWidget* parentWidget);
Result<std::optional<QString>> uploadPaste(const QString& name, const QString& data, QWidget* parentWidget);
void setClipboardText(QString text);
QStringList browseForFiles(const QString& context,
                           const QString& caption,
                           const QString& filter,
                           const QString& defaultPath,
                           QWidget* parentWidget);
QString browseForFile(const QString& context,
                      const QString& caption,
                      const QString& filter,
                      const QString& defaultPath,
                      QWidget* parentWidget);
}  // namespace GuiUtil
