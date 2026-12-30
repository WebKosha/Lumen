// SPDX-License-Identifier: GPL-3.0-only
#include "Wallpaper.h"

#include <QImageReader>
#include <QFileInfo>
#include <QPainter>
#include <QMovie>
#include <QMediaPlayer>
#include <QUrl>
#include <QVideoSink>
#include <QVideoFrame>
#include <algorithm>
#include "AdaptiveTheme.h"
#include "settings/SettingsObject.h"

QVariantMap WallpaperConfig::defaults()
{
    return { { "LauncherBackgroundMode", "theme" }, { "LauncherBackgroundImage", "" },
             { "LauncherBackgroundColor", "#11111b" }, { "LauncherBackgroundFit", "cover" },
             { "LauncherBackgroundOpacity", 100 }, { "LauncherBackgroundDim", 20 },
             { "LauncherBackgroundAutoTheme", false } };
}

WallpaperConfig WallpaperConfig::read(SettingsObject* settings)
{
    WallpaperConfig config;
    config.mode = settings->get("LauncherBackgroundMode").toString();
    if (config.mode != "color" && config.mode != "image" && config.mode != "gif" && config.mode != "video")
        config.mode = "theme";
    config.image = settings->get("LauncherBackgroundImage").toString();
    const QColor color(settings->get("LauncherBackgroundColor").toString());
    if (color.isValid())
        config.color = color;
    config.fit = settings->get("LauncherBackgroundFit").toString();
    config.opacity = std::clamp(settings->get("LauncherBackgroundOpacity").toInt(), 0, 100);
    config.dim = std::clamp(settings->get("LauncherBackgroundDim").toInt(), 0, 90);
    config.autoTheme = settings->get("LauncherBackgroundAutoTheme").toBool();
    return config;
}

void WallpaperConfig::write(SettingsObject* settings) const
{
    settings->set("LauncherBackgroundMode", mode);
    settings->set("LauncherBackgroundImage", image);
    settings->set("LauncherBackgroundColor", color.name());
    settings->set("LauncherBackgroundFit", fit);
    settings->set("LauncherBackgroundOpacity", std::clamp(opacity, 0, 100));
    settings->set("LauncherBackgroundDim", std::clamp(dim, 0, 90));
    settings->set("LauncherBackgroundAutoTheme", autoTheme);
}

Result<> WallpaperConfig::validate() const
{
    if (mode != "theme" && mode != "color" && mode != "image" && mode != "gif" && mode != "video")
        return std::unexpected(QObject::tr("Unsupported background mode."));
    if (!color.isValid())
        return std::unexpected(QObject::tr("Enter a valid background color."));
    if (!isMedia())
        return {};
    if (image.isEmpty() || image.contains("://") || !QFileInfo(image).isFile() || !QFileInfo(image).isReadable())
        return std::unexpected(QObject::tr("Select a readable local background file. Web addresses are not supported."));
    if (mode == "video") {
        const auto suffix = QFileInfo(image).suffix().toLower();
        if (!QStringList{ "mp4", "webm", "mkv", "mov", "m4v", "avi" }.contains(suffix))
            return std::unexpected(QObject::tr("Select an MP4, WebM, MKV, MOV, M4V or AVI video."));
        return {};
    }
    QImageReader reader(image);
    const auto size = reader.size();
    if (!size.isValid() || size.width() > 32768 || size.height() > 32768 || qint64(size.width()) * size.height() > 32000000)
        return std::unexpected(QObject::tr("The background image must not exceed 32 megapixels."));
    if (mode == "gif" && reader.format() != "gif")
        return std::unexpected(QObject::tr("Select a GIF file for the animated background."));
    if (!reader.canRead())
        return std::unexpected(reader.errorString());
    return {};
}

WallpaperPainter::WallpaperPainter(QObject* parent) : QObject(parent) {}

WallpaperPainter::~WallpaperPainter() { releaseMedia(); }

void WallpaperPainter::releaseMedia()
{
    if (m_player) {
        m_player->disconnect(this);
        m_player->stop();
        m_player->setVideoSink(nullptr);
        delete m_player;
        m_player = nullptr;
    }
    delete m_sink;
    m_sink = nullptr;
    delete m_movie;
    m_movie = nullptr;
}

void WallpaperPainter::setActive(bool active)
{
    m_active = active;
    if (m_movie && m_error.isEmpty()) {
        if (active && m_movie->state() == QMovie::NotRunning)
            m_movie->start();
        m_movie->setPaused(!active);
    }
    if (m_player && m_error.isEmpty()) {
        if (active)
            m_player->play();
        else
            m_player->pause();
    }
}

bool WallpaperPainter::isPlaying() const
{
    return (m_movie && m_movie->state() == QMovie::Running) ||
           (m_player && m_player->playbackState() == QMediaPlayer::PlayingState);
}

void WallpaperPainter::fail(const QString& error)
{
    if (!m_error.isEmpty())
        return;
    m_error = error;
    if (m_player)
        m_player->stop();
    if (m_movie)
        m_movie->stop();
    emit colorSampled({});
    emit playbackError(error);
}

void WallpaperPainter::acceptFrame(const QImage& image)
{
    if (image.isNull())
        return;
    if (qint64(image.width()) * image.height() > 32000000) {
        fail(tr("The video frame exceeds 32 megapixels."));
        return;
    }
    m_source = QPixmap::fromImage(image.size().width() > 2560 || image.size().height() > 2560
        ? image.scaled(2560, 2560, Qt::KeepAspectRatio, Qt::FastTransformation) : image);
    m_scaled = {};
    m_frameClock.restart();
    emit frameUpdated();
    if (m_config.autoTheme && m_config.isAnimated() && (!m_sampleClock.isValid() || m_sampleClock.elapsed() >= 2000)) {
        const auto sample = AdaptiveTheme::sample(image);
        m_sampleClock.restart();
        if (sample.isValid()) {
            const int delta = !m_lastSample.isValid() ? 765 : std::abs(sample.red() - m_lastSample.red()) +
                std::abs(sample.green() - m_lastSample.green()) + std::abs(sample.blue() - m_lastSample.blue());
            if (delta >= 30) {
                m_lastSample = sample;
                emit colorSampled(sample);
            }
        }
    }
}

Result<> WallpaperPainter::setConfig(const WallpaperConfig& config)
{
    TRY(config.validate());
    const auto modified = config.isMedia() ? QFileInfo(config.image).lastModified() : QDateTime();
    if (config.isMedia() && config.mode == m_config.mode && config.image == m_config.image &&
        modified == m_modified && !m_error.isEmpty())
        return std::unexpected(m_error);
    const bool reuse = config.isMedia() && config.mode == m_config.mode && config.image == m_config.image &&
        modified == m_modified && m_error.isEmpty() && (!m_source.isNull() || m_player || m_movie);
    const bool autoChanged = config.autoTheme != m_config.autoTheme;
    m_config = config;
    if (reuse) {
        if (autoChanged) {
            m_sampleClock.invalidate();
            m_lastSample = {};
            // A paused GIF/video still has a valid current frame. Toggling
            // adaptation must preview it immediately, not wait for playback.
            if (config.autoTheme && !m_source.isNull()) acceptFrame(m_source.toImage());
            else emit colorSampled({});
        }
        return {};
    }
    releaseMedia();
    m_error.clear();
    m_frameClock.invalidate();
    m_sampleClock.invalidate();
    m_lastSample = {};
    m_source = {};
    m_scaled = {};
    m_scaledSize = {};
    m_modified = modified;
    if (!config.isMedia())
        return {};
    if (config.mode == "video") {
        m_player = new QMediaPlayer(this);
        // No QAudioOutput: wallpapers never play sound or change the system mix.
        m_player->setAudioOutput(nullptr);
        m_player->setLoops(QMediaPlayer::Infinite);
        m_sink = new QVideoSink(this);
        m_player->setVideoSink(m_sink);
        connect(m_sink, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame& frame) {
            if (!m_active || !frame.isValid() || (m_frameClock.isValid() && m_frameClock.elapsed() < frameIntervalMs))
                return;
            if (qint64(frame.width()) * frame.height() > 32000000) {
                fail(tr("The video frame exceeds 32 megapixels."));
                return;
            }
            acceptFrame(frame.toImage());
        });
        connect(m_player, &QMediaPlayer::tracksChanged, this, [this] { m_player->setActiveAudioTrack(-1); });
        connect(m_player, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus status) {
            if (status == QMediaPlayer::LoadedMedia && !m_player->hasVideo())
                fail(tr("The selected file has no video track."));
        });
        connect(m_player, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error, const QString& error) { fail(error); });
        m_player->setSource(QUrl::fromLocalFile(QFileInfo(config.image).absoluteFilePath()));
        setActive(m_active);
        return {};
    }
    QImageReader reader(config.image);
    reader.setAutoTransform(true);
    const auto size = reader.size();
    if (!size.isValid() || size.width() > 32768 || size.height() > 32768 || qint64(size.width()) * size.height() > 32000000)
        return std::unexpected(QObject::tr("The background image must not exceed 32 megapixels."));
    const auto bounded = size.scaled(QSize(2560, 2560), Qt::KeepAspectRatio).boundedTo(size);
    if (config.mode == "gif") {
        m_movie = new QMovie(config.image, QByteArray("gif"), this);
        m_movie->setCacheMode(QMovie::CacheNone);
        m_movie->setScaledSize(bounded);
        connect(m_movie, &QMovie::frameChanged, this, [this] {
            if (!m_frameClock.isValid() || m_frameClock.elapsed() >= frameIntervalMs)
                acceptFrame(m_movie->currentImage());
        });
        connect(m_movie, &QMovie::finished, this, [this] { if (m_active && m_error.isEmpty()) m_movie->start(); });
        connect(m_movie, &QMovie::error, this, [this](QImageReader::ImageReaderError) { fail(m_movie->lastErrorString()); });
        if (!m_movie->jumpToFrame(0))
            return std::unexpected(m_movie->lastErrorString());
        setActive(m_active);
        return {};
    }
    reader.setScaledSize(bounded);
    const auto image = reader.read();
    if (image.isNull())
        return std::unexpected(reader.errorString());
    m_source = QPixmap::fromImage(image);
    m_modified = modified;
    return {};
}

std::pair<QRect, QRect> WallpaperPainter::layout(const QSize& image, const QRect& viewport, const QString& fit)
{
    if (image.isEmpty() || viewport.isEmpty())
        return {};
    QRect source(QPoint(), image);
    QRect target = viewport;
    if (fit == "cover") {
        const double imageRatio = double(image.width()) / image.height();
        const double viewRatio = double(viewport.width()) / viewport.height();
        if (imageRatio > viewRatio)
            source.setWidth(std::max(1, qRound(image.height() * viewRatio)));
        else
            source.setHeight(std::max(1, qRound(image.width() / viewRatio)));
        source.moveCenter(QRect(QPoint(), image).center());
    } else if (fit == "contain") {
        target.setSize(image.scaled(viewport.size(), Qt::KeepAspectRatio));
        target.moveCenter(viewport.center());
    } else if (fit == "center") {
        source.setSize(image.boundedTo(viewport.size()));
        source.moveCenter(QRect(QPoint(), image).center());
        target.setSize(source.size());
        target.moveCenter(viewport.center());
    }
    return { source, target };
}

void WallpaperPainter::paint(QPainter* painter, const QRect& viewport, const QPalette& palette)
{
    if (m_config.mode == "theme" || viewport.isEmpty())
        return;
    painter->save();
    painter->setClipRect(viewport, Qt::IntersectClip);
    painter->fillRect(viewport, palette.base());
    painter->setOpacity(std::clamp(m_config.opacity, 0, 100) / 100.0);
    painter->fillRect(viewport, m_config.color);
    if (m_config.isMedia() && !m_source.isNull()) {
        const auto [source, target] = layout(m_source.size(), viewport, m_config.fit);
        QSize cacheSize = target.size() * painter->device()->devicePixelRatioF();
        if (cacheSize.width() > 2560 || cacheSize.height() > 2560)
            cacheSize.scale(QSize(2560, 2560), Qt::KeepAspectRatio);
        if (m_scaled.isNull() || m_scaledSize != cacheSize || m_sourceRect != source) {
            m_scaled = m_source.copy(source).scaled(cacheSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            m_scaledSize = cacheSize;
            m_sourceRect = source;
        }
        painter->drawPixmap(target, m_scaled);
    }
    painter->setOpacity(std::clamp(m_config.dim, 0, 90) / 100.0);
    painter->fillRect(viewport, Qt::black);
    painter->restore();
}
