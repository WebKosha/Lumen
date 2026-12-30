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

#pragma once

#include <QStringList>
#include <cstdint>

#include "JavaVersion.h"

namespace JavaPerformance {
    enum class GarbageCollectorPreset : std::uint8_t {
        None,
        G1GC,
        Shenandoah,
        ZGC,
        Automatic
    };

    inline QString presetToString(const GarbageCollectorPreset preset)
    {
        switch (preset) {
            case GarbageCollectorPreset::Automatic:
                return QStringLiteral("Automatic");
            case GarbageCollectorPreset::None:
                return QStringLiteral("None");
            case GarbageCollectorPreset::G1GC:
                return QStringLiteral("G1GC");
            case GarbageCollectorPreset::Shenandoah:
                return QStringLiteral("Shenandoah");
            case GarbageCollectorPreset::ZGC:
                return QStringLiteral("ZGC");
        }

        Q_ASSERT_X(false, "JavaPerformance::presetToString", "No preset->string mapping found");
        return {};
    }

    inline GarbageCollectorPreset presetFromString(const QString& presetString)
    {
        if (presetString == "Automatic")
            return GarbageCollectorPreset::Automatic;
        if (presetString == "G1GC") {
            return GarbageCollectorPreset::G1GC;
        }
        if (presetString == "Shenandoah") {
            return GarbageCollectorPreset::Shenandoah;
        }
        if (presetString == "ZGC") {
            return GarbageCollectorPreset::ZGC;
        }

        if (presetString != "None") {
            qWarning() << "Unknown garbage collection preset:" << presetString;
        }
        return GarbageCollectorPreset::None;
    }

    QStringList getBaseOptimizationArgs(const JavaVersion& version, GarbageCollectorPreset preset);
    QStringList getGarbageCollectorArgs(const JavaVersion& version, GarbageCollectorPreset preset);
    QStringList getCompletePerformanceArgs(const JavaVersion& version, bool useOptimized, GarbageCollectorPreset preset, QString* warning = nullptr);

    struct MemoryLimits {
        int minimum = 512;
        int maximum = 2048;
        int recommended = 2048;
        QStringList arguments() const { return { QString("-Xms%1m").arg(minimum), QString("-Xmx%1m").arg(maximum) }; }
    };
    int defaultHeapMiB(std::uint64_t totalMiB);
    MemoryLimits recommendMemory(std::uint64_t totalMiB, std::uint64_t availableMiB, int modCount, bool modernMinecraft, bool is64Bit,
                                 int packMiB = 0);

    // One per launch. Observe only this game's stdout/stderr; a stale crash report
    // must never trigger a restart. The caller must wait for a failed process exit.
    class StartupHeap {
       public:
        void observe(const QString& line);
        int nextMaximum(int currentMiB, std::uint64_t totalMiB, std::uint64_t availableMiB, qint64 elapsedMs);
        bool retried() const { return m_retries > 0; }
        bool exhausted() const { return m_heapError && !m_finished; }

       private:
        int m_retries = 0;
        bool m_heapError = false;
        bool m_finished = false;
    };
    bool hasCustomCollector(const QStringList& arguments);
}
