// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2026 Octol1ttle <l1ttleofficial@outlook.com>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, version 3.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "EnsureAvailableMemory.h"

#include "HardwareInfo.h"
#include "ui/dialogs/CustomMessageBox.h"

EnsureAvailableMemory::EnsureAvailableMemory(LaunchTask* parent, MinecraftInstance* instance) : LaunchStep(parent), m_instance(instance) {}

void EnsureAvailableMemory::executeTask()
{
    // Pre-launch commands can populate the argument cache before Java selection
    // or mod installation has completed. Take a fresh snapshot after both.
    const auto memory = m_instance->memoryLimits(true);
    const bool automatic = m_instance->settings()->get("AutomaticMemory").toBool();
    if (automatic) {
        emit logLine(tr("Automatic memory: initial %1 MiB, limit %2 MiB, estimated need %3 MiB.")
                         .arg(memory.minimum).arg(memory.maximum).arg(memory.recommended), MessageLevel::Launcher);
    }
#ifdef Q_OS_MACOS
    QString text;
    switch (MacOSHardwareInfo::memoryPressureLevel()) {
        case MacOSHardwareInfo::MemoryPressureLevel::Normal:
            emitSucceeded();
            return;
        case MacOSHardwareInfo::MemoryPressureLevel::Warning:
            text =
                tr("The system is under increased memory pressure.\n"
                   "This may lead to lag or slowdowns.\n"
                   "If possible, close other applications before continuing.\n\n"
                   "Launch anyway?");
            break;
        case MacOSHardwareInfo::MemoryPressureLevel::Critical:
            text =
                tr("Your system is under critical memory pressure.\n"
                   "This may lead to severe slowdowns, crashes or system instability.\n"
                   "It is recommended to close other applications or restart your system.\n\n"
                   "Launch anyway?");
            break;
    }

    bool shouldAbort = false;

    if (m_instance->settings()->get("LowMemWarning").toBool()) {
        auto* dialog = CustomMessageBox::selectable(nullptr, tr("High memory pressure"), text, QMessageBox::Icon::Warning,
                                                    QMessageBox::StandardButton::Yes | QMessageBox::StandardButton::No,
                                                    QMessageBox::StandardButton::No);

        shouldAbort = dialog->exec() == QMessageBox::No;
        dialog->deleteLater();
    }

    const auto message = tr("The system is under high memory pressure");
    if (shouldAbort) {
        emit logLine(message, MessageLevel::Fatal);
        emitFailed(message);
        return;
    }

    emit logLine(message, MessageLevel::Warning);
    emitSucceeded();
#else
    const uint64_t available = HardwareInfo::availableRamMiB();
    if (available == 0) {
        // could not read
        emitSucceeded();
        return;
    }

    const uint64_t max = memory.maximum;
    // Half the system RAM is a growth ceiling. A light instance need not have
    // that much free at launch. Compare its estimated demand instead.
    const bool low = automatic ? (memory.maximum < memory.recommended || available < uint64_t(memory.recommended) + 512)
                               : (static_cast<double>(max) * 0.7 > static_cast<double>(available));
    if (low) {
        bool shouldAbort = false;

        if (m_instance->settings()->get("LowMemWarning").toBool()) {
            const auto details = automatic
                ? tr("This instance may need %1 MiB. Java limit: %2 MiB. Free RAM: %3 MiB.\n\nClose other applications or check your Java settings. Launch anyway?")
                      .arg(memory.recommended).arg(max).arg(available)
                : tr("There might not be enough free RAM to launch this instance with the current memory settings.\n\n"
                    "Maximum allocated: %1 MiB\nFree: %2 MiB (out of %3 MiB total)\n\n"
                   "Launch anyway? This may cause slowdowns in the game and your system.")
                    .arg(max)
                    .arg(available)
                    .arg(HardwareInfo::totalRamMiB());
            auto* dialog = CustomMessageBox::selectable(
                nullptr, tr("Low free memory"), details,
                QMessageBox::Icon::Warning, QMessageBox::StandardButton::Yes | QMessageBox::StandardButton::No,
                QMessageBox::StandardButton::No);

            shouldAbort = dialog->exec() == QMessageBox::No;
            dialog->deleteLater();
        }

        const auto message = tr("Not enough RAM available to launch this instance");
        if (shouldAbort) {
            emit logLine(message, MessageLevel::Fatal);
            emitFailed(message);
            return;
        }

        emit logLine(message, MessageLevel::Warning);
    }

    emitSucceeded();
#endif
}
