// SPDX-License-Identifier: GPL-3.0-only
#include "LocalSkinCanvas.h"
#include <QMatrix4x4>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>
#include "minecraft/skins/LocalSkin.h"

LocalSkinCanvas::LocalSkinCanvas(QWidget* parent) : QWidget(parent), m_image(LocalSkin::blank())
{
    setObjectName("localSkinCanvas");
    setMinimumSize(280,320);
    setFocusPolicy(Qt::StrongFocus);
    setAccessibleName(tr("Local skin 3D editor"));
    setToolTip(tr("Drag to rotate. Right drag always rotates; middle drag pans; wheel zooms. Select a paint tool to draw on the model."));
    m_partVisible.fill(true);
    for(auto& layers:m_partLayers)layers.fill(true);
}
void LocalSkinCanvas::setImage(const QImage& image, bool resetHistory)
{
    if (image.size()!=QSize(64,64)) return;
    m_image=image.convertToFormat(QImage::Format_ARGB32);
    if (resetHistory) { m_undo.clear(); m_redo.clear(); }
    update(); emit changed();
}
void LocalSkinCanvas::setSlim(bool slim) { m_slim=slim; update(); }
void LocalSkinCanvas::setPartVisible(BodyPart part,bool visible)
{
    const auto index=static_cast<std::size_t>(part);
    if(index>=PartCount)return;
    m_partVisible[index]=visible;update();
}
void LocalSkinCanvas::setPartLayerVisible(BodyPart part,bool overlay,bool visible)
{
    const auto index=static_cast<std::size_t>(part);
    if(index>=PartCount)return;
    m_partLayers[index][overlay?1:0]=visible;update();
}
bool LocalSkinCanvas::isPartVisible(BodyPart part,bool overlay)const
{
    const auto index=static_cast<std::size_t>(part);
    return index<PartCount && (overlay?m_showOverlay:m_showBase) && m_partVisible[index] && m_partLayers[index][overlay?1:0];
}
void LocalSkinCanvas::resetView() { m_yaw=-25; m_pitch=-12; m_zoom=1; m_pan={}; update(); }
void LocalSkinCanvas::remember()
{
    if (m_undo.size()>=50) m_undo.removeFirst();
    m_undo.append(m_image); m_redo.clear();
}
void LocalSkinCanvas::undo()
{
    if (m_undo.isEmpty()) return;
    m_redo.append(m_image); m_image=m_undo.takeLast(); update(); emit changed();
}
void LocalSkinCanvas::redo()
{
    if (m_redo.isEmpty()) return;
    m_undo.append(m_image); m_image=m_redo.takeLast(); update(); emit changed();
}

QVector<LocalSkinCanvas::Face> LocalSkinCanvas::faces() const
{
    QVector<Face> out;
    const qreal flatSize=std::min(width()-24.,height()-24.)*m_zoom;
    const QPointF flatOrigin=QPointF((width()-flatSize)/2.,(height()-flatSize)/2.)+m_pan;
    QMatrix4x4 rotation;
    rotation.rotate(m_pitch,1,0,0); rotation.rotate(m_yaw,0,1,0);
    const qreal scale=std::min(width()/24.,height()/38.)*m_zoom;
    const QPointF origin=QPointF(width()/2.,height()/2.)+m_pan;
    const auto cube = [&](BodyPart part,QVector3D center, int w, int h, int d, QPoint uv, bool overlay, qreal expansion) {
        if(!isPartVisible(part,overlay))return;
        const float x=w/2.f+expansion,y=h/2.f+expansion,z=d/2.f+expansion;
        const auto face=[&](QVector<QVector3D> vertices,QVector3D normal,QRect tex) {
            if(m_flat){
                const QRectF tile(flatOrigin+QPointF(tex.x(),tex.y())*(flatSize/64.),QSizeF(tex.size())*(flatSize/64.));
                out.append({QPolygonF(tile),tex,0,1,overlay});return;
            }
            normal=rotation.mapVector(normal);
            if (normal.z()<=0.001) return;
            QPolygonF poly; qreal depth=0;
            for (const auto& vertex : vertices) {
                const auto v=rotation.map(vertex+center);
                poly.append(origin+QPointF(v.x()*scale,-v.y()*scale)); depth+=v.z()/4.;
            }
            out.append({poly,tex,depth,0.72+0.28*std::clamp(double(normal.y()*.3+normal.z()*.85),0.,1.),overlay});
        };
        const int u=uv.x(),v=uv.y();
        face({{-x,y,z},{x,y,z},{x,-y,z},{-x,-y,z}}, {0,0,1}, {u+d,v+d,w,h});
        face({{x,y,z},{x,y,-z},{x,-y,-z},{x,-y,z}}, {1,0,0}, {u+d+w,v+d,d,h});
        face({{x,y,-z},{-x,y,-z},{-x,-y,-z},{x,-y,-z}}, {0,0,-1}, {u+2*d+w,v+d,w,h});
        face({{-x,y,-z},{-x,y,z},{-x,-y,z},{-x,-y,-z}}, {-1,0,0}, {u,v+d,d,h});
        face({{-x,y,-z},{x,y,-z},{x,y,z},{-x,y,z}}, {0,1,0}, {u+d,v,w,d});
        face({{-x,-y,z},{x,-y,z},{x,-y,-z},{-x,-y,-z}}, {0,-1,0}, {u+d+w,v,w,d});
    };
    for (bool outer : {false,true}) {
        const qreal e=outer?.25:0;
        cube(BodyPart::Head,{0,12,0},8,8,8,outer?QPoint(32,0):QPoint(0,0),outer,outer?.5:0);
        cube(BodyPart::Torso,{0,2,0},8,12,4,outer?QPoint(16,32):QPoint(16,16),outer,e);
        cube(BodyPart::RightLeg,{-2,-10,0},4,12,4,outer?QPoint(0,32):QPoint(0,16),outer,e);
        cube(BodyPart::LeftLeg,{2,-10,0},4,12,4,outer?QPoint(0,48):QPoint(16,48),outer,e);
        const int arm=m_slim?3:4;
        cube(BodyPart::RightArm,{m_slim?-5.5f:-6.f,2,0},arm,12,4,outer?QPoint(40,32):QPoint(40,16),outer,e);
        cube(BodyPart::LeftArm,{m_slim?5.5f:6.f,2,0},arm,12,4,outer?QPoint(48,48):QPoint(32,48),outer,e);
    }
    std::stable_sort(out.begin(),out.end(),[](const Face& a,const Face& b){return a.depth<b.depth;});
    return out;
}

void LocalSkinCanvas::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.fillRect(rect(),palette().color(QPalette::Base));
    const auto checker=palette().color(QPalette::AlternateBase);
    for (int y=0;y<height();y+=20) for (int x=0;x<width();x+=20)
        if ((x/20+y/20)%2==0) painter.fillRect(x,y,20,20,checker);
    painter.setRenderHint(QPainter::SmoothPixmapTransform,false);
    for (const auto& face : faces()) {
        if (face.polygon.size()<4) continue;
        const QPolygonF from{QPointF(0,0),QPointF(face.uv.width(),0),QPointF(face.uv.width(),face.uv.height()),QPointF(0,face.uv.height())};
        QPolygonF to=face.polygon; if(to.size()==5)to.removeLast();
        QTransform transform;
        if (!QTransform::quadToQuad(from,to,transform)) continue;
        QPainterPath clip; clip.addPolygon(face.polygon);
        painter.save(); painter.setClipPath(clip); painter.setTransform(transform);
        auto texture=m_image.copy(face.uv);
        if (face.light<1 && !m_flat) {
            for(int y=0;y<texture.height();++y)for(int x=0;x<texture.width();++x){
                const auto c=texture.pixelColor(x,y);
                texture.setPixelColor(x,y,QColor(qRound(c.red()*face.light),qRound(c.green()*face.light),qRound(c.blue()*face.light),c.alpha()));
            }
        }
        painter.drawImage(QPointF(0,0),texture);
        if(m_grid){
            painter.setPen(QPen(QColor(127,127,127,90),0));
            for(int x=0;x<=face.uv.width();++x)painter.drawLine(QPointF(x,0),QPointF(x,face.uv.height()));
            for(int y=0;y<=face.uv.height();++y)painter.drawLine(QPointF(0,y),QPointF(face.uv.width(),y));
        }
        painter.restore();
    }
}

std::optional<QPair<QPoint,QRect>> LocalSkinCanvas::hit(const QPointF& position) const
{
    const auto projected=faces();
    for(auto it=projected.crbegin();it!=projected.crend();++it){
        if(!it->polygon.containsPoint(position,Qt::OddEvenFill))continue;
        QPolygonF from=it->polygon;if(from.size()==5)from.removeLast();
        const QPolygonF to{QPointF(0,0),QPointF(it->uv.width(),0),QPointF(it->uv.width(),it->uv.height()),QPointF(0,it->uv.height())};
        QTransform transform;if(!QTransform::quadToQuad(from,to,transform))continue;
        const auto p=transform.map(position);
        const QPoint pixel(it->uv.x()+qBound(0,int(std::floor(p.x())),it->uv.width()-1),it->uv.y()+qBound(0,int(std::floor(p.y())),it->uv.height()-1));
        // A visible opaque surface must not allow drawing through it onto a
        // different layer or limb. Transparent overlay texels reveal the base.
        if(it->overlay!=m_overlay){if(m_image.pixelColor(pixel).alpha()>0)return std::nullopt;continue;}
        return QPair{pixel,it->uv};
    }
    return std::nullopt;
}
std::optional<QPoint> LocalSkinCanvas::texturePixel(const QPointF& position) const
{
    const auto result=hit(position);return result?std::optional<QPoint>(result->first):std::nullopt;
}
void LocalSkinCanvas::paintAt(const QPointF& position)
{
    const auto result=hit(position);if(!result)return;
    const auto [pixel,face]=*result;
    if(m_tool==Tool::Picker){m_color=m_image.pixelColor(pixel);emit colorPicked(m_color);return;}
    auto color=m_tool==Tool::Eraser?(m_overlay?QColor(Qt::transparent):QColor("#b4b4b4")):m_color;
    if(!m_overlay && !m_flat)color.setAlpha(255);
    if(m_tool==Tool::Fill){
        const auto old=m_image.pixel(pixel);if(old==color.rgba())return;
        QVector<QPoint> queue{pixel};
        while(!queue.isEmpty()){
            const auto p=queue.takeLast();if(!face.contains(p)||m_image.pixel(p)!=old)continue;
            m_image.setPixelColor(p,color);
            queue<<p+QPoint(1,0)<<p-QPoint(1,0)<<p+QPoint(0,1)<<p-QPoint(0,1);
        }
    }else{
        const QRect brush(pixel-QPoint((m_brushSize-1)/2,(m_brushSize-1)/2),QSize(m_brushSize,m_brushSize));
        const auto target=brush.intersected(face);
        for(int y=target.top();y<=target.bottom();++y)for(int x=target.left();x<=target.right();++x)m_image.setPixelColor(x,y,color);
    }
    update();emit changed();
}
void LocalSkinCanvas::mousePressEvent(QMouseEvent* event)
{
    m_last=event->position();
    m_orbiting=event->button()==Qt::RightButton||(event->button()==Qt::LeftButton&&m_tool==Tool::Orbit);
    m_panning=event->button()==Qt::MiddleButton;
    m_painting=event->button()==Qt::LeftButton&&!m_orbiting&&hit(event->position()).has_value();
    if(m_painting){if(m_tool!=Tool::Picker)remember();paintAt(event->position());}
    event->accept();
}
void LocalSkinCanvas::mouseMoveEvent(QMouseEvent* event)
{
    const auto delta=event->position()-m_last;
    if(m_orbiting&&!m_flat){m_yaw+=delta.x()*.6;m_pitch=std::clamp(m_pitch+delta.y()*.6,-89.,89.);update();}
    if(m_panning){m_pan+=delta;update();}
    if(m_painting && m_tool!=Tool::Fill) {
        const int steps=qBound(1,int(std::ceil(std::max(std::abs(delta.x()),std::abs(delta.y())))),256);
        for(int i=1;i<=steps;++i)paintAt(m_last+delta*(qreal(i)/steps));
    }
    m_last=event->position();event->accept();
}
void LocalSkinCanvas::mouseReleaseEvent(QMouseEvent* event)
{
    m_orbiting=m_panning=m_painting=false;event->accept();
}
void LocalSkinCanvas::wheelEvent(QWheelEvent* event)
{
    m_zoom=std::clamp(m_zoom*std::pow(1.001,event->angleDelta().y()),.3,5.);update();event->accept();
}
