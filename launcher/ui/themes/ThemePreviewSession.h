// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "LumenTheme.h"

class ThemeManager;

// In-memory live-edit transaction. No settings/files are touched. Closing the
// editor (including Escape/X) always rolls back before a saved theme is applied.
class ThemePreviewSession {
   public:
    explicit ThemePreviewSession(ThemeManager* manager = nullptr);
    ~ThemePreviewSession();
    void apply(const LumenThemeData& definition);
    void restore();

   private:
    ThemeManager* m_manager;
    QPalette m_palette;
    QString m_styleSheet;
    bool m_active = false;
};
