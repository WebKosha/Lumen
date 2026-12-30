// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QImage>
#include <QPolygonF>
#include <QWidget>
#include <optional>

// Small software-rendered textured cuboids: no embedded browser, GPU process,
// web service or OpenGL requirement. The same projected UVs are used to paint.
class LocalSkinCanvas final : public QWidget {
    Q_OBJECT
public:
    enum class Tool { Orbit, Brush, Eraser, Fill, Picker };
    explicit LocalSkinCanvas(QWidget* parent = nullptr);
    void setImage(const QImage& image, bool resetHistory = true);
    QImage image() const { return m_image; }
    void setSlim(bool slim);
    void setTool(Tool tool) { m_tool=tool; }
    void setColor(const QColor& color) { m_color=color; }
    void setBrushSize(int size) { m_brushSize=qBound(1,size,8); }
    void setOverlay(bool overlay) { m_overlay=overlay; update(); }
    void setShowOverlay(bool visible) { m_showOverlay=visible; update(); }
    void setFlat(bool flat) { m_flat=flat; update(); }
    void setGrid(bool grid) { m_grid=grid; update(); }
    void resetView();
    void undo();
    void redo();
    std::optional<QPoint> texturePixel(const QPointF& position) const;
signals:
    void changed();
    void colorPicked(const QColor& color);
protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
private:
    struct Face { QPolygonF polygon; QRect uv; qreal depth; qreal light; bool overlay; };
    QVector<Face> faces() const;
    std::optional<QPair<QPoint,QRect>> hit(const QPointF& position) const;
    void paintAt(const QPointF& position);
    void remember();
    QImage m_image;
    QVector<QImage> m_undo, m_redo;
    Tool m_tool=Tool::Orbit;
    QColor m_color=Qt::white;
    int m_brushSize=1;
    qreal m_yaw=-25, m_pitch=-12, m_zoom=1;
    QPointF m_pan, m_last;
    bool m_slim=false, m_overlay=false, m_showOverlay=true, m_flat=false, m_grid=false;
    bool m_orbiting=false, m_panning=false, m_painting=false;
};
