// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QColor>
#include <QDateTime>
#include <QElapsedTimer>
#include <QObject>
#include <QPalette>
#include <QPixmap>
#include <QRect>
#include <QVariantMap>
#include <QMetaType>
#include "Result.h"

class QPainter;
class SettingsObject;
class QMovie;
class QMediaPlayer;
class QVideoSink;

struct WallpaperConfig {
    QString mode = "theme";
    QString image;
    QColor color{ "#11111b" };
    QString fit = "cover";
    int opacity = 100;
    int dim = 20;
    bool autoTheme = false;
    bool isMedia() const { return mode == "image" || mode == "gif" || mode == "video"; }
    bool isAnimated() const { return mode == "gif" || mode == "video"; }
    Result<> validate() const;
    static QVariantMap defaults();
    static WallpaperConfig read(SettingsObject* settings);
    void write(SettingsObject* settings) const;
};

Q_DECLARE_METATYPE(WallpaperConfig)

class WallpaperPainter : public QObject {
    Q_OBJECT
   public:
    explicit WallpaperPainter(QObject* parent = nullptr);
    ~WallpaperPainter() override;
    Result<> setConfig(const WallpaperConfig& config);
    void setActive(bool active);
    bool isPlaying() const;
    QString lastError() const { return m_error; }
    static constexpr int frameIntervalMs = 33;
    void paint(QPainter* painter, const QRect& viewport, const QPalette& palette);
    static std::pair<QRect, QRect> layout(const QSize& image, const QRect& viewport, const QString& fit);
    QSize decodedSize() const { return m_source.size(); }

   signals:
    void frameUpdated();
    void colorSampled(const QColor& color);
    void playbackError(const QString& error);

   private:
    WallpaperConfig m_config;
    QPixmap m_source;
    QPixmap m_scaled;
    QSize m_scaledSize;
    QRect m_sourceRect;
    QDateTime m_modified;
    QMovie* m_movie = nullptr;
    QMediaPlayer* m_player = nullptr;
    QVideoSink* m_sink = nullptr;
    bool m_active = false;
    QString m_error;
    QElapsedTimer m_frameClock;
    QElapsedTimer m_sampleClock;
    QColor m_lastSample;
    void releaseMedia();
    void acceptFrame(const QImage& image);
    void fail(const QString& error);
};
