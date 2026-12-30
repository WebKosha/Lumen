// SPDX-License-Identifier: GPL-3.0-only
#include "WindowTheme.h"

#include <QApplication>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayout>
#include <QMouseEvent>
#include <QPointer>
#include <QPainter>
#include <QTimer>
#include <QToolButton>
#include <QWidget>
#include <QWindow>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <dwmapi.h>
#endif

namespace {
bool isAuxiliary(const QWidget* window)
{
    return window && (window->windowType() == Qt::Dialog || window->windowType() == Qt::Sheet || window->windowType() == Qt::Tool);
}

// DWM couples its native caption and its shadow. Disabling that shadow alone
// falls back to an unthemed legacy caption on Windows. Auxiliary dialogs use
// this small themed caption instead; the main launcher keeps its native chrome.
class DialogTitleBar final : public QFrame {
   public:
    explicit DialogTitleBar(QWidget* owner) : QFrame(owner), m_owner(owner)
    {
        setObjectName("lumenDialogTitleBar");
        auto* row = new QHBoxLayout(this);
        row->setContentsMargins(8, 3, 4, 3);
        row->setSpacing(6);
        auto* icon = new QLabel(this);
        icon->setPixmap(QIcon(":/branding/lumen.png").pixmap(16, 16));
        icon->setFixedSize(16, 16);
        icon->setAttribute(Qt::WA_TransparentForMouseEvents);
        row->addWidget(icon);
        m_title = new QLabel(this);
        m_title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        m_title->setAttribute(Qt::WA_TransparentForMouseEvents);
        row->addWidget(m_title, 1);
        if (owner->windowFlags().testFlag(Qt::WindowMinimizeButtonHint)) {
            auto* minimize = new QToolButton(this);
            minimize->setText(QStringLiteral("−"));
            connect(minimize, &QToolButton::clicked, owner, &QWidget::showMinimized);
            row->addWidget(minimize);
        }
        m_canMaximize = owner->windowFlags().testFlag(Qt::WindowMaximizeButtonHint);
        if (m_canMaximize) {
            auto* maximize = new QToolButton(this);
            maximize->setText(QStringLiteral("□"));
            connect(maximize, &QToolButton::clicked, owner, [owner] {
                owner->isMaximized() ? owner->showNormal() : owner->showMaximized();
            });
            row->addWidget(maximize);
        }
        m_close = new QToolButton(this);
        m_close->setObjectName("lumenDialogClose");
        m_close->setText(QStringLiteral("×"));
        m_close->setAutoRaise(true);
        m_close->setFocusPolicy(Qt::NoFocus);
        m_close->setMinimumSize(28, 26);
        connect(m_close, &QToolButton::clicked, owner, &QWidget::close);
        row->addWidget(m_close);
        owner->installEventFilter(this);
        updateTitle();
    }

   protected:
    bool eventFilter(QObject* object, QEvent* event) override
    {
        if (event->type() == QEvent::WindowTitleChange || event->type() == QEvent::WindowStateChange)
            updateTitle();
        return QFrame::eventFilter(object, event);
    }
    void resizeEvent(QResizeEvent* event) override
    {
        QFrame::resizeEvent(event);
        updateTitle();
    }
    void changeEvent(QEvent* event) override
    {
        if (event->type() == QEvent::LanguageChange || event->type() == QEvent::FontChange)
            updateTitle();
        QFrame::changeEvent(event);
    }
    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && m_owner && m_owner->windowHandle()) {
            m_owner->windowHandle()->startSystemMove();
            event->accept();
            return;
        }
        QFrame::mousePressEvent(event);
    }
    void mouseDoubleClickEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && m_canMaximize && m_owner) {
            m_owner->isMaximized() ? m_owner->showNormal() : m_owner->showMaximized();
            return;
        }
        QFrame::mouseDoubleClickEvent(event);
    }

   private:
    void updateTitle()
    {
        if (!m_owner || !m_title || !m_close)
            return;
        m_title->setText(m_title->fontMetrics().elidedText(m_owner->windowTitle(), Qt::ElideRight, m_title->width()));
        m_title->setToolTip(m_owner->windowTitle());
        m_close->setToolTip(QCoreApplication::translate("QPlatformTheme", "Close"));
        m_close->setAccessibleName(m_close->toolTip());
    }
    QPointer<QWidget> m_owner;
    QLabel* m_title = nullptr;
    QToolButton* m_close = nullptr;
    bool m_canMaximize = false;
};

// A layout menu bar occupies the full top edge, on top of the QDialog QSS
// border. Paint one mouse-transparent outline over the entire client area
// instead, so the caption cannot erase the top and upper side edges.
class DialogOutline final : public QWidget {
   public:
    explicit DialogOutline(QWidget* owner) : QWidget(owner)
    {
        setObjectName("lumenDialogOutline");
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
        setFocusPolicy(Qt::NoFocus);
        owner->installEventFilter(this);
        setGeometry(owner->rect());
        show();
        raise();
    }
    void setColor(const QColor& color) { m_color = color; update(); }

   protected:
    bool eventFilter(QObject* owner, QEvent* event) override
    {
        if (event->type() == QEvent::Resize || event->type() == QEvent::Show) {
            setGeometry(static_cast<QWidget*>(owner)->rect());
            raise();
        }
        return false;
    }
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setPen(m_color);
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(rect().adjusted(0, 0, -1, -1));
    }

   private:
    QColor m_color{ "#292929" };
};

void prepareAuxiliary(QWidget* window)
{
    if (!isAuxiliary(window) || window->property("lumenAuxiliaryChrome").toBool() || !window->layout() || window->isVisible())
        return;
    window->setProperty("lumenAuxiliaryChrome", true);
    window->setWindowFlags(window->windowFlags() | Qt::NoDropShadowWindowHint | Qt::FramelessWindowHint);
    window->setMouseTracking(true);
    window->setContentsMargins(1, 1, 1, 1);
    window->layout()->setMenuBar(new DialogTitleBar(window));
    new DialogOutline(window);
}

bool handleAuxiliaryResize(QWidget* receiver, QEvent* event)
{
    if (!receiver || (event->type() != QEvent::MouseMove && event->type() != QEvent::MouseButtonPress))
        return false;
    auto* window = receiver->window();
    if (!window->property("lumenAuxiliaryChrome").toBool() || window->isMaximized())
        return false;
    auto* mouse = static_cast<QMouseEvent*>(event);
    const auto point = receiver->mapTo(window, mouse->position().toPoint());
    Qt::Edges edges;
    if (window->minimumWidth() != window->maximumWidth()) {
        if (point.x() < 5) edges |= Qt::LeftEdge;
        if (point.x() >= window->width() - 5) edges |= Qt::RightEdge;
    }
    if (window->minimumHeight() != window->maximumHeight()) {
        if (point.y() < 5) edges |= Qt::TopEdge;
        if (point.y() >= window->height() - 5) edges |= Qt::BottomEdge;
    }
    if (event->type() == QEvent::MouseMove) {
        if (edges) {
            const bool horizontal = edges.testFlag(Qt::LeftEdge) || edges.testFlag(Qt::RightEdge);
            const bool vertical = edges.testFlag(Qt::TopEdge) || edges.testFlag(Qt::BottomEdge);
            const bool diagonal = edges.testFlag(Qt::LeftEdge) == edges.testFlag(Qt::TopEdge);
            window->setCursor(horizontal && vertical ? (diagonal ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor) :
                              horizontal ? Qt::SizeHorCursor : Qt::SizeVerCursor);
            window->setProperty("lumenResizeCursor", true);
        } else if (window->property("lumenResizeCursor").toBool()) {
            window->unsetCursor();
            window->setProperty("lumenResizeCursor", false);
        }
    } else if (edges && mouse->button() == Qt::LeftButton && window->windowHandle()) {
        return window->windowHandle()->startSystemResize(edges);
    }
    return false;
}
}

WindowTheme::WindowTheme(QObject* parent) : QObject(parent)
{
    qApp->installEventFilter(this);
}

void WindowTheme::setColors(const QColor& background, const QColor& foreground, const QColor& border)
{
    m_background = background;
    m_foreground = foreground;
    m_border = border;
    for (auto* window : QApplication::topLevelWidgets())
        applyTo(window);
}

bool WindowTheme::applyTo(QWidget* window) const
{
    if (!window)
        return false;
    const bool auxiliary = window->property("lumenAuxiliaryChrome").toBool();
    if (auxiliary) {
        // Style the application-drawn caption before an HWND exists. It never
        // reads a Windows accent, native caption color or system palette.
        if (auto* titleBar = window->findChild<QFrame*>("lumenDialogTitleBar", Qt::FindDirectChildrenOnly)) {
            titleBar->setStyleSheet(QStringLiteral(
                "QFrame#lumenDialogTitleBar { background: %1; border: none; }"
                "QFrame#lumenDialogTitleBar QLabel { color: %2; background: transparent; border: none; }"
                "QFrame#lumenDialogTitleBar QToolButton { color: %2; background: transparent; border: none; padding: 3px 7px; }"
                "QFrame#lumenDialogTitleBar QToolButton:hover { background: %3; }")
                .arg(m_background.name(), m_foreground.name(), m_border.name()));
        }
        if (auto* outline = window->findChild<QWidget*>("lumenDialogOutline", Qt::FindDirectChildrenOnly)) {
            outline->setGeometry(window->rect());
            outline->raise();
            static_cast<DialogOutline*>(outline)->setColor(m_border);
        }
    }
#ifdef Q_OS_WIN
    if (QGuiApplication::platformName() != "windows" || !window->isWindow() || !window->internalWinId() ||
        window->windowType() == Qt::Popup || window->windowType() == Qt::ToolTip)
        return false;
    const auto hwnd = reinterpret_cast<HWND>(window->internalWinId());
    if (auxiliary) {
        // There is no native caption to color. Windows only provides move and
        // resize behavior; both the caption and outline are painted by Lumen.
        const DWMNCRENDERINGPOLICY rendering = DWMNCRP_DISABLED;
        return SUCCEEDED(DwmSetWindowAttribute(hwnd, DWMWA_NCRENDERING_POLICY, &rendering, sizeof(rendering)));
    }
    const BOOL dark = m_background.lightness() < 128;
    const COLORREF caption = RGB(m_background.red(), m_background.green(), m_background.blue());
    const COLORREF text = RGB(m_foreground.red(), m_foreground.green(), m_foreground.blue());
    const COLORREF border = RGB(m_border.red(), m_border.green(), m_border.blue());
    // 20 is supported on Windows 10; explicit caption/text/border on Windows 11.
    DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
    const auto captionResult = DwmSetWindowAttribute(hwnd, 35, &caption, sizeof(caption));
    const auto textResult = DwmSetWindowAttribute(hwnd, 36, &text, sizeof(text));
    const auto borderResult = DwmSetWindowAttribute(hwnd, 34, &border, sizeof(border));
    // Keep the large/application icon backed for Explorer and the taskbar,
    // but use an independent transparent glyph in the small native caption.
    const int size = qRound(16 * window->devicePixelRatioF());
    const auto captionIcon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(2),
        IMAGE_ICON, size, size, LR_SHARED));
    if (captionIcon)
        SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(captionIcon));
    return SUCCEEDED(captionResult) && SUCCEEDED(textResult) && SUCCEEDED(borderResult);
#else
    Q_UNUSED(window)
    return false;
#endif
}

bool WindowTheme::eventFilter(QObject* object, QEvent* event)
{
    if (event->type() == QEvent::Polish) {
        auto* window = qobject_cast<QWidget*>(object);
        if (window && window->isWindow() && window->windowType() != Qt::Window && !window->isVisible()) {
            window->setWindowFlag(Qt::NoDropShadowWindowHint, true);
            if (QGuiApplication::platformName() == "windows") {
                prepareAuxiliary(window);
                applyTo(window);
            }
        }
    }
    if (handleAuxiliaryResize(qobject_cast<QWidget*>(object), event))
        return true;
    if (event->type() == QEvent::Show || event->type() == QEvent::WinIdChange ||
        event->type() == QEvent::WindowActivate || event->type() == QEvent::WindowDeactivate ||
        event->type() == QEvent::ApplicationPaletteChange || event->type() == QEvent::WindowIconChange ||
        event->type() == QEvent::ThemeChange) {
        auto* window = qobject_cast<QWidget*>(object);
        if (window && window->isWindow() && !window->property("lumenChromePending").toBool()) {
            window->setProperty("lumenChromePending", true);
            QTimer::singleShot(0, this, [this, window = QPointer<QWidget>(window)] {
                if (window) {
                    window->setProperty("lumenChromePending", false);
                    applyTo(window);
                }
            });
        }
    }
    return QObject::eventFilter(object, event);
}
