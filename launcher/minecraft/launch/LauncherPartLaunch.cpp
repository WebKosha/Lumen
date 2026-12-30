// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2022 Sefa Eyeoglu <contact@scrumplex.net>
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
 *
 * This file incorporates work covered by the following copyright and
 * permission notice:
 *
 *      Copyright 2013-2021 MultiMC Contributors
 *
 *      Licensed under the Apache License, Version 2.0 (the "License");
 *      you may not use this file except in compliance with the License.
 *      You may obtain a copy of the License at
 *
 *          http://www.apache.org/licenses/LICENSE-2.0
 *
 *      Unless required by applicable law or agreed to in writing, software
 *      distributed under the License is distributed on an "AS IS" BASIS,
 *      WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *      See the License for the specific language governing permissions and
 *      limitations under the License.
 */

#include "LauncherPartLaunch.h"
#include "minecraft/skins/LocalSkin.h"
#include "minecraft/skins/SkinLoaderArchive.h"
#include "minecraft/PackProfile.h"
#include "Version.h"

#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>

#include "Application.h"
#include "FileSystem.h"
#include "HardwareInfo.h"
#include "launch/LaunchTask.h"
#include "minecraft/MinecraftInstance.h"

#if defined(Q_OS_LINUX) && defined(ENABLE_GAMEMODE)
#include "gamemode_client.h"
#endif

LauncherPartLaunch::LauncherPartLaunch(LaunchTask* parent)
    : LaunchStep(parent)
    , m_process(parent->instance()->getJavaVersion().defaultsToUtf8() ? QStringConverter::Utf8 : QStringConverter::System)
{
    if (parent->instance()->settings()->get("CloseAfterLaunch").toBool()) {
        static const QRegularExpression s_settingUser(".*Setting user.+", QRegularExpression::CaseInsensitiveOption);
        std::shared_ptr<QMetaObject::Connection> connection{ new QMetaObject::Connection };
        *connection =
            connect(&m_process, &LoggedProcess::log, this, [connection](const QStringList& lines, [[maybe_unused]] MessageLevel level) {
                qDebug() << lines;
                if (lines.filter(s_settingUser).length() != 0) {
                    APPLICATION->closeAllWindows();
                    disconnect(*connection);
                }
            });
    }

    connect(&m_process, &LoggedProcess::log, this, &LauncherPartLaunch::logLines);
    connect(&m_process, &LoggedProcess::log, this, [this](const QStringList& lines, MessageLevel level) {
        if (!m_watchHeap || (level != MessageLevel::StdOut && level != MessageLevel::StdErr)) return;
        for (const auto& line : lines) m_startupHeap.observe(line);
    });
    connect(&m_process, &LoggedProcess::stateChanged, this, &LauncherPartLaunch::on_state);
}

void LauncherPartLaunch::executeTask()
{
    QString jarPath = APPLICATION->getJarPath("NewLaunch.jar");
    if (jarPath.isEmpty()) {
        const char* reason = QT_TR_NOOP("Launcher library could not be found. Please check your installation.");
        emit logLine(tr(reason), MessageLevel::Fatal);
        emitFailed(tr(reason));
        return;
    }

    auto* instance = m_parent->instance();

    QString legacyJarPath;
    if (instance->getLauncher() == "legacy" || instance->shouldApplyOnlineFixes()) {
        legacyJarPath = APPLICATION->getJarPath("NewLaunchLegacy.jar");
        if (legacyJarPath.isEmpty()) {
            const char* reason = QT_TR_NOOP("Legacy launcher library could not be found. Please check your installation.");
            emit logLine(tr(reason), MessageLevel::Fatal);
            emitFailed(tr(reason));
            return;
        }
    }

    m_launchScript = instance->createLaunchScript(m_session, m_targetToJoin);
    QStringList args = instance->javaArguments(m_session);
    if(instance->settings()->get("LocalSkinsEnabled").toBool() && m_session && !m_session->wants_ely_patch && !m_session->wants_authlib_injector){
        auto* components=instance->getPackProfile();
        const auto version=components->getComponentVersion("net.minecraft");
        QString loader;
        if(!components->getComponentVersion("net.neoforged").isEmpty())loader="neoforge";
        else if(!components->getComponentVersion("net.minecraftforge").isEmpty())loader="forge";
        else if(!components->getComponentVersion("net.fabricmc.fabric-loader").isEmpty())loader=Version(version)<Version("1.14")?"legacy-fabric":"fabric";
        const bool publish=m_session->account_type=="offline";
        const auto directory=QDir(APPLICATION->dataRoot()).filePath("local-skins/"+LocalSkin::profileKey(m_session->uuid));
        const auto snapshot=LocalSkin::prepare(directory,instance->gameRoot(),publish);
        const auto archive=SkinLoaderArchive::open(QDir(APPLICATION->root()).filePath("skin-loaders.zip"));
        if(snapshot&&archive){
            const auto skinArgs=archive->prepare(version,loader,QDir(APPLICATION->dataRoot()).filePath("cache/skin-loaders"),instance->gameRoot(),m_session->uuid,publish);
            if(skinArgs)args.append(*skinArgs);
            else emit logLine(tr("Local skins were skipped: %1").arg(skinArgs.error()),MessageLevel::Warning);
        }else emit logLine(tr("Local skins were skipped: %1").arg(snapshot?(archive?QString():archive.error()):snapshot.error()),MessageLevel::Warning);
    }
    QString allArgs = args.join(" ");
    emit logLine("Java arguments:\n  " + m_parent->censorPrivateInfo(allArgs) + "\n", MessageLevel::Launcher);

    auto javaPath = FS::ResolveExecutable(instance->settings()->get("JavaPath").toString());

    auto classPath = instance->getClassPath();
    classPath.prepend(jarPath);

    if (!legacyJarPath.isEmpty()) {
        classPath.prepend(legacyJarPath);
    }

    auto natPath = instance->getNativePath();
#ifdef Q_OS_WIN
    natPath = FS::getPathNameInLocal8bit(natPath);
#endif
    args << "-Djava.library.path=" + natPath;

    args << "-cp";
#ifdef Q_OS_WIN
    QStringList processed;
    for (auto& item : classPath) {
        processed << FS::getPathNameInLocal8bit(item);
    }
    args << processed.join(';');
#else
    args << classPath.join(':');
#endif
    args << "org.prismlauncher.EntryPoint";

    launchProcess(javaPath, std::move(args));
}

void LauncherPartLaunch::launchProcess(const QString& javaPath, QStringList args)
{
    auto* instance = m_parent->instance();
    m_process.setProcessEnvironment(instance->createLaunchEnvironment());
    m_process.setDetachable(true);

    QString wrapperCommandStr = instance->getWrapperCommand().trimmed();
    if (!wrapperCommandStr.isEmpty()) {
        auto wrapperArgs = m_parent->substituteVariables(wrapperCommandStr);
        auto wrapperCommand = wrapperArgs.takeFirst();
        auto realWrapperCommand = QStandardPaths::findExecutable(wrapperCommand);
        if (realWrapperCommand.isEmpty()) {
            const char* reason = QT_TR_NOOP("The wrapper command \"%1\" couldn't be found.");
            emit logLine(QString(reason).arg(wrapperCommand), MessageLevel::Fatal);
            emitFailed(tr(reason).arg(wrapperCommand));
            return;
        }
        emit logLine("Wrapper command is:\n" + wrapperCommandStr + "\n\n", MessageLevel::Launcher);
        args.prepend(javaPath);
        m_process.setProgram(wrapperCommand);
        m_process.setArguments(wrapperArgs + args);
    } else {
        auto* settings = instance->settings();
        m_watchHeap = settings->get("AutomaticMemory").toBool() && settings->get("JavaArchitecture").toString() == "64" &&
                      settings->get("Profiler").toString().isEmpty();
        m_process.setProgram(javaPath);
        m_process.setArguments(args);
    }
    startJava();
}

void LauncherPartLaunch::startJava()
{
    m_process.start();

#if defined(Q_OS_LINUX) && defined(ENABLE_GAMEMODE)
    auto* instance = m_parent->instance();
    if (instance->settings()->get("EnableFeralGamemode").toBool() && APPLICATION->capabilities() & Application::SupportsGameMode) {
        auto pid = m_process.processId();
        if (pid != 0) {
            gamemode_request_start_for(static_cast<pid_t>(pid));
        }
    }
#endif
}

bool LauncherPartLaunch::retryWithMoreMemory()
{
    auto* instance = m_parent->instance();
    if (!m_watchHeap || m_aborted || !m_startupTime.isValid() || !m_startupHeap.exhausted() ||
        !instance->settings()->get("AutomaticMemory").toBool()) return false;

    const int previous = instance->memoryLimits().maximum;
    auto args = m_process.arguments();
    const auto index = args.lastIndexOf(QString("-Xmx%1m").arg(previous));
    if (index < 0) return false;
    // The JVM cannot increase -Xmx after startup. Only restart a failed Java
    // process, once it has released its memory. Do not rerun hooks or downloads.
    const auto next = m_startupHeap.nextMaximum(previous, HardwareInfo::totalRamMiB(), HardwareInfo::availableRamMiB(), m_startupTime.elapsed());
    if (!next) {
        emit logLine(tr("Java ran out of heap space. Automatic retries stopped. Close other applications or check the memory limit."),
                     MessageLevel::Warning);
        return false;
    }
    instance->raiseLaunchHeap(next);
    args[index] = QString("-Xmx%1m").arg(next);
    m_parent->setPid(-1);
    emit logLine(tr("Java ran out of heap space at startup. Retrying with %1 MiB instead of %2 MiB.").arg(next).arg(previous),
                 MessageLevel::Warning);
    QTimer::singleShot(0, this, [this, args] {
        if (m_aborted) {
            on_state(LoggedProcess::Aborted);
            return;
        }
        m_process.setArguments(args);
        m_process.setProcessEnvironment(m_parent->instance()->createLaunchEnvironment());
        startJava();
    });
    return true;
}

void LauncherPartLaunch::on_state(LoggedProcess::State state)
{
    const bool failed = state == LoggedProcess::Crashed || (state == LoggedProcess::Finished && m_process.exitCode() != 0);
    if (failed && retryWithMoreMemory()) return;
    switch (state) {
        case LoggedProcess::FailedToStart: {
            if (m_startupHeap.retried()) m_parent->instance()->setMinecraftRunning(false);
            //: Error message displayed if instace can't start
            const char* reason = QT_TR_NOOP("Could not launch Minecraft: %1");
            emit logLine(QString(reason).arg(m_process.errorString()), MessageLevel::Fatal);
            emitFailed(tr(reason).arg(m_process.errorString()));
            return;
        }
        case LoggedProcess::Aborted:
        case LoggedProcess::Crashed: {
            m_parent->setPid(-1);
            m_parent->instance()->setMinecraftRunning(false);
            emitFailed(tr("Game crashed."));
            return;
        }
        case LoggedProcess::Finished: {
            auto* instance = m_parent->instance();
            if (instance->settings()->get("CloseAfterLaunch").toBool()) {
                APPLICATION->showMainWindow();
            }

            m_parent->setPid(-1);
            m_parent->instance()->setMinecraftRunning(false);
            // if the exit code wasn't 0, report this as a crash
            auto exitCode = m_process.exitCode();
            if (exitCode != 0) {
                emitFailed(tr("Game crashed."));
                return;
            }
            if (m_startupHeap.retried() && !m_aborted && !m_startupHeap.exhausted()) instance->rememberLaunchHeap();
            // FIXME: make this work again
            //  m_postlaunchprocess.processEnvironment().insert("INST_EXITCODE", QString(exitCode));
            //  run post-exit
            emitSucceeded();
            break;
        }
        case LoggedProcess::Running:
            emit logLine(QString("Minecraft process ID: %1\n\n").arg(m_process.processId()), MessageLevel::Launcher);
            m_parent->setPid(m_process.processId());
            // send the launch script to the launcher part
            m_process.write(m_launchScript.toUtf8());

            mayProceed = true;
            if (m_startupHeap.retried()) proceed();
            else emit readyForLaunch();
            break;
        default:
            break;
    }
}

void LauncherPartLaunch::setWorkingDirectory(const QString& wd)
{
    m_process.setWorkingDirectory(wd);
}

void LauncherPartLaunch::proceed()
{
    if (mayProceed) {
        if (!m_startupTime.isValid()) {
            m_startupTime.start();
            m_parent->instance()->setMinecraftRunning(true);
        }
        QString launchString("launch\n");
        m_process.write(launchString.toUtf8());
        mayProceed = false;
    }
}

bool LauncherPartLaunch::abort()
{
    m_aborted = true;
    if (mayProceed) {
        mayProceed = false;
        QString launchString("abort\n");
        m_process.write(launchString.toUtf8());
    } else {
        auto state = m_process.state();
        if (state == LoggedProcess::Running || state == LoggedProcess::Starting) {
            m_process.kill();
        }
    }
    return true;
}
