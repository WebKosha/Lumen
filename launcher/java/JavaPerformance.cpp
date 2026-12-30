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

#include "JavaPerformance.h"

#include <QObject>
#include <algorithm>

QStringList JavaPerformance::getBaseOptimizationArgs(const JavaVersion& version, const GarbageCollectorPreset preset)
{
    QStringList args;
    if (preset == GarbageCollectorPreset::Automatic)
        return args;

    // Mojang default
    // JEPs: https://openjdk.org/jeps/450, https://openjdk.org/jeps/519
    if (version.major() >= 24) {
        if (version.major() == 24) {
            args << "-XX:+UnlockExperimentalVMOptions";
        }
        args << "-XX:+UseCompactObjectHeaders";
    }

    // Mojang default
    // Since Java 8 for G1GC
    // Since Java 18 for ZGC
    if ((version.major() >= 8 && preset != GarbageCollectorPreset::ZGC) || version.major() >= 18) {
        args << "-XX:+UseStringDeduplication";
    }

    // Enables parallel GC reference processing
    // https://bugs.openjdk.org/browse/JDK-8359925
    // Since Java 6
    if (version.major() <= 25) {
        args << "-XX:+ParallelRefProcEnabled";
    }

    // Mojang default
    // Since Java 6 (minimum supported by us is Java 7)
    args << "-XX:+AlwaysPreTouch";

    // Prevents GC from doing writing performance data to filesystem
    // https://www.evanjones.ca/jvm-mmap-pause.html
    // Since Java 6
    args << "-XX:+PerfDisableSharedMem";

    return args;
}

QStringList JavaPerformance::getGarbageCollectorArgs(const JavaVersion& version, const GarbageCollectorPreset preset)
{
    switch (preset) {
        case GarbageCollectorPreset::None:
        case GarbageCollectorPreset::Automatic:
            return {};
        case GarbageCollectorPreset::G1GC: {
            // Mojang defaults
            QStringList args{ "-XX:+UnlockExperimentalVMOptions", "-XX:+UseG1GC",
                              "-XX:G1NewSizePercent=20", "-XX:G1ReservePercent=20",
                              "-XX:MaxGCPauseMillis=50", "-XX:G1HeapRegionSize=32M",
                              // From Aikar's flags
                              "-XX:SurvivorRatio=32", "-XX:MaxTenuringThreshold=1" };
            return args;
        }
        case GarbageCollectorPreset::Shenandoah: {
            QStringList args{ "-XX:+UseShenandoahGC" };
            if (version.major() >= 24) {
                // https://bugs.openjdk.org/browse/JDK-8337511
                // https://openjdk.org/jeps/521
                if (version.major() == 24) {
                    args << "-XX:+UnlockExperimentalVMOptions";
                }
                args << "-XX:ShenandoahGCMode=generational";
            }
            return args;
        }
        case GarbageCollectorPreset::ZGC: {
            // Mojang defaults
            QStringList args{ "-XX:+UseZGC" };
            // Support for generations was added in Java 21 and became default in Java 23
            if (version.major() >= 21 && version.major() < 23) {
                args << "-XX:+ZGenerational";
            }
            // https://docs.oracle.com/en/java/javase/21/gctuning/z-garbage-collector.html
            // Prevent ZGC from returning memory to the OS, as this might have a negative impact on the latency of Java threads.
            args << "-XX:-ZUncommit";
            return args;
        }
    }

    Q_ASSERT_X(false, "JavaPerformance::getGarbageCollectorArgs", "No arguments specified for current garbage collector preset");
    return {};
}

QStringList JavaPerformance::getCompletePerformanceArgs(const JavaVersion& version, const bool useOptimized, GarbageCollectorPreset preset,
                                                        QString* warning)
{
    // JVM ergonomics are vendor-aware; guessing Shenandoah/ZGC availability from
    // only the major version can prevent otherwise valid Java builds from starting.
    // In automatic mode use those defaults, a small initial heap, and a hardware
    // budget instead of forcing server flags or eagerly committing the whole heap.
    if (preset == GarbageCollectorPreset::Automatic)
        return {};
    GarbageCollectorPreset maximumSupported;
    if (version.major() >= 17) {
        maximumSupported = GarbageCollectorPreset::ZGC;
    } else if (version.major() >= 11) {
        maximumSupported = GarbageCollectorPreset::Shenandoah;
    } else {
        maximumSupported = GarbageCollectorPreset::G1GC;
    }

    if (preset > maximumSupported) {
        preset = maximumSupported;
        if (warning) {
            *warning = QObject::tr("%1 may be used instead because the Java version is too old").arg(presetToString(maximumSupported));
        }
    }

    if (!useOptimized) {
        return getGarbageCollectorArgs(version, preset);
    }

    auto allArgs = getBaseOptimizationArgs(version, preset) + getGarbageCollectorArgs(version, preset);
    allArgs.removeDuplicates();
    return allArgs;
}

JavaPerformance::MemoryLimits JavaPerformance::recommendMemory(std::uint64_t totalMiB, std::uint64_t availableMiB, int modCount,
                                                              bool modernMinecraft, bool is64Bit)
{
    const int desired = modCount > 500 ? 8192 : modCount > 250 ? 6144 : modCount > 100 ? 4096 : modCount > 0 ? 3072 : modernMinecraft ? 2048 : 1024;
    auto budget = totalMiB == 0 ? std::uint64_t{2048} : std::min(totalMiB / 2, totalMiB > 2048 ? totalMiB - 2048 : std::uint64_t{512});
    if (availableMiB != 0)
        budget = std::min(budget, availableMiB - std::min<std::uint64_t>(availableMiB / 4, 1024));
    if (!is64Bit)
        budget = std::min<std::uint64_t>(budget, 1536);
    const auto maximum = static_cast<int>(std::max<std::uint64_t>(512, std::min<std::uint64_t>(desired, budget) / 256 * 256));
    return { .minimum = std::min(512, maximum), .maximum = maximum, .recommended = desired };
}

bool JavaPerformance::hasCustomCollector(const QStringList& arguments)
{
    return std::any_of(arguments.cbegin(), arguments.cend(), [](const QString& argument) {
        return ((argument.startsWith("-XX:+Use") || argument.startsWith("-XX:-Use")) && argument.endsWith("GC")) ||
               argument.startsWith("-Xgcpolicy:");
    });
}
