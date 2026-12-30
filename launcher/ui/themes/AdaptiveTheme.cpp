// SPDX-License-Identifier: GPL-3.0-only
#include "AdaptiveTheme.h"

#include <array>
#include <algorithm>
#include <cmath>

namespace {
double luminance(const QColor& color)
{
    auto linear = [](double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF()) + 0.0722 * linear(color.blueF());
}
}

double AdaptiveTheme::contrast(const QColor& a, const QColor& b)
{
    const auto x = luminance(a), y = luminance(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}

QColor AdaptiveTheme::foreground(const QColor& background, const QColor& light, const QColor& dark)
{
    return contrast(background, light) >= contrast(background, dark) ? light : dark;
}

QColor AdaptiveTheme::materialForeground(const QColor& background)
{
    return foreground(background, QColor(0xee, 0xee, 0xee), QColor(0x33, 0x33, 0x33));
}

QIcon AdaptiveTheme::materialIcon(const QIcon& icon, const QPalette& palette)
{
    if ((QIcon::themeName() != "flat_white" && QIcon::themeName() != "flat") || icon.name().isEmpty()) return icon;
    auto glyph = [&](QPalette::ColorRole role) {
        const auto pack = materialForeground(palette.color(role)) == QColor("#eeeeee") ? QString("flat_white") : QString("flat");
        return QIcon(":/icons/" + pack + "/scalable/" + icon.name() + ".svg").pixmap(QSize(48, 48));
    };
    QIcon result;
    const auto normal = glyph(QPalette::Window);
    const auto selected = glyph(QPalette::Highlight);
    if (normal.isNull() || selected.isNull()) return icon;
    for (auto state : { QIcon::Off, QIcon::On }) {
        result.addPixmap(normal, QIcon::Normal, state);
        result.addPixmap(normal, QIcon::Active, state);
        result.addPixmap(selected, QIcon::Selected, state);
    }
    return result;
}

QColor AdaptiveTheme::sample(const QImage& frame)
{
    if (frame.isNull())
        return {};
    struct Bucket { int count = 0; int r = 0; int g = 0; int b = 0; };
    std::array<Bucket, 13> buckets{};
    const auto small = frame.scaled(48, 32, Qt::IgnoreAspectRatio, Qt::FastTransformation);
    for (int y = 0; y < small.height(); ++y) {
        for (int x = 0; x < small.width(); ++x) {
            const auto pixel = small.pixelColor(x, y);
            if (pixel.alpha() < 128)
                continue;
            // Exclude letterboxing from the colorful buckets, but keep a
            // neutral fallback for genuinely monochrome videos.
            const int hue = pixel.hsvHue();
            const int bucket = pixel.hsvSaturation() < 40 || pixel.value() < 24 ? 12 : std::clamp(hue / 30, 0, 11);
            auto& target = buckets[bucket];
            ++target.count;
            target.r += pixel.red(); target.g += pixel.green(); target.b += pixel.blue();
        }
    }
    const Bucket* best = nullptr;
    for (int i = 0; i < 12; ++i)
        if (buckets[i].count >= 12 && (!best || buckets[i].count > best->count))
            best = &buckets[i];
    if (!best)
        best = &buckets[12];
    if (!best->count)
        return {};
    return QColor(best->r / best->count, best->g / best->count, best->b / best->count);
}

LumenThemeData AdaptiveTheme::fromColor(const LumenThemeData& base, const QColor& color)
{
    auto result = base;
    if (!color.isValid())
        return result;
    const double hue = std::max(0.0f, color.hsvHueF());
    const double saturation = std::min(0.65f, color.hsvSaturationF());
    auto shade = [=](double value) { return QColor::fromHsvF(hue, saturation * 0.55, value); };
    const auto accent = QColor::fromHsvF(hue, saturation, 0.92);
    result.colors["window"] = shade(0.065);
    result.colors["base"] = shade(0.035);
    result.colors["panel"] = shade(0.12);
    result.colors["border"] = shade(0.23);
    result.colors["titleBar"] = result.colors["window"];
    result.colors["text"] = QColor("#f5f5f5");
    result.colors["titleText"] = result.colors["text"];
    result.colors["muted"] = QColor("#b5b5b5");
    result.colors["accent"] = accent;
    result.colors["accentText"] = foreground(accent);
    return result;
}
