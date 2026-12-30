// SPDX-License-Identifier: GPL-3.0-only
#include "SyncGameLanguage.h"

#include "Application.h"
#include "FileSystem.h"
#include "launch/LaunchTask.h"
#include "minecraft/GameLanguage.h"
#include "minecraft/GameOptions.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"
#include "translations/TranslationsModel.h"

void SyncGameLanguage::executeTask()
{
    auto* instance = qobject_cast<MinecraftInstance*>(m_parent->instance());
    bool commonLanguage = false;
    if (instance) {
        const auto common = GameOptions::Profile::read(APPLICATION->settings());
        if (!common) emit logLine(common.error(), MessageLevel::Warning);
        else if (common->enabled && !common->values.isEmpty()) {
            const auto* components = instance->getPackProfile();
            int dataVersion = 0;
            if (const auto profile = components->getProfile()) {
                if (const auto jar = profile->getMainJar()) {
                    QStringList jars, native, native32, native64;
                    jar->getApplicableFiles(instance->getPackProfile()->runtimeContext(), jars, native, native32, native64, instance->getLocalLibraryPath());
                    if (!jars.isEmpty()) dataVersion = GameOptions::dataVersionFromJar(jars.first());
                }
            }
            const auto result = GameOptions::apply(*common, instance->gameRoot(), components->getComponentVersion("net.minecraft"), dataVersion);
            if (!result) emit logLine(result.error(), MessageLevel::Warning);
            else {
                commonLanguage = result->languageManaged;
                if (result->changed) emit logLine(tr("Common Minecraft settings applied."), MessageLevel::Launcher);
                if (!result->skipped.isEmpty()) emit logLine(tr("Unsupported or missing common Minecraft options were skipped: %1").arg(result->skipped.join(", ")), MessageLevel::Warning);
            }
        }
    }
    if (instance && !commonLanguage && instance->settings()->get("SyncGameLanguage").toBool()) {
        const auto code = GameLanguage::codeFor(APPLICATION->translations()->selectedLanguage(),
                                               instance->getPackProfile()->getComponentVersion("net.minecraft"));
        QString error;
        if (!GameLanguage::synchronize(FS::PathCombine(instance->gameRoot(), "options.txt"), code, &error))
            emit logLine(tr("Could not synchronize the game language: %1").arg(error), MessageLevel::Warning);
    }
    // A read-only or unusual options file must not prevent launching the game.
    emitSucceeded();
}
