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

#include "ui/themes/CatPainter.h"
#include <QPixmap>
#include "settings/SettingsObject.h"

CatPlacement CatPlacement::read(SettingsObject* settings)
{
    CatPlacement result;
    const auto mode = settings->get("CatFit").toString();
    if (mode == "cover" || mode == "fill" || mode == "stretch") result.fit = mode;
    if (mode == "strech") result.fit = "stretch";
    const auto number = [settings](const char* key, int low, int high, int fallback) {
        bool ok = false;
        const int value = settings->get(key).toInt(&ok);
        return ok && value >= low && value <= high ? value : fallback;
    };
    result.opacity = number("CatOpacity", 0, 100, 100);
    result.scale = number("CatScale", minScale, maxScale, 100);
    const auto anchor = result.defaultPosition();
    result.position = QPoint(number("CatPositionX", 0, extent, anchor.x()), number("CatPositionY", 0, extent, anchor.y()));
    return result;
}

void CatPlacement::write(SettingsObject* settings) const
{
    settings->set("CatFit", fit);
    settings->set("CatOpacity", opacity);
    settings->set("CatScale", scale);
    const bool useDefault = position == defaultPosition();
    settings->set("CatPositionX", useDefault ? -1 : position.x());
    settings->set("CatPositionY", useDefault ? -1 : position.y());
}

QPoint CatPlacement::defaultPosition() const
{
    return fit == "cover" ? QPoint(extent / 2, extent / 2) : QPoint(extent, extent);
}

void CatPlacement::reset()
{
    position = defaultPosition();
    scale = 100;
}

QRectF CatPlacement::target(const QSize& frame, const QRect& viewport) const
{
    if (frame.isEmpty() || viewport.isEmpty()) return {};
    QSizeF size = viewport.size();
    if (fit != "stretch") {
        const auto mode = fit == "cover" ? Qt::KeepAspectRatioByExpanding : Qt::KeepAspectRatio;
        size = QSizeF(frame).scaled(size, mode);
        if (fit == "fit") size = size.boundedTo(QSizeF(frame));
    }
    size *= qBound(minScale, scale, maxScale) / 100.0;
    size = size.expandedTo(QSizeF(1, 1));
    // Negative travel pans an oversized image. The same relative position
    // survives maximizing the launcher and resizing the instance sidebar.
    const auto offset = [](qreal travel, int value) { return travel * qBound(0, value, extent) / extent; };
    return QRectF(viewport.x() + offset(viewport.width() - size.width(), position.x()),
                  viewport.y() + offset(viewport.height() - size.height(), position.y()), size.width(), size.height());
}

void CatPlacement::moveTo(const QPointF& topLeft, const QSize& frame, const QRect& viewport)
{
    const auto size = target(frame, viewport).size();
    if (size.isEmpty()) return;
    const auto axis = [](qreal offset, qreal travel, int previous) {
        if (qAbs(travel) < 0.5) return previous;
        return qRound(qBound(0.0, offset / travel, 1.0) * extent);
    };
    position = QPoint(axis(topLeft.x() - viewport.x(), viewport.width() - size.width(), position.x()),
                      axis(topLeft.y() - viewport.y(), viewport.height() - size.height(), position.y()));
}

CatPainter::CatPainter(const QString& path, QObject* parent) : QObject(parent), m_path(path)
{
    // Attempt to load as a movie
    m_movie = new QMovie(path, QByteArray(), this);
    if (m_movie->isValid()) {
        // Start the animation if it's a valid movie file
        connect(m_movie, &QMovie::frameChanged, this, [this] {
            m_scaledFrame = {};
            emit updateFrame();
        });
        m_movie->start();
    } else {
        // Otherwise, load it as a static image
        delete m_movie;
        m_movie = nullptr;

        m_image = QPixmap(path);
    }
}

void CatPainter::setPaused(bool paused)
{
    if (m_movie)
        m_movie->setPaused(paused);
}

QPixmap CatPainter::frame() const
{
    return m_movie ? m_movie->currentPixmap() : m_image;
}

void CatPainter::paint(QPainter* painter, const QRect& viewport, const CatPlacement& placement)
{
    const auto source = frame();
    const auto target = placement.target(source.size(), viewport);
    if (target.isEmpty() || placement.opacity == 0) return;
    painter->save();
    painter->setOpacity(painter->opacity() * placement.opacity / 100.0);
    if (target.width() <= viewport.width() && target.height() <= viewport.height()) {
        const auto size = target.size().toSize();
        if (m_scaledFrame.size() != size)
            m_scaledFrame = source.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        painter->drawPixmap(target.topLeft().toPoint(), m_scaledFrame);
    } else {
        // Crop before scaling: a wide pack in Cover mode must never allocate a
        // giant zoomed pixmap just to show a small section of the source.
        const auto visible = target.intersected(QRectF(viewport));
        const qreal sx = source.width() / target.width(), sy = source.height() / target.height();
        const QRectF crop((visible.x() - target.x()) * sx, (visible.y() - target.y()) * sy,
                          visible.width() * sx, visible.height() * sy);
        painter->setRenderHint(QPainter::SmoothPixmapTransform);
        painter->drawPixmap(visible, source, crop);
    }
    painter->restore();
}
