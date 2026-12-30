// SPDX-License-Identifier: GPL-3.0-only
#include "CatEditorDialog.h"

#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QVBoxLayout>
#include <array>

// Only the handles live above the instance view. The cat itself is still
// painted below the launcher items, with the same animation and wallpaper.
class CatHandles final : public QWidget {
   public:
    CatHandles(QWidget* viewport, CatEditorDialog* editor) : QWidget(viewport), m_editor(editor)
    {
        setObjectName("catHandles");
        setAccessibleName(editor->windowTitle());
        setGeometry(viewport->rect());
        setMouseTracking(true);
        setFocusPolicy(Qt::StrongFocus);
        setCursor(Qt::OpenHandCursor);
        viewport->installEventFilter(this);
    }

    QRectF target() const { return m_editor->m_placement.target(m_editor->m_frame, rect()); }

   protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (watched == parentWidget() && event->type() == QEvent::Resize) {
            m_dragging = false;
            setGeometry(parentWidget()->rect());
            m_editor->updateControls();
        }
        return QWidget::eventFilter(watched, event);
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        const auto box = target().adjusted(0.5, 0.5, -0.5, -0.5);
        painter.setPen(QPen(QColor(0, 0, 0, 175), 3));
        painter.drawRect(box);
        painter.setPen(QPen(Qt::white, 1, Qt::DashLine));
        painter.drawRect(box);
        painter.setRenderHint(QPainter::Antialiasing);
        for (const auto& corner : grips()) {
            painter.setPen(QPen(Qt::black, 1));
            painter.setBrush(Qt::white);
            painter.drawEllipse(corner, 5, 5);
            painter.setPen(Qt::NoPen);
            painter.setBrush(palette().highlight());
            painter.drawEllipse(corner, 3, 3);
        }
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() != Qt::LeftButton) return;
        m_dragging = true;
        m_start = event->position();
        m_corner = cornerAt(m_start);
        m_initial = m_editor->placement();
        auto box = target();
        if (m_corner < 0) {
            if (!box.contains(m_start)) {
                box.moveCenter(m_start);
                m_initial.moveTo(box.topLeft(), m_editor->m_frame, rect());
                m_editor->setPlacement(m_initial);
            }
            setCursor(Qt::ClosedHandCursor);
        }
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        if (!m_dragging || !(event->buttons() & Qt::LeftButton)) {
            updateCursor(event->position());
            return;
        }
        drag(event->position());
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (!m_dragging || event->button() != Qt::LeftButton) return;
        drag(event->position());
        m_dragging = false;
        updateCursor(event->position());
    }

    void keyPressEvent(QKeyEvent* event) override
    {
        if (event->key() == Qt::Key_Escape) {
            m_editor->reject();
            return;
        }
        const int step = event->modifiers().testFlag(Qt::ShiftModifier) ? 10 : 1;
        QPoint offset;
        switch (event->key()) {
            case Qt::Key_Left: offset.setX(-step); break;
            case Qt::Key_Right: offset.setX(step); break;
            case Qt::Key_Up: offset.setY(-step); break;
            case Qt::Key_Down: offset.setY(step); break;
            default: return;
        }
        auto placement = m_editor->placement();
        placement.moveTo(target().topLeft() + offset, m_editor->m_frame, rect());
        m_editor->setPlacement(placement);
    }

   private:
    std::array<QPointF, 4> grips() const
    {
        // Oversized packs may have all four real corners off the screen.
        // Put the grips on the visible part so zoom can be undone by dragging.
        auto box = target().intersected(QRectF(rect()));
        const auto inset = qMin(6.0, qMin(box.width(), box.height()) / 5);
        box.adjust(inset, inset, -inset, -inset);
        return { box.topLeft(), box.topRight(), box.bottomLeft(), box.bottomRight() };
    }

    int cornerAt(const QPointF& point) const
    {
        const auto corners = grips();
        for (int i = 0; i < 4; ++i)
            if ((corners[i] - point).manhattanLength() <= 11) return i;
        return -1;
    }

    void updateCursor(const QPointF& point)
    {
        const auto corner = cornerAt(point);
        if (corner >= 0) setCursor(corner == 0 || corner == 3 ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor);
        else setCursor(target().contains(point) ? Qt::OpenHandCursor : Qt::CrossCursor);
    }

    void drag(const QPointF& point)
    {
        const auto delta = point - m_start;
        auto next = m_initial;
        const auto box = m_initial.target(m_editor->m_frame, rect());
        auto origin = box.topLeft() + delta;
        if (m_corner >= 0) {
            // Project the pointer onto the diagonal; keep the opposite corner
            // fixed and preserve the proportions of the chosen scaling mode.
            const bool left = (m_corner & 1) == 0, top = (m_corner & 2) == 0;
            const QPointF diagonal(left ? -box.width() : box.width(), top ? -box.height() : box.height());
            const auto factor = 1 + QPointF::dotProduct(delta, diagonal) / QPointF::dotProduct(diagonal, diagonal);
            next.scale = qBound(CatPlacement::minScale, qRound(factor * next.scale), CatPlacement::maxScale);
            const auto size = next.target(m_editor->m_frame, rect()).size();
            origin = QPointF(left ? box.right() - size.width() : box.left(), top ? box.bottom() - size.height() : box.top());
        }
        next.moveTo(origin, m_editor->m_frame, rect());
        m_editor->setPlacement(next);
    }

    CatEditorDialog* m_editor;
    bool m_dragging = false;
    int m_corner = -1;
    QPointF m_start;
    CatPlacement m_initial;
};

CatEditorDialog::CatEditorDialog(const CatPlacement& initial, const QSize& frame, QWidget* viewport, bool alreadyVisible, QWidget* parent)
    : LivePreviewDialog(parent), m_placement(initial), m_frame(frame)
{
    setObjectName("catEditor");
    setWindowTitle(tr("Cat position and size"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(12);
    auto* hint = new QLabel(tr("Drag the cat in the main window. Drag a corner to resize it."), this);
    hint->setWordWrap(true);
    layout->addWidget(hint);

    auto* grid = new QGridLayout;
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(8);
    grid->setColumnStretch(1, 1);
    layout->addLayout(grid);
    auto* sizeLabel = new QLabel(tr("Cat size"), this);
    m_dimensions = new QLabel(this);
    m_dimensions->setObjectName("catDimensions");
    grid->addWidget(sizeLabel, 0, 0);
    grid->addWidget(m_dimensions, 0, 1, 1, 2, Qt::AlignRight);
    m_scale = new QSlider(Qt::Horizontal, this);
    m_scale->setObjectName("catScaleSlider");
    m_scale->setAccessibleName(sizeLabel->text());
    m_scale->setRange(CatPlacement::minScale, CatPlacement::maxScale);
    m_percent = new QSpinBox(this);
    m_percent->setObjectName("catScale");
    m_percent->setAccessibleName(sizeLabel->text());
    m_percent->setRange(m_scale->minimum(), m_scale->maximum());
    m_percent->setSuffix(" %");
    m_percent->setKeyboardTracking(false);
    sizeLabel->setBuddy(m_percent);
    grid->addWidget(m_scale, 1, 0, 1, 2);
    grid->addWidget(m_percent, 1, 2);
    const auto addAxis = [this, grid](int row, const QString& name, const QString& label) {
        auto* field = new QDoubleSpinBox(this);
        field->setObjectName(name);
        field->setAccessibleName(label);
        field->setRange(0, 100);
        field->setDecimals(1);
        field->setSuffix(" %");
        field->setKeyboardTracking(false);
        auto* caption = new QLabel(label, this);
        caption->setBuddy(field);
        grid->addWidget(caption, row, 0, 1, 2);
        grid->addWidget(field, row, 2);
        return field;
    };
    m_x = addAxis(2, "catPositionX", tr("Horizontal position"));
    m_y = addAxis(3, "catPositionY", tr("Vertical position"));
    auto* actions = new QHBoxLayout;
    layout->addLayout(actions);
    auto* center = new QPushButton(tr("Center cat"), this);
    center->setObjectName("centerCat");
    auto* reset = new QPushButton(tr("Reset"), this);
    reset->setObjectName("resetCat");
    actions->addWidget(center);
    actions->addWidget(reset);
    layout->addStretch();
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    auto* ok = buttons->button(QDialogButtonBox::Ok);
    ok->setText(alreadyVisible ? tr("Apply") : tr("Apply and show cat"));
    ok->setObjectName("applyCatPlacement");
    ok->setDefault(true);
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("Cancel"));
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(center, &QPushButton::clicked, this, [this] {
        auto next = m_placement;
        next.position = QPoint(CatPlacement::extent / 2, CatPlacement::extent / 2);
        setPlacement(next);
    });
    connect(reset, &QPushButton::clicked, this, [this] {
        auto next = m_placement;
        next.reset();
        setPlacement(next);
    });
    connect(m_scale, &QSlider::valueChanged, m_percent, &QSpinBox::setValue);
    const auto edit = [this] {
        auto next = m_placement;
        next.scale = m_percent->value();
        next.position = QPoint(qRound(m_x->value() * 10), qRound(m_y->value() * 10));
        setPlacement(next);
    };
    connect(m_percent, &QSpinBox::valueChanged, this, edit);
    connect(m_x, &QDoubleSpinBox::valueChanged, this, edit);
    connect(m_y, &QDoubleSpinBox::valueChanged, this, edit);

    m_handles = new CatHandles(viewport, this);
    m_handles->show();
    m_handles->raise();
    updateControls();
    resize(qMax(355, minimumSizeHint().width()), sizeHint().height());
}

CatEditorDialog::~CatEditorDialog()
{
    delete m_handles.data();
}

void CatEditorDialog::done(int result)
{
    if (m_handles) m_handles->hide();
    LivePreviewDialog::done(result);
}

void CatEditorDialog::setPlacement(const CatPlacement& placement)
{
    m_placement = placement;
    updateControls();
    emit placementChanged(m_placement);
}

void CatEditorDialog::updateControls()
{
    if (!m_handles) return;
    const QSignalBlocker scale(m_scale), percent(m_percent), x(m_x), y(m_y);
    m_scale->setValue(m_placement.scale);
    m_percent->setValue(m_placement.scale);
    m_x->setValue(m_placement.position.x() / 10.0);
    m_y->setValue(m_placement.position.y() / 10.0);
    const auto size = m_handles->target().size().toSize();
    m_dimensions->setText(tr("%1 × %2 px").arg(size.width()).arg(size.height()));
    m_x->setEnabled(size.width() != m_handles->width());
    m_y->setEnabled(size.height() != m_handles->height());
    m_handles->update();
}
