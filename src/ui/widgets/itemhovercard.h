#pragma once
#include "domain/item.h"
#include <QColor>
#include <QPointer>
#include <QWidget>

class QLabel;
class QTextBrowser;

QString hoverPlanType(const Item &item);

struct HoverCardContent {
    QString name, category, notes, planType;
    QColor categoryColor;
};

// A non-activating tooltip window; only the notes area scrolls for long content.
class ItemHoverCard : public QWidget {
    QPointer<QWidget> source;
    QRect sourceRect;
    QLabel *name = nullptr, *category = nullptr, *dot = nullptr, *planType = nullptr;
    QWidget *heading = nullptr;
    QTextBrowser *notes = nullptr;
    QElapsedTimer outside;
    qreal scale = 1;

  public:
    explicit ItemHoverCard(QWidget *source);
    void showFor(const HoverCardContent &, const QPoint &position, const QRect &rowRect,
                 const QRect &availableGeometry = {});

  protected:
    void paintEvent(QPaintEvent *) override;
    bool eventFilter(QObject *, QEvent *) override;
};
