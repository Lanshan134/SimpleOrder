#include "ui/windows/window.h"
#include "ui/theme/appearance.h"
#include <QtWidgets>

void Window::setDragHandle(QWidget *handle) {
    handle->installEventFilter(this);
    for (auto label : handle->findChildren<QLabel *>())
        label->installEventFilter(this);
    handle->setCursor(Qt::SizeAllCursor);
}
bool Window::eventFilter(QObject *watched, QEvent *event) {
    // A press soon after a click arrives as a double click; it still starts a drag.
    if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonDblClick) {
        auto mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() == Qt::LeftButton) {
            if (beforeGeometryInteraction)
                beforeGeometryInteraction();
            dragging = true;
            dragOffset = mouse->globalPos() - frameGeometry().topLeft();
            return true;
        }
    }
    if (event->type() == QEvent::MouseMove && dragging) {
        auto mouse = static_cast<QMouseEvent *>(event);
        if (mouse->buttons() & Qt::LeftButton) {
            move(mouse->globalPos() - dragOffset);
            return true;
        }
        dragging = false;
    }
    if (event->type() == QEvent::MouseButtonRelease && dragging) {
        dragging = false;
        return true;
    }
    return QWidget::eventFilter(watched, event);
}
void Window::paintEvent(QPaintEvent *event) {
    QWidget::paintEvent(event);
    if (!customSurface)
        return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QColor border = floatingTone(this, theme::color("line"), "surfaceOpacity"),
           background = floatingTone(this, theme::color("surface"), "surfaceOpacity");
    border.setAlphaF(backgroundOpacity);
    background.setAlphaF(backgroundOpacity);
    p.setPen(QPen(border, 1));
    p.setBrush(background);
    int radius = windowFlags().testFlag(Qt::FramelessWindowHint) ? scaled(this, 10) : 0;
    p.drawRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), radius, radius);
}
void Window::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    if (onResize)
        onResize();
    if (auto grip = findChild<QSizeGrip *>()) {
        // Left below the content, so the corner of the add button stays clickable.
        grip->move(width() - scaled(this, 17), height() - scaled(this, 17));
    }
}
