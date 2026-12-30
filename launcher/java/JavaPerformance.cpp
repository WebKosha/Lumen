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
#include <limits>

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

int JavaPerformance::defaultHeapMiB(std::uint64_t totalMiB)
{
    if (!totalMiB) return 2048;
    return static_cast<int>(std::clamp<std::uint64_t>(totalMiB / 2, 1, std::numeric_limits<int>::max()));
}

namespace {
// -Xmx is a ceiling, not an allocation. Keep the default stable when other apps
// are open, but only raise it if there is actual headroom for native allocations.
int growthLimit(std::uint64_t totalMiB, std::uint64_t availableMiB)
{
    if (!totalMiB || availableMiB <= 1024) return 0;
    const auto reserve = std::max<std::uint64_t>(totalMiB / 4, 2048);
    if (totalMiB <= reserve) return 0;
    return static_cast<int>(std::min<std::uint64_t>({ totalMiB - reserve, availableMiB - 1024, std::numeric_limits<int>::max() }));
}
}  // namespace

JavaPerformance::MemoryLimits JavaPerformance::recommendMemory(std::uint64_t totalMiB, std::uint64_t availableMiB, int modCount,
                                                              bool modernMinecraft, bool is64Bit, int packMiB)
{
    const int estimate = modCount > 500 ? 8192 : modCount > 250 ? 6144 : modCount > 100 ? 4096 : modCount > 0 ? 3072 : modernMinecraft ? 2048 : 1024;
    const int desired = std::max(estimate, packMiB);
    int maximum = std::max(defaultHeapMiB(totalMiB), std::min(desired, growthLimit(totalMiB, availableMiB)));
    if (!is64Bit) maximum = std::min(maximum, 1536);
    return { .minimum = std::min(512, maximum), .maximum = maximum, .recommended = desired };
}

void JavaPerformance::StartupHeap::observe(const QString& line)
{
    if (m_finished) return;
    // Do not rejoin a world or server after a gameplay crash. Different versions
    // log different startup milestones, so also enforce a time limit at exit.
    if (line.contains("textures/atlas/gui.png-atlas") || line.contains("Starting integrated minecraft server") ||
        line.contains("Connecting to ") || line.contains("[CHAT]") || line.contains("Joining world") ||
        line.contains("Could not reserve enough space") || line.contains("Native memory allocation") ||
        line.contains("insufficient memory for the Java Runtime Environment") || line.contains("os::commit_memory")) {
        m_finished = true;
        return;
    }
    if (!line.contains("java.lang.OutOfMemoryError:")) return;
    if (line.contains("java.lang.OutOfMemoryError: Java heap space") || line.contains("java.lang.OutOfMemoryError: GC overhead limit exceeded"))
        m_heapError = true;
    else
        m_finished = true;  // Metaspace, direct buffers, thread creation, oversized arrays, etc.
}

int JavaPerformance::StartupHeap::nextMaximum(int currentMiB, std::uint64_t totalMiB, std::uint64_t availableMiB, qint64 elapsedMs)
{
    if (!exhausted() || m_retries >= 2 || elapsedMs < 0 || elapsedMs > 10 * 60 * 1000 || currentMiB <= 0) return 0;
    const int limit = growthLimit(totalMiB, availableMiB);
    if (limit - currentMiB < 256) return 0;
    // Try a 25% increase first. A second confirmed failure can use the remaining
    // budget. Never repeat the same value or retry without a fresh heap error.
    const int step = std::max(512, currentMiB / 4);
    const int next = m_retries == 0 ? currentMiB + std::min(step, limit - currentMiB) : limit;
    ++m_retries;
    m_heapError = false;
    return next;
}

bool JavaPerformance::hasCustomCollector(const QStringList& arguments)
{
    return std::any_of(arguments.cbegin(), arguments.cend(), [](const QString& argument) {
        return ((argument.startsWith("-XX:+Use") || argument.startsWith("-XX:-Use")) && argument.endsWith("GC")) ||
               argument.startsWith("-Xgcpolicy:");
    });
}
