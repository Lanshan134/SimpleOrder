#include "ui/widgets/tasklist.h"
#include "ui/widgets/itemhovercard.h"
#include "ui/theme/appearance.h"
#include <QtWidgets>

namespace {
// Attached to the window rather than a row, so the result survives sorting, filtering and hidden completed rows.
class PlanFeedbackToast : public QWidget {
    QString message;
    QFont messageFont;
    QVariantAnimation fade;
    qreal opacity = 0;
    void place() {
        const qreal scale = widgetScale(parentWidget());
        QFont text = parentWidget()->font();
        text.setPixelSize(qRound(12 * scale));
        messageFont = text;
        setFont(text);
        const int width = qMin(parentWidget()->width() - qRound(24 * scale),
                               QFontMetrics(text).horizontalAdvance(message) + qRound(28 * scale));
        resize(qMax(1, width), qRound(32 * scale));
        move((parentWidget()->width() - width) / 2,
             qMax(0, parentWidget()->height() - qRound(86 * scale)));
    }
  public:
    explicit PlanFeedbackToast(QWidget *window) : QWidget(window), fade(this) {
        setObjectName("planFeedbackToast");
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setFocusPolicy(Qt::NoFocus);
        window->installEventFilter(this);
        fade.setDuration(1200);
        fade.setStartValue(0.0);
        fade.setEndValue(1.0);
        connect(&fade, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
            const qreal t = value.toReal();
            opacity = t < .1 ? t / .1 : t > .75 ? (1 - t) / .25 : 1;
            update();
        });
        connect(&fade, &QVariantAnimation::finished, this, &QWidget::hide);
        hide();
    }
    void announce(const QString &text) {
        fade.stop();
        message = text;
        setAccessibleName(text);
        setToolTip(text);
        place();
        opacity = 0;
        show();
        raise();
        fade.start();
        QAccessibleEvent alert(this, QAccessible::Alert);
        QAccessible::updateAccessibility(&alert);
    }
    void dismiss() {
        fade.stop();
        hide();
    }
  protected:
    bool eventFilter(QObject *, QEvent *event) override {
        if (event->type() == QEvent::Resize)
            place();
        return false;
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setFont(messageFont);
        p.setRenderHint(QPainter::Antialiasing);
        p.setOpacity(opacity);
        const qreal scale = widgetScale(parentWidget());
        p.setBrush(floatingTone(parentWidget(), theme::color("surface"), "surfaceOpacity"));
        p.setPen(QPen(floatingTone(parentWidget(), theme::color("line-strong"), "foregroundOpacity"), scale));
        p.drawRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), 8 * scale, 8 * scale);
        p.setPen(floatingTone(parentWidget(), theme::color("ink"), "foregroundOpacity"));
        p.drawText(rect().adjusted(qRound(12 * scale), 0, -qRound(12 * scale), 0), Qt::AlignCenter,
                   QFontMetrics(messageFont).elidedText(message, Qt::ElideRight, width() - qRound(24 * scale)));
    }
};
// Stacked floating lists keep a hidden scrollbar's width free so their check columns line up.
int checkInset(const QWidget *widget) {
    auto list = qobject_cast<const QAbstractScrollArea *>(widget);
    if (!list || !list->property("alignChecks").toBool() || list->verticalScrollBar()->isVisibleTo(list))
        return 0;
    return list->verticalScrollBar()->sizeHint().width();
}
class RowDelegate : public QStyledItemDelegate {
  public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &) const override {
        return QSize(scaled(option.widget, 220), scaled(option.widget, ROW_HEIGHT));
    }
    void paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &idx) const override {
        p->save();
        const qreal scale = widgetScale(opt.widget);
        p->scale(scale, scale);
        p->setRenderHint(QPainter::Antialiasing);
        QRect r = QRect(qRound(opt.rect.x() / scale), qRound(opt.rect.y() / scale),
                        qRound(opt.rect.width() / scale), qRound(opt.rect.height() / scale))
                      .adjusted(2, 1, -2, -1);
        QFont baseFont = opt.font;
        if (baseFont.pixelSize() > 0)
            baseFont.setPixelSize(qMax(1, qRound(baseFont.pixelSize() / scale)));
        else
            baseFont.setPointSizeF(baseFont.pointSizeF() / scale);
        p->setFont(baseFont);
        const int right = r.right() - qRound(checkInset(opt.widget) / scale);
        QString detail = idx.data(Qt::UserRole + 4).toString();
        if (!idx.data(Qt::UserRole).toLongLong()) {
            QFont head = baseFont;
            head.setPixelSize(13);
            head.setWeight(QFont::DemiBold);
            p->setFont(head);
            p->setPen(foregroundColor(opt.widget, theme::color("ink-muted")));
            const QRect area = r.adjusted(6, 6, 0, 0);
            p->drawText(area, Qt::AlignVCenter, idx.data().toString());
            p->drawText(QRect(area.left(), area.top(), right - area.left() - 6, area.height()),
                        Qt::AlignVCenter | Qt::AlignRight, detail);
            p->restore();
            return;
        }
        p->setPen(Qt::NoPen);
        if (opt.state & QStyle::State_Selected) {
            p->setBrush(surfaceColor(opt.widget, theme::color("selection"), "surfaceOpacity"));
            p->drawRoundedRect(r, 6, 6);
        } else if (opt.state & QStyle::State_MouseOver) {
            p->setBrush(surfaceColor(opt.widget, theme::color("row-hover"), "surfaceOpacity"));
            p->drawRoundedRect(r, 6, 6);
        }
        bool plan = idx.data(Qt::UserRole + 2).toBool(), done = idx.data(Qt::UserRole + 3).toBool();
        const auto list = dynamic_cast<const TaskList *>(opt.widget);
        const auto feedback = list ? list->feedbackFrame(idx.data(Qt::UserRole).toLongLong())
                                   : std::optional<TaskList::FeedbackFrame>();
        const QRectF check(r.left() + 6, r.center().y() - 9, 18, 18);
        if (!plan) {
            const QColor circle = foregroundColor(opt.widget, theme::color(done ? "accent" : "control-border"));
            p->setPen(QPen(circle, 1.5));
            p->setBrush(done ? circle : surfaceColor(opt.widget, theme::color("surface"), "surfaceOpacity"));
            p->drawEllipse(check.adjusted(.75, .75, -.75, -.75));
            if (done) {
                const QPointF centre = check.center();
                const QPointF tick[] = {centre + QPointF(-4, 0), centre + QPointF(-1, 3), centre + QPointF(4, -3)};
                p->setPen(QPen(foregroundColor(opt.widget, Qt::white), 1.8, Qt::SolidLine, Qt::RoundCap,
                               Qt::RoundJoin));
                p->drawPolyline(tick, 3);
            }
        } else {
            const int goal = plan ? qMax(1, idx.data(Qt::UserRole + 9).toInt()) : 1;
            const qreal fraction = feedback ? feedback->fraction : plan
                ? qBound(0.0, idx.data(Qt::UserRole + 8).toDouble() / goal, 1.0) : done ? 1.0 : 0.0;
            const int segments = goal <= 12 ? goal : 1;
            const qreal sweep = 360.0 / segments, gap = segments > 1 ? 7.0 : 0.0;
            const QRectF ring = check.adjusted(1.5, 1.5, -1.5, -1.5);
            p->setBrush(Qt::NoBrush);
            for (int segment = 0; segment < segments; ++segment) {
                const qreal start = 90 - segment * sweep - gap / 2;
                p->setPen(QPen(foregroundColor(opt.widget, theme::color("control-border")), 3.0,
                               Qt::SolidLine, Qt::FlatCap));
                p->drawArc(ring, qRound(start * 16), -qRound((sweep - gap) * 16));
                const qreal filled = qBound(0.0, fraction * segments - segment, 1.0);
                if (filled > 0) {
                    p->setPen(QPen(foregroundColor(opt.widget, theme::color("accent")), 3.0,
                                   Qt::SolidLine, Qt::FlatCap));
                    p->drawArc(ring, qRound(start * 16), -qRound((sweep - gap) * filled * 16));
                }
            }
            const qreal tickAmount = feedback ? feedback->tick : done ? 1.0 : 0.0;
            if (tickAmount > 0) {
                const QPointF centre = check.center();
                const QPointF tick[] = {centre + QPointF(-4, 0), centre + QPointF(-1, 3), centre + QPointF(4, -3)};
                p->setPen(QPen(foregroundColor(opt.widget, theme::color("accent")), 1.8, Qt::SolidLine, Qt::RoundCap,
                               Qt::RoundJoin));
                const qreal draw = tickAmount;
                if (draw > 0) {
                    const qreal first = qMin(1.0, draw / .4), second = qMax(0.0, (draw - .4) / .6);
                    p->drawLine(tick[0], tick[0] + (tick[1] - tick[0]) * first);
                    if (second > 0)
                        p->drawLine(tick[1], tick[1] + (tick[2] - tick[1]) * second);
                }
            }
        }
        // Done rows fade the dot only; strikethrough and a lighter tone carry the state at readable contrast.
        const QColor c = foregroundColor(opt.widget, idx.data(Qt::UserRole + 1).value<QColor>());
        p->setOpacity(done ? 0.62 : 1.0);
        p->setPen(QPen(c, 1.5));
        p->setBrush(plan ? QBrush(Qt::NoBrush) : QBrush(c));
        p->drawEllipse(QPointF(right - 9, r.center().y()), 3.5, 3.5);
        p->setOpacity(1.0);
        QFont small = baseFont;
        small.setPixelSize(12);
        p->setFont(small);
        int dw = qMin(130, QFontMetrics(small).horizontalAdvance(detail));
        const int urgency = done ? 0 : idx.data(Qt::UserRole + 6).toInt();
        p->setPen(foregroundColor(opt.widget, theme::color(urgency == 3   ? "tomorrow"
                                                           : urgency == 2 ? "danger"
                                                           : urgency == 1 ? "accent-ink"
                                                                          : "ink-muted")));
        p->drawText(QRect(right - dw - 20, r.top(), dw, r.height()), Qt::AlignVCenter | Qt::AlignRight, detail);
        QFont main = baseFont;
        main.setStrikeOut(done);
        p->setFont(main);
        p->setPen(foregroundColor(opt.widget, theme::color(done ? "ink-muted" : "ink")));
        QRect text = r.adjusted(32, 0, right - r.right() - dw - 28, 0);
        p->drawText(
            text, Qt::AlignVCenter,
            QFontMetrics(main).elidedText(idx.data().toString(), Qt::ElideRight, qMax(0, text.width())));
        // QListWidget's own focus rect is disabled in style.qss; draw one that meets 3:1.
        if ((opt.state & QStyle::State_HasFocus) && opt.widget && opt.widget->hasFocus()) {
            p->setPen(QPen(theme::color("focus"), 2));
            p->setBrush(Qt::NoBrush);
            p->drawRoundedRect(QRectF(r).adjusted(1, 1, -1, -1), 5, 5);
        }
        p->restore();
    }
};
}

QString relativeDay(const QDate &date, const QDate &today) {
    return date == today               ? QString("今天")
           : date == today.addDays(1)  ? QString("明天")
           : date == today.addDays(-1) ? QString("昨天")
                                       : QString();
}
QString dateMarker(const QString &iso, const QDate &today, int *urgency) {
    const QDate date = QDate::fromString(iso, Qt::ISODate);
    *urgency = !date.isValid() ? 0 : date < today ? 2 : date == today ? 1 : date == today.addDays(1) ? 3 : 0;
    const QString word = relativeDay(date, today);
    if (!word.isEmpty())
        return word;
    return date.isValid() && date.year() != today.year() ? iso : iso.mid(5);
}

TaskList::TaskList(QWidget *parent) : QListWidget(parent) {
    feedbackTimer = new QTimer(this);
    feedbackTimer->setInterval(16);
    connect(feedbackTimer, &QTimer::timeout, this, [this] {
        QSet<qint64> changed;
        for (auto it = planFeedbacks.begin(); it != planFeedbacks.end();) {
            changed.insert(it.key());
            if (it->clock.elapsed() >= 300)
                it = planFeedbacks.erase(it);
            else
                ++it;
        }
        for (int n = 0; n < count(); ++n)
            if (changed.contains(item(n)->data(Qt::UserRole).toLongLong()))
                viewport()->update(visualItemRect(item(n)).adjusted(-4, -4, 4, 4));
        if (planFeedbacks.isEmpty())
            feedbackTimer->stop();
    });
    setItemDelegate(new RowDelegate(this));
    setMouseTracking(true);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    verticalScrollBar()->setSingleStep(ROW_HEIGHT);
    setDragEnabled(true);
    setDragDropMode(QAbstractItemView::DragOnly);
    setFrameShape(QFrame::NoFrame);
    setMinimumWidth(260);
    setAccessibleName("事项列表");
    setAccessibleDescription("回车编辑，空格完成或记录一次进度，菜单键打开更多操作");
    connect(this, &QListWidget::itemClicked, this, [this](QListWidgetItem *i) {
        if (pressedButton != Qt::LeftButton)
            return;
        auto id = i->data(Qt::UserRole).toLongLong();
        if (!id || pressedCheck != releasedCheck || movedPastDrag)
            return;
        if (pressedCheck) {
            // A mouse completion leaves no keyboard position behind, as before.
            setCurrentRow(-1);
            if (complete && !property("previewOnly").toBool())
                complete(id);
        } else if (edit && !property("inlineRename").toBool())
            edit(id);
    });
    connect(this, &QListWidget::itemActivated, this, [this](QListWidgetItem *i) {
        if (property("inlineRename").toBool())
            return;
        if (edit && i->data(Qt::UserRole).toLongLong())
            edit(i->data(Qt::UserRole).toLongLong());
    });
}
void TaskList::beginRename(QListWidgetItem *row) {
    if (!row || !row->data(Qt::UserRole).toLongLong())
        return;
    finishRename(false);
    auto input = new QLineEdit(viewport());
    nameEditor = input;
    input->setObjectName("inlineItemName");
    input->setProperty("itemId", row->data(Qt::UserRole));
    input->setProperty("originalName", row->text());
    input->setAccessibleName("事项名称");
    input->setMaxLength(1000);
    input->setText(row->text());
    input->setFont(font());
    const int detailWidth = qMin(scaled(this, 130), QFontMetrics(font()).horizontalAdvance(row->data(Qt::UserRole + 4).toString()));
    input->setGeometry(visualItemRect(row).adjusted(scaled(this, 32), 0,
                                                  -detailWidth - scaled(this, 28) - checkInset(this), 0));
    input->installEventFilter(this);
    input->show();
    input->setFocus();
    input->selectAll();
}
void TaskList::finishRename(bool save) {
    if (!nameEditor)
        return;
    auto input = nameEditor.data();
    const auto name = input->text().trimmed();
    if (save && name.isEmpty())
        return;
    const auto id = input->property("itemId").toLongLong();
    const bool changed = name != input->property("originalName").toString();
    nameEditor.clear();
    input->removeEventFilter(this);
    input->hide();
    input->deleteLater();
    if (save && changed && renameItem)
        renameItem(id, name);
}
bool TaskList::eventFilter(QObject *watched, QEvent *event) {
    if (watched == nameEditor) {
        if (event->type() == QEvent::InputMethod)
            nameEditor->setProperty("composing", !static_cast<QInputMethodEvent *>(event)->preeditString().isEmpty());
        if (event->type() == QEvent::KeyPress) {
            auto key = static_cast<QKeyEvent *>(event);
            if (key->key() == Qt::Key_Escape || key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
                if (nameEditor->property("composing").toBool())
                    return QListWidget::eventFilter(watched, event);
                finishRename(key->key() != Qt::Key_Escape);
                return true;
            }
        } else if (event->type() == QEvent::FocusOut) {
            // Clicking away cancels; only Enter writes the new name.
            finishRename(false);
        }
    }
    return QListWidget::eventFilter(watched, event);
}
bool TaskList::viewportEvent(QEvent *event) {
    if (event->type() != QEvent::ToolTip || !property("itemHoverCards").toBool())
        return QListWidget::viewportEvent(event);
    auto help = static_cast<QHelpEvent *>(event);
    auto row = itemAt(help->pos());
    QToolTip::hideText();
    if (!row || !row->data(Qt::UserRole).toLongLong() || nameEditor) {
        if (hoverCard)
            hoverCard->hide();
        event->accept();
        return true;
    }
    if (!hoverCard)
        hoverCard = new ItemHoverCard(viewport());
    const auto group = row->data(Qt::UserRole + 15).toString();
    const QRect rowRect(viewport()->mapToGlobal(visualItemRect(row).topLeft()), visualItemRect(row).size());
    hoverCard->showFor({row->text(), groupName(group), row->data(Qt::UserRole + 13).toString(),
                       row->data(Qt::UserRole + 14).toString(), groupColor(group)}, help->globalPos(), rowRect);
    event->accept();
    return true;
}
bool TaskList::inCheck(const QPoint &p) const {
    return p.x() < scaled(this, 30);
}
std::optional<TaskList::FeedbackFrame> TaskList::feedbackFrame(qint64 id) const {
    const auto found = planFeedbacks.constFind(id);
    if (found == planFeedbacks.cend() || found->clock.elapsed() >= 300)
        return {};
    const qreal elapsed = found->clock.elapsed();
    const qreal t = QEasingCurve(QEasingCurve::OutCubic).valueForProgress(qMin(1.0, elapsed / 180));
    const qreal fraction = found->fromFraction + (found->toFraction - found->fromFraction) * t;
    const qreal tick = found->completed
        ? found->fromTick + (1 - found->fromTick) * qBound(0.0, (elapsed - 180) / 120, 1.0)
        : found->fromTick * (1 - t);
    return FeedbackFrame{qBound(0.0, fraction, 1.0), tick};
}
void TaskList::showCompletionFeedback(const Item &before, const Item &after) {
    if (property("previewOnly").toBool() ||
        (before.progress == after.progress && before.done == after.done))
        return;
    const auto current = feedbackFrame(after.id);
    const bool plan = after.type == "plan";
    const auto fraction = [plan](const Item &i) {
        return plan ? qBound(0.0, qreal(i.progress) / qMax(1, i.target), 1.0) : i.done ? 1.0 : 0.0;
    };
    FeedbackState state{current ? current->fraction : fraction(before), fraction(after),
                         current ? current->tick : before.done ? 1.0 : 0.0, after.done, {}};
    state.clock.start();
    planFeedbacks.insert(after.id, state);
    feedbackTimer->start();
    viewport()->update();
    auto owner = window();
    auto toast = dynamic_cast<PlanFeedbackToast *>(owner->findChild<QWidget *>("planFeedbackToast", Qt::FindDirectChildrenOnly));
    if (toast)
        toast->dismiss();
    // A visible row gives feedback in place. Only fall back to text when that row moved out of sight.
    for (int n = 0; n < count(); ++n)
        if (item(n)->data(Qt::UserRole).toLongLong() == after.id && isVisibleTo(owner) &&
            visualItemRect(item(n)).intersects(viewport()->rect()))
            return;
    QString result;
    if (!plan)
        result = after.done ? "已完成" : "已取消完成";
    else if (before.done && !after.done)
        result = QString("已重置 · %1/%2").arg(after.progress).arg(after.target);
    else if (!after.done)
        result = QString("已记录 · %1/%2").arg(after.progress).arg(after.target);
    else {
        const auto kind = after.rule.value("kind").toString();
        result = kind == "quota" ? "本周期已完成" : kind == "total" ? "目标已达成" : "本次已完成";
        result += QString(" · %1/%2").arg(after.progress).arg(after.target);
    }
    showActionFeedback(after.title, result);
}
void TaskList::showActionFeedback(const QString &title, const QString &result) {
    if (property("previewOnly").toBool())
        return;
    auto owner = window();
    auto toast = dynamic_cast<PlanFeedbackToast *>(owner->findChild<QWidget *>("planFeedbackToast", Qt::FindDirectChildrenOnly));
    if (!toast)
        toast = new PlanFeedbackToast(owner);
    const QString name = QFontMetrics(toast->font()).elidedText(title, Qt::ElideRight,
                                                               qRound(120 * widgetScale(owner)));
    toast->announce(name + " · " + result);
}
void TaskList::fill(const QList<Item> &items, bool headings) {
    if (hoverCard)
        hoverCard->hide();
    finishRename(false);
    QSignalBlocker block(this);
    // Refilling keeps the keyboard position: the same item, or the nearest item row if it has gone.
    const qint64 currentId = currentItem() ? currentItem()->data(Qt::UserRole).toLongLong() : 0;
    const int currentIndex = currentRow();
    const bool currentSelected = currentItem() && currentItem()->isSelected();
    clear();
    int last = -1;
    const QDate today = QDate::currentDate();
    const auto sectionOf = [](const Item &i) { return i.done ? 3 : i.pinned ? 0 : i.type == "task" ? 1 : 2; };
    QHash<int, int> sectionCounts;
    if (headings)
        for (const auto &i : items)
            ++sectionCounts[sectionOf(i)];
    for (const auto &i : items) {
        int section = sectionOf(i);
        if (headings && section != last) {
            auto h = new QListWidgetItem(QStringList{"置顶", "任务", "计划", "已完成"}[section], this);
            h->setData(Qt::AccessibleTextRole,
                       QString("分组：%1，%2 项").arg(h->text()).arg(sectionCounts.value(section)));
            h->setData(Qt::UserRole + 4, QString::number(sectionCounts.value(section)));
            h->setFlags(Qt::NoItemFlags);
            last = section;
        }
        auto row = new QListWidgetItem(i.title, this);
        row->setData(Qt::UserRole, i.id);
        row->setData(Qt::UserRole + 1, groupColor(i.group));
        row->setData(Qt::UserRole + 2, i.type == "plan");
        row->setData(Qt::UserRole + 3, i.done);
        row->setData(Qt::UserRole + 5, i.pinned);
        row->setData(Qt::UserRole + 7, reschedulable(i));
        row->setData(Qt::UserRole + 8, i.progress);
        row->setData(Qt::UserRole + 9, i.target);
        row->setData(Qt::UserRole + 11, i.completedHidden);
        row->setData(Qt::UserRole + 12, i.type == "plan" && !i.rule.isEmpty());
        row->setData(Qt::UserRole + 10, i.type == "task" && !i.done &&
                                           QDate::fromString(i.date, Qt::ISODate).isValid());
        row->setData(Qt::UserRole + 13, i.notes);
        row->setData(Qt::UserRole + 14, hoverPlanType(i));
        row->setData(Qt::UserRole + 15, i.group);
        bool dates = !property("showDates").isValid() || property("showDates").toBool();
        bool times = !property("showTimes").isValid() || property("showTimes").toBool();
        bool counts = !property("showProgress").isValid() || property("showProgress").toBool();
        QString marker;
        int urgency = 0;
        if (i.type == "plan") {
            if (counts)
                marker = QString("%1/%2").arg(i.progress).arg(i.target);
        } else {
            // A list for one chosen day already says which day it is.
            if (dates && !i.date.isEmpty() && !property("dayList").toBool())
                marker = dateMarker(i.date, today, &urgency);
            if (times && !i.time.isEmpty())
                marker += (marker.isEmpty() ? QString() : " ") + i.time;
        }
        row->setData(Qt::UserRole + 4, marker);
        row->setData(Qt::UserRole + 6, urgency);
        // The checkbox, dot and marker are painted; spell out their state for assistive technology.
        QStringList spoken{i.title,
                           i.type == "plan" ? QString("计划，进度 %1/%2%3")
                                                  .arg(i.progress)
                                                  .arg(i.target)
                                                  .arg(i.done ? "，已达标" : "")
                                            : QString(i.done ? "任务，已完成" : "任务，未完成")};
        if (i.pinned)
            spoken << "置顶";
        if (i.completedHidden)
            spoken << "已手动隐藏";
        if (i.type != "plan" && !i.date.isEmpty())
            spoken << i.date + (i.time.isEmpty() ? QString() : " " + i.time);
        spoken << groupName(i.group);
        row->setData(Qt::AccessibleTextRole, spoken.join("，"));
        row->setToolTip(i.title + "\n" + groupName(i.group) + " · " + (i.date.isEmpty() ? "未安排" : i.date) +
                        (i.time.isEmpty() ? QString() : " " + i.time) + "\n" +
                        (i.type == "plan" ? "点击圆圈记录进度；达标后完成" : "点击圆圈切换完成") +
                        (reschedulable(i) ? "\n拖到日历可改期" : ""));
    }
    if (currentIndex >= 0) {
        int restore = -1;
        for (int n = 0; n < count() && restore < 0; ++n)
            if (currentId && item(n)->data(Qt::UserRole).toLongLong() == currentId)
                restore = n;
        for (int n = qMin(currentIndex, count() - 1); n >= 0 && restore < 0; --n)
            if (item(n)->data(Qt::UserRole).toLongLong())
                restore = n;
        if (restore >= 0)
            setCurrentRow(restore, currentSelected ? QItemSelectionModel::ClearAndSelect
                                                   : QItemSelectionModel::NoUpdate);
    }
    viewport()->update();
}
// A list with preferred rows asks for that height, then takes spare room or gives it up as the window requires.
QSize TaskList::sizeHint() const {
    const QSize base = QListWidget::sizeHint();
    const int rows = property("preferredRows").toInt();
    return rows ? QSize(base.width(), rows * scaled(this, ROW_HEIGHT)) : base;
}
// A list that stretches shows whole rows only, so no sliver of the next row sits against what follows.
void TaskList::snapToRows() {
    if (!property("preferredRows").toInt())
        return;
    const int row = scaled(this, ROW_HEIGHT);
    setViewportMargins(0, 0, 0, height() >= row ? height() % row : 0);
}
void TaskList::resizeEvent(QResizeEvent *event) {
    snapToRows();
    QListWidget::resizeEvent(event);
}
void TaskList::paintEvent(QPaintEvent *event) {
    QListWidget::paintEvent(event);
    const QString empty = property("emptyText").toString();
    if (count() || empty.isEmpty())
        return;
    QPainter p(viewport());
    p.setPen(foregroundColor(this, theme::color("ink-muted")));
    p.drawText(viewport()->rect(), Qt::AlignCenter, empty);
}
void TaskList::startDrag(Qt::DropActions) {
    if (property("previewOnly").toBool())
        return;
    auto i = currentItem();
    if (!i || !i->data(Qt::UserRole).toLongLong())
        return;
    auto mime = new QMimeData;
    mime->setData("application/x-lighttask-id", QByteArray::number(i->data(Qt::UserRole).toLongLong()));
    auto drag = new QDrag(this);
    drag->setMimeData(mime);
    drag->exec(Qt::MoveAction);
}
// Each event moves one thing: this list while it can go that way, otherwise the page around it.
void TaskList::wheelEvent(QWheelEvent *event) {
    auto bar = verticalScrollBar();
    qreal delta = event->pixelDelta().y();
    if (!delta)
        delta = event->angleDelta().y() * scaled(this, ROW_HEIGHT) / 40.0;
    if (!delta || bar->value() == (delta > 0 ? bar->minimum() : bar->maximum())) {
        wheelRemainder = 0;
        event->ignore();
        return;
    }
    // Touchpads send steps well under a pixel; carry the fraction to the next event.
    delta += wheelRemainder;
    const int step = int(delta);
    wheelRemainder = delta - step;
    bar->setValue(bar->value() - step);
    event->accept();
}
void TaskList::keyPressEvent(QKeyEvent *event) {
    if (property("inlineRename").toBool() &&
        (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) && currentItem()) {
        if (edit && currentItem()->data(Qt::UserRole).toLongLong())
            edit(currentItem()->data(Qt::UserRole).toLongLong());
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Space && currentItem() && currentItem()->data(Qt::UserRole).toLongLong()) {
        // Holding Space toggles once, not on every repeat.
        if (complete && !property("previewOnly").toBool() && !event->isAutoRepeat())
            complete(currentItem()->data(Qt::UserRole).toLongLong());
        event->accept();
        return;
    }
    QListWidget::keyPressEvent(event);
}
QMenu *TaskList::createItemMenu(qint64 id) {
    QListWidgetItem *row = nullptr;
    for (int n = 0; n < count(); ++n)
        if (item(n)->data(Qt::UserRole).toLongLong() == id)
            row = item(n);
    if (!row)
        return nullptr;
    auto menu = new QMenu(this);
    auto pin = menu->addAction(row->data(Qt::UserRole + 5).toBool() ? "取消置顶" : "置顶");
    pin->setEnabled(!property("previewOnly").toBool());
    pin->setObjectName("togglePin");
    connect(pin, &QAction::triggered, this, [this, id] {
        if (togglePin)
            togglePin(id);
    });
    if (!property("inlineRename").toBool()) {
        auto doneAction =
            menu->addAction(row->data(Qt::UserRole + 3).toBool() ? "撤销完成" : "完成 / 记录一次进度");
        doneAction->setEnabled(!property("previewOnly").toBool());
        connect(doneAction, &QAction::triggered, this, [this, id] {
            if (complete)
                complete(id);
        });
    }
    auto editAction = menu->addAction(property("previewOnly").toBool() ? "查看事项" : "编辑事项");
    connect(editAction, &QAction::triggered, this, [this, id] {
        if (contextEdit)
            contextEdit(id);
        else if (edit)
            edit(id);
    });
    if (row->data(Qt::UserRole + 3).toBool()) {
        const bool hidden = row->data(Qt::UserRole + 11).toBool();
        auto hide = menu->addAction(hidden ? "取消手动隐藏" :
                                   row->data(Qt::UserRole + 12).toBool() ? "隐藏本周期" : "隐藏此项");
        hide->setObjectName("setCompletionHidden");
        hide->setEnabled(!property("previewOnly").toBool());
        const auto occurrence = property("occurrenceDate").toDate();
        const auto effectiveDate = occurrence.isValid() ? occurrence : QDate::currentDate();
        connect(hide, &QAction::triggered, this, [this, id, effectiveDate, hidden] {
            if (setHidden)
                setHidden(id, effectiveDate, !hidden);
        });
    }
    if (row->data(Qt::UserRole + 10).toBool()) {
        auto postpone = menu->addAction("延期一天");
        postpone->setObjectName("postponeDay");
        postpone->setEnabled(!property("previewOnly").toBool());
        connect(postpone, &QAction::triggered, this, [this, id] {
            if (postponeItem)
                postponeItem(id);
        });
    }
    if (property("inlineRename").toBool()) {
        menu->addSeparator();
        auto remove = new QWidgetAction(menu);
        remove->setText("删除");
        remove->setObjectName("deleteItem");
        remove->setEnabled(!property("previewOnly").toBool());
        auto label = new QLabel("删除");
        label->setAttribute(Qt::WA_TransparentForMouseEvents);
        const auto labelStyle = [label](bool active) {
            label->setStyleSheet(QString("QLabel { color:%1; background:%2; padding:6px 16px; border-radius:4px; } QLabel:disabled { color:%3; }")
                .arg(theme::color("danger").name(), active ? theme::color("selection").name() : "transparent",
                     theme::color("ink-disabled").name()));
        };
        labelStyle(false);
        remove->setDefaultWidget(label);
        menu->addAction(remove);
        connect(menu, &QMenu::hovered, label, [remove, labelStyle](QAction *action) { labelStyle(action == remove); });
        connect(remove, &QAction::triggered, this, [this, id] { if (removeItem) removeItem(id); });
    }
    return menu;
}
void TaskList::setPreviewOnly(bool enabled) {
    if (enabled)
        finishRename(false);
    setProperty("previewOnly", enabled);
    setDragEnabled(!enabled);
    viewport()->update();
}
void TaskList::contextMenuEvent(QContextMenuEvent *event) {
    auto row = event->reason() == QContextMenuEvent::Keyboard
                   ? currentItem()
                   : itemAt(viewport()->mapFrom(this, event->pos()));
    if (!row)
        return;
    auto menu = createItemMenu(row->data(Qt::UserRole).toLongLong());
    if (menu) {
        menu->exec(event->globalPos());
        delete menu;
    }
}
