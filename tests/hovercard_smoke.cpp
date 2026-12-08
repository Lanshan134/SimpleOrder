#include "app/controller.h"
#include "ui/widgets/itemhovercard.h"

void Controller::hoverCardSmokeTest(const QString &directory) {
    auto require = [](bool ok, const char *why) { if (!ok) throw std::runtime_error(why); };
    const auto screen = QGuiApplication::primaryScreen()->availableGeometry();
    QWidget host;
    host.setAttribute(Qt::WA_DontShowOnScreen);
    host.setProperty("uiScale", 1.0);
    host.resize(420, 480);
    host.show();
    ItemHoverCard card(&host);
    card.setAttribute(Qt::WA_DontShowOnScreen);
    auto titleLabel = card.findChild<QLabel *>("hoverName");
    auto categoryLabel = card.findChild<QLabel *>("hoverCategory");
    auto typeLabel = card.findChild<QLabel *>("hoverPlanType");
    auto body = card.findChild<QTextBrowser *>("hoverNotes");
    HoverCardContent ordinary{"参加组会", "学习研究", "准备汇报材料。\n讨论下一阶段的实验安排。", {}, QColor("#6b97c6")};
    const QPoint anchor = screen.center();
    card.showFor(ordinary, anchor, QRect(anchor, QSize(200, 30)), screen);
    QApplication::processEvents();
    require(titleLabel->text() == ordinary.name && categoryLabel->text() == ordinary.category &&
                body->toPlainText() == ordinary.notes && typeLabel->isHidden(), "task card contains only name/category/notes");
    require(titleLabel->mapTo(&card, QPoint()).y() == categoryLabel->mapTo(&card, QPoint()).y() &&
                titleLabel->mapTo(&card, titleLabel->rect().topRight()).x() < categoryLabel->mapTo(&card, QPoint()).x(),
            "name and category share a nonoverlapping row");
    require(card.rect().contains(QRect(categoryLabel->mapTo(&card, QPoint()), categoryLabel->size())),
            "category stays inside the card");
    require(titleLabel->font().weight() > categoryLabel->font().weight() &&
                titleLabel->font().pixelSize() > categoryLabel->font().pixelSize(), "heading has stronger typography");
    require(card.windowFlags().testFlag(Qt::ToolTip) && card.testAttribute(Qt::WA_ShowWithoutActivating) &&
                card.focusPolicy() == Qt::NoFocus && body->focusPolicy() == Qt::NoFocus && card.windowOpacity() == 1.0,
            "card is opaque and non-activating");
    card.grab().save(directory + "/hover-task.png");

    ordinary.notes = "<b>原样显示 & 不解析 HTML</b>\n    保留缩进\nhttps://example.invalid";
    card.showFor(ordinary, anchor, QRect(anchor, QSize(200, 30)), screen);
    require(body->toPlainText() == ordinary.notes, "notes remain plain text including markup, whitespace and links");
    ordinary.name = "<任务名称> & 原文";
    ordinary.category = "<类型>";
    ordinary.notes.clear();
    card.showFor(ordinary, anchor, QRect(anchor, QSize(200, 30)), screen);
    QApplication::processEvents();
    const auto shortHeight = card.height();
    require(body->isHidden() && typeLabel->isHidden() && titleLabel->textFormat() == Qt::PlainText &&
                categoryLabel->textFormat() == Qt::PlainText, "empty notes omit body and names are plain text");
    card.grab().save(directory + "/hover-no-notes.png");
    Item plan;
    plan.type = "plan";
    for (const auto &period : QStringList{"day", "week", "month"}) {
        plan.rule = {{"kind", "quota"}, {"period", period}};
        require(hoverPlanType(plan) == (period == "day" ? "每天次数" : period == "week" ? "每周次数" : "每月次数"),
                "quota labels describe period without counts");
    }
    for (const auto &kind : QStringList{"dates", "interval", "total", ""}) {
        plan.rule = kind.isEmpty() ? QJsonObject{} : QJsonObject{{"kind", kind}, {"mode", "week"}};
        require(hoverPlanType(plan) == (kind == "dates" ? "指定星期" : kind == "interval" ? "间隔重复" :
                                       kind == "total" ? "累计目标" : "计划"), "plan types and legacy fallback");
    }
    plan.rule = {{"kind", "dates"}, {"mode", "month"}};
    require(hoverPlanType(plan) == "指定日期", "monthly chosen-day type");
    ordinary = {"每周阅读论文", "学习研究", "记录阅读内容和需要深入的问题。", "每周次数", QColor("#6b97c6")};
    card.showFor(ordinary, anchor, QRect(anchor, QSize(200, 30)), screen);
    QApplication::processEvents();
    require(!typeLabel->isHidden() && typeLabel->text() == "每周次数" && card.height() > shortHeight,
            "plan type appears between heading and notes");
    card.grab().save(directory + "/hover-plan.png");

    ordinary.name = QString("长名称").repeated(30);
    ordinary.category = "很长的自定义类别名称";
    ordinary.notes = QString("多行备注：保留每一行内容，可以滚动查看。\n").repeated(100);
    const auto textScaleBefore = theme::textScale;
    for (qreal scale : {1.0, 1.5, 2.0}) {
        theme::textScale = scale;
        for (const auto &bounds : QList<QRect>{screen, QRect(-900, -600, 800, 600)}) {
            for (const auto &point : {bounds.topLeft(), bounds.topRight(), bounds.bottomLeft(), bounds.bottomRight()}) {
                card.showFor(ordinary, point, QRect(point, QSize(200, 30)), bounds);
                QApplication::processEvents();
                require(bounds.contains(card.geometry()) && !body->isHidden() && body->verticalScrollBar()->maximum() > 0,
                        "long notes scroll and card stays inside every screen edge at text scales");
                require(body->toPlainText() == ordinary.notes && titleLabel->height() >= titleLabel->heightForWidth(titleLabel->width()),
                        "long names and notes are not discarded");
            }
        }
    }
    theme::textScale = textScaleBefore;
    card.showFor(ordinary, anchor, QRect(anchor, QSize(200, 30)), screen);
    QApplication::processEvents();
    body->verticalScrollBar()->setValue(body->verticalScrollBar()->maximum());
    require(body->verticalScrollBar()->value() > 0, "long note end is reachable");
    card.grab().save(directory + "/hover-long-notes.png");
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(1, 1), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&host, &press);
    require(!card.isVisible(), "outside click dismisses without consuming the action");

    // Real floating lists route Help events to the card; managers retain their existing tooltip.
    require(tasks->property("itemHoverCards").toBool() && floatDay->property("itemHoverCards").toBool() &&
                !all->property("itemHoverCards").toBool(), "custom card is scoped to floating lists");
    Item item;
    item.title = "悬停路由测试";
    item.notes = "正文测试";
    item.date = QDate::currentDate().toString(Qt::ISODate);
    item = store.save(item);
    const auto oldSelected = selected;
    refresh();
    for (int n = 0; n < tasks->count(); ++n) {
        if (tasks->item(n)->data(Qt::UserRole).toLongLong() != item.id) continue;
        const auto point = tasks->visualItemRect(tasks->item(n)).center();
        QHelpEvent help(QEvent::ToolTip, point, tasks->viewport()->mapToGlobal(point));
        QApplication::sendEvent(tasks->viewport(), &help);
        auto popup = tasks->viewport()->findChild<ItemHoverCard *>("itemHoverCard");
        require(popup && popup->findChild<QTextBrowser *>("hoverNotes")->toPlainText() == item.notes && selected == oldSelected,
                "hover routes content without opening editor or changing selection");
        tasks->fill({});
        require(!popup->isVisible(), "refresh dismisses stale cards");
        break;
    }
    store.remove(item.id);
    refresh();
    QFile report(directory + "/hover-card.txt");
    if (report.open(QIODevice::WriteOnly)) report.write("PASS: hover fields, plan types, wrapping, scrolling, scaling, screen bounds and input routing\n");
}
