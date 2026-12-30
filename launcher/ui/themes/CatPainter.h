// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (c) 2025 Trial97 <alexandru.tripon97@gmail.com>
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

#include <QMovie>
#include <QPainter>
#include <QPixmap>
#include <QString>

class SettingsObject;

struct CatPlacement {
    static constexpr int minScale = 10;
    static constexpr int maxScale = 300;
    static constexpr int extent = 1000;  // tenths of one percent of the available travel
    QString fit = "fit";
    int opacity = 100;
    int scale = 100;
    QPoint position{ extent, extent };

    static CatPlacement read(SettingsObject* settings);
    void write(SettingsObject* settings) const;
    QPoint defaultPosition() const;
    void reset();
    QRectF target(const QSize& frame, const QRect& viewport) const;
    void moveTo(const QPointF& topLeft, const QSize& frame, const QRect& viewport);
};

class CatPainter : public QObject {
    Q_OBJECT
   public:
    CatPainter(const QString& path, QObject* parent = nullptr);
    virtual ~CatPainter() = default;
    void paint(QPainter*, const QRect&, const CatPlacement&);
    const QString& path() const { return m_path; }
    QSize frameSize() const { return frame().size(); }
    void setPaused(bool paused);

   signals:
    void updateFrame();

   private:
    QPixmap frame() const;
    QString m_path;
    QMovie* m_movie = nullptr;
    QPixmap m_image;
    QPixmap m_scaledFrame;
};
