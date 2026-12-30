// SPDX-License-Identifier: GPL-3.0-only
#include "GameOptions.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <cmath>

namespace GameOptions {
const QVector<Section>& sections()
{
    static const QVector<Section> list{
        { "general", "General options" }, { "skin", "Skin customization" }, { "sound", "Music & sounds" },
        { "video", "Video settings" }, { "mouse", "Mouse settings" }, { "controls", "Controls" },
        { "language", "Language" }, { "chat", "Chat settings" }, { "packs", "Resource packs" },
        { "accessibility", "Accessibility settings" }, { "online", "Online options" }, { "telemetry", "Data collection" },
    };
    return list;
}

const QVector<Option>& catalog()
{
    static const auto options = [] {
        QVector<Option> out;
        const auto boolean = [&](const char* key, const char* label, const char* section, bool initial, int since = 10702) {
            out.append({ key, label, section, Kind::Boolean, initial ? "true" : "false", 0, 1, since, {} });
        };
        const auto number = [&](const char* key, const char* label, const char* section, double initial,
                                double low, double high, int since = 10702, Kind kind = Kind::Decimal) {
            out.append({ key, label, section, kind, QString::number(initial, 'g', 12), low, high, since, {} });
        };
        const auto choice = [&](const char* key, const char* label, const char* section, const char* initial,
                                QVector<Choice> choices, int since = 10702) {
            out.append({ key, label, section, Kind::Choice, initial, 0, 0, since, choices });
        };
        number("fov", "Field of view (degrees)", "general", 70, 30, 110, 10702, Kind::Fov);
        boolean("bobView", "View bobbing", "general", true);
        boolean("fullscreen", "Fullscreen", "general", false);
        for (const auto& item : QVector<QPair<const char*, const char*>>{
                 { "modelPart_cape", "Cape" }, { "modelPart_jacket", "Jacket" }, { "modelPart_left_sleeve", "Left sleeve" },
                 { "modelPart_right_sleeve", "Right sleeve" }, { "modelPart_left_pants_leg", "Left trouser leg" },
                 { "modelPart_right_pants_leg", "Right trouser leg" }, { "modelPart_hat", "Hat" } })
            boolean(item.first, item.second, "skin", true, 10800);
        choice("mainHand", "Main hand", "skin", "right", { { "right", "Right" }, { "left", "Left" } }, 10900);
        for (const auto& item : QVector<QPair<const char*, const char*>>{
                 { "soundCategory_master", "Master volume" }, { "soundCategory_music", "Music" },
                 { "soundCategory_record", "Jukebox / note blocks" }, { "soundCategory_weather", "Weather" },
                 { "soundCategory_block", "Blocks" }, { "soundCategory_hostile", "Hostile creatures" },
                 { "soundCategory_neutral", "Friendly creatures" }, { "soundCategory_player", "Players" },
                 { "soundCategory_ambient", "Ambient / environment" }, { "soundCategory_voice", "Voice / speech" } })
            number(item.first, item.second, "sound", 1, 0, 1, item.first == QString("soundCategory_voice") ? 11200 : 10702);
        boolean("directionalAudio", "Directional audio", "sound", false, 11900);
        choice("graphicsMode", "Graphics", "video", "1", { { "0", "Fast" }, { "1", "Fancy" }, { "2", "Fabulous!" } });
        number("renderDistance", "Render distance (chunks)", "video", 12, 2, 32, 10702, Kind::Integer);
        number("simulationDistance", "Simulation distance (chunks)", "video", 12, 5, 32, 11800, Kind::Integer);
        number("entityDistanceScaling", "Entity distance", "video", 1, 0.5, 5, 11600);
        number("maxFps", "Maximum FPS (260 = unlimited)", "video", 120, 10, 260, 10702, Kind::Integer);
        boolean("enableVsync", "VSync", "video", true);
        number("gamma", "Brightness", "video", 0.5, 0, 1);
        number("guiScale", "GUI scale (0 = automatic)", "video", 0, 0, 8, 10702, Kind::Integer);
        choice("particles", "Particles", "video", "0", { { "0", "All" }, { "1", "Decreased" }, { "2", "Minimal" } });
        boolean("ao", "Smooth lighting", "video", true);
        choice("renderClouds", "Clouds", "video", "true", { { "false", "Off" }, { "fast", "Fast" }, { "true", "Fancy" } });
        boolean("entityShadows", "Entity shadows", "video", true, 10800);
        number("mipmapLevels", "Mipmap levels", "video", 4, 0, 4, 10702, Kind::Integer);
        number("biomeBlendRadius", "Biome blend radius", "video", 2, 0, 7, 11300, Kind::Integer);
        choice("attackIndicator", "Attack indicator", "video", "1", { { "0", "Off" }, { "1", "Crosshair" }, { "2", "Hotbar" } }, 10900);
        number("mouseSensitivity", "Mouse sensitivity", "mouse", 0.5, 0, 1);
        boolean("invertYMouse", "Invert mouse", "mouse", false);
        boolean("rawMouseInput", "Raw mouse input", "mouse", true, 11400);
        boolean("discrete_mouse_scroll", "Discrete scrolling", "mouse", false, 11400);
        number("mouseWheelSensitivity", "Scroll sensitivity", "mouse", 1, 0.01, 10, 11400);
        boolean("touchscreen", "Touchscreen mode", "mouse", false);
        boolean("autoJump", "Auto-jump", "controls", false, 11000);
        boolean("toggleCrouch", "Toggle sneak", "controls", false, 11500);
        boolean("toggleSprint", "Toggle sprint", "controls", false, 11500);
        const auto key = [&](const char* name, const char* label, const char* value, int since = 10702) {
            out.append({ QStringLiteral("key_key.") + name, label, "controls", Kind::Key, value, 0, 0, since, {} });
        };
        key("forward", "Walk forwards", "key.keyboard.w"); key("back", "Walk backwards", "key.keyboard.s");
        key("left", "Strafe left", "key.keyboard.a"); key("right", "Strafe right", "key.keyboard.d");
        key("jump", "Jump", "key.keyboard.space"); key("sneak", "Sneak", "key.keyboard.left.shift");
        key("sprint", "Sprint", "key.keyboard.left.control"); key("inventory", "Inventory", "key.keyboard.e");
        key("attack", "Attack / destroy", "key.mouse.left"); key("use", "Use item / place block", "key.mouse.right");
        key("pickItem", "Pick block", "key.mouse.middle"); key("drop", "Drop item", "key.keyboard.q");
        key("swapOffhand", "Swap hands", "key.keyboard.f", 10900); key("chat", "Open chat", "key.keyboard.t");
        key("command", "Open command", "key.keyboard.slash"); key("playerlist", "Player list", "key.keyboard.tab");
        key("screenshot", "Screenshot", "key.keyboard.f2"); key("togglePerspective", "Toggle perspective", "key.keyboard.f5");
        key("smoothCamera", "Cinematic camera", "key.keyboard.unknown");
        key("advancements", "Advancements", "key.keyboard.l", 11200);
        key("socialInteractions", "Social interactions", "key.keyboard.p", 11604);
        for (int i = 1; i <= 9; ++i)
            out.append({ QString("key_key.hotbar.%1").arg(i), "Hotbar slot", "controls", Kind::Key, QString("key.keyboard.%1").arg(i) });
        out.append({ "lang", "Game language", "language", Kind::Language, "en_us" });
        boolean("forceUnicodeFont", "Force Unicode font", "language", false);
        choice("chatVisibility", "Chat", "chat", "0", { { "0", "Shown" }, { "1", "Commands only" }, { "2", "Hidden" } });
        boolean("chatColors", "Chat colors", "chat", true);
        boolean("chatLinks", "Web links", "chat", true);
        boolean("chatLinksPrompt", "Prompt on links", "chat", true);
        for (const auto& item : QVector<QPair<const char*, const char*>>{
                 { "chatOpacity", "Chat opacity" }, { "chatScale", "Chat scale" }, { "chatWidth", "Chat width" },
                 { "chatHeightFocused", "Focused chat height" }, { "chatHeightUnfocused", "Unfocused chat height" } })
            number(item.first, item.second, "chat", 1, 0, 1);
        number("chatLineSpacing", "Chat line spacing", "chat", 0, 0, 1, 11600);
        number("chatDelay", "Chat delay (seconds)", "chat", 0, 0, 6, 11602);
        boolean("autoSuggestions", "Command suggestions", "chat", true, 11300);
        boolean("reducedDebugInfo", "Reduced debug info", "chat", false, 10800);
        out.append({ "resourcePacks", "Active resource packs (one file or folder name per line)", "packs", Kind::Packs, "[]" });
        choice("narrator", "Narrator", "accessibility", "0", { { "0", "Off" }, { "1", "All" }, { "2", "Chat" }, { "3", "System" } }, 11200);
        boolean("showSubtitles", "Subtitles", "accessibility", false, 10900);
        boolean("highContrast", "High contrast", "accessibility", false, 11904);
        boolean("highContrastBlockOutline", "High contrast block outline", "accessibility", false, 12102);
        boolean("hideLightningFlashes", "Hide lightning flashes", "accessibility", false, 11700);
        for (const auto& item : QVector<QPair<const char*, const char*>>{
                 { "fovEffectScale", "FOV effects" }, { "screenEffectScale", "Distortion effects" },
                 { "darknessEffectScale", "Darkness pulsing" }, { "damageTiltStrength", "Damage tilt" },
                 { "glintSpeed", "Glint speed" }, { "glintStrength", "Glint strength" } }) {
            const QString name(item.first);
            const int since = name == "darknessEffectScale" ? 11900 :
                              (name == "fovEffectScale" || name == "screenEffectScale") ? 11602 : 11904;
            number(item.first, item.second, "accessibility", 1, 0, 1, since);
        }
        number("textBackgroundOpacity", "Text background opacity", "accessibility", 0.5, 0, 1, 11400);
        boolean("backgroundForChatOnly", "Text background: chat only", "accessibility", true, 11400);
        boolean("narratorHotkey", "Narrator hotkey", "accessibility", true, 12002);
        boolean("hideSplashTexts", "Hide splash texts", "accessibility", false, 12003);
        boolean("realmsNotifications", "Realms notifications", "online", true, 10900);
        boolean("allowServerListing", "Allow server listings", "online", true, 11800);
        boolean("hideServerAddress", "Hide server address", "online", false);
        boolean("telemetryOptInExtra", "Send optional telemetry", "telemetry", false, 11903);
        return out;
    }();
    return options;
}

const Option* find(const QString& key)
{
    for (const auto& option : catalog()) if (option.key == key) return &option;
    return nullptr;
}

Result<> validateValue(const Option& option, const QString& value)
{
    const auto invalid = [&]() -> Result<> { return std::unexpected(QString("Invalid Minecraft option: %1").arg(option.key)); };
    if (value.size() > 4096 || value.contains(QChar::Null) || value.contains('\r') || value.contains('\n')) return invalid();
    switch (option.kind) {
        case Kind::Boolean: if (value != "true" && value != "false") return invalid(); break;
        case Kind::Integer:
        case Kind::Fov:
        case Kind::Decimal: {
            bool ok = false;
            const auto number = value.toDouble(&ok);
            if (!ok || !std::isfinite(number) || number < option.minimum || number > option.maximum ||
                (option.kind != Kind::Decimal && number != std::floor(number))) return invalid();
            break;
        }
        case Kind::Choice: {
            bool matched = false;
            for (const auto& choice : option.choices) matched |= choice.value == value;
            if (!matched) return invalid();
            break;
        }
        case Kind::Key: {
            static const QRegularExpression pattern("\\Akey\\.(?:keyboard\\.[a-z0-9]+(?:\\.[a-z0-9]+)*|mouse\\.(?:left|right|middle|[4-8]))\\z");
            if (value.size() > 80 || !pattern.match(value).hasMatch()) return invalid();
            break;
        }
        case Kind::Language: {
            static const QRegularExpression pattern("\\A[a-z]{2,3}_[a-z]{2}\\z");
            if (!pattern.match(value).hasMatch()) return invalid();
            break;
        }
        case Kind::Packs: {
            const auto document = QJsonDocument::fromJson(value.toUtf8());
            if (!document.isArray() || document.array().size() > 32) return invalid();
            for (const auto& entry : document.array()) {
                if (!entry.isString()) return invalid();
                const auto name = entry.toString();
                if (name.isEmpty() || name.size() > 200 || name.contains('/') || name.contains('\\') || name.contains(':') ||
                    name == "." || name == ".." || name.contains(QChar::Null) || name.contains('\n') || name.contains('\r')) return invalid();
            }
            break;
        }
    }
    return {};
}
}
