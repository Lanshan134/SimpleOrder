#pragma once
#include "domain/item.h"
#include <QApplication>
#include <QListWidget>
#include <QMouseEvent>
#include <QElapsedTimer>
#include <QPointer>
#include <QLineEdit>
#include <functional>
#include <optional>

class QMenu;
class QTimer;
class ItemHoverCard;

// 昨天, 今天 or 明天, and empty for any other day.
QString relativeDay(const QDate &date, const QDate &today);
// Relative words for the days people scan for; urgency colours today (1), overdue (2) and tomorrow (3).
QString dateMarker(const QString &iso, const QDate &today, int *urgency);

class TaskList : public QListWidget {
    Qt::MouseButton pressedButton = Qt::LeftButton;
    qreal wheelRemainder = 0;
    // A click completes or edits only when it is pressed and released in the same zone of the row.
    bool pressedCheck = false, releasedCheck = false, pressedMovable = false;
    // A press that moves past the drag distance is a drag, even where nothing can be dragged.
    bool movedPastDrag = false;
    QPoint pressedAt;
    bool inCheck(const QPoint &p) const;
    QPointer<QLineEdit> nameEditor;
    QPointer<ItemHoverCard> hoverCard;
    void beginRename(QListWidgetItem *row);
    void finishRename(bool save);
    struct FeedbackState {
        qreal fromFraction, toFraction, fromTick;
        bool completed;
        QElapsedTimer clock;
    };
    QHash<qint64, FeedbackState> planFeedbacks;
    QTimer *feedbackTimer = nullptr;

  public:
    std::function<void(qint64)> edit, contextEdit, complete, togglePin;
    std::function<void(qint64)> removeItem;
    std::function<void(qint64)> postponeItem;
    std::function<void(qint64, QDate, bool)> setHidden;
    std::function<bool(qint64, const QString &)> renameItem;
    QMenu *createItemMenu(qint64 id);
    explicit TaskList(QWidget *parent = nullptr);
    QSize sizeHint() const override;
    void snapToRows();
    void fill(const QList<Item> &items, bool headings = false);
    void setPreviewOnly(bool enabled);
    struct FeedbackFrame { qreal fraction, tick; };
    std::optional<FeedbackFrame> feedbackFrame(qint64 id) const;
    void showCompletionFeedback(const Item &before, const Item &after);
    void showActionFeedback(const QString &name, const QString &result);

  protected:
    void mousePressEvent(QMouseEvent *event) override {
        pressedButton = event->button();
        pressedCheck = inCheck(event->pos());
        pressedAt = event->pos();
        movedPastDrag = false;
        const auto row = itemAt(event->pos());
        pressedMovable = row && row->data(Qt::UserRole + 7).toBool();
        QListWidget::mousePressEvent(event);
    }
    void mouseReleaseEvent(QMouseEvent *event) override {
        releasedCheck = inCheck(event->pos());
        QListWidget::mouseReleaseEvent(event);
    }
    // The first click may already have reordered the rows; the second press must not act on another item.
    void mouseDoubleClickEvent(QMouseEvent *event) override {
        pressedButton = Qt::NoButton;
        if (property("inlineRename").toBool() && event->button() == Qt::LeftButton && !inCheck(event->pos()) &&
            !property("previewOnly").toBool())
            beginRename(itemAt(event->pos()));
        event->accept();
    }
    // Only a left press on an item with a date to move drags it to the calendar.
    void mouseMoveEvent(QMouseEvent *event) override {
        if (event->buttons() != Qt::NoButton &&
            (event->pos() - pressedAt).manhattanLength() >= QApplication::startDragDistance())
            movedPastDrag = true;
        if (event->buttons() == Qt::NoButton || (pressedButton == Qt::LeftButton && pressedMovable))
            QListWidget::mouseMoveEvent(event);
    }
    void startDrag(Qt::DropActions) override;
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void contextMenuEvent(QContextMenuEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    bool eventFilter(QObject *, QEvent *) override;
    bool viewportEvent(QEvent *) override;
};
