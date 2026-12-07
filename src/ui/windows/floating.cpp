#include "app/controller.h"
#include "ui/windows/settings.h"
#include "ui/widgets/smartentry.h"
#include "ui/widgets/widgettools.h"
#include <algorithm>

namespace {
// Unscaled widths: the least the page content is squeezed to, and the window the calendar reads well in.
constexpr int MIN_CONTENT_WIDTH = 200;
constexpr qreal FULL_CONTENT_WINDOW_WIDTH = 280;
} // namespace

void Controller::buildFloating() {
    // Keep the desktop widget out of the taskbar; the manager owns the normal taskbar entry.
    floating = new Window(Qt::Tool | Qt::WindowCloseButtonHint | Qt::WindowMinimizeButtonHint |
                          Qt::WindowTitleHint);
    floating->setObjectName("floatingWindow");
    floating->setWindowTitle("简序 · 悬浮窗");
    floating->resize(floatingSize(420, 480));
    floating->customSurface = true;
    floating->setAttribute(Qt::WA_TranslucentBackground);
    floating->setMinimumSize(floatingSize(390, 340));
    auto grip = new QSizeGrip(floating);
    grip->setFixedSize(16, 16);
    grip->setToolTip("拖动调整悬浮窗大小");
    auto outer = new QVBoxLayout(floating);
    outer->setContentsMargins(12, 10, 12, 10);
    auto titleBar = new QWidget;
    auto head = new QHBoxLayout(titleBar);
    head->setContentsMargins(0, 0, 0, 0);
    switchButton = button("任务", "floatingSwitch");
    switchButton->setCursor(Qt::PointingHandCursor);
    switchButton->setAccessibleName("切换到日历");
    head->addWidget(switchButton);
    floatDate = new QLabel;
    floatDate->setObjectName("floatingDate");
    head->addWidget(floatDate);
    head->addStretch();
    // Icons with tooltips keep the title bar short, so most of it stays free for dragging.
    auto manage = glyphButton(Glyph::Manager, "打开管理窗口", "openManager");
    auto config = glyphButton(Glyph::Settings, "设置", "floatingSettings");
    auto icons = new QHBoxLayout;
    icons->setSpacing(2);
    head->addLayout(icons);
    for (auto b : {manage, config})
        icons->addWidget(b);
    outer->addWidget(titleBar);
    floating->setDragHandle(titleBar);
    stack = new QStackedWidget;
    stack->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Ignored);
    outer->addWidget(stack);
    auto listPage = new QWidget;
    auto lv = new QVBoxLayout(listPage);
    lv->setContentsMargins(0, 0, 0, 0);
    lv->setSpacing(0);
    auto section = [&](const QString &s, QLabel *&title, TaskList *&list, QPushButton *&more) {
        auto h = new QHBoxLayout;
        title = heading(s, "sectionHeading");
        h->addWidget(title);
        h->addStretch();
        more = button("", "expandButton");
        more->setFlat(true);
        h->addWidget(more);
        lv->addLayout(h);
        list = new TaskList;
        list->setAccessibleName(s + "事项");
        list->setProperty("alignChecks", true);
        bindList(list);
        lv->addWidget(list);
    };
    section("置顶", pinHeading, pins, pinMore);
    taskHeading = heading("任务", "sectionHeading");
    lv->addWidget(taskHeading);
    tasks = new TaskList;
    tasks->setAccessibleName("任务");
    tasks->setProperty("alignChecks", true);
    tasks->setProperty("emptyText", "没有任务");
    // The configured rows when they fit, more when the window has room, and fewer when it is short,
    // so the page itself rarely scrolls and no band sits empty above quick add.
    tasks->setMinimumHeight(ROW_HEIGHT);
    tasks->setProperty("preferredRows", 5);
    bindList(tasks);
    lv->addWidget(tasks, 1);
    section("计划", planHeading, plans, planMore);
    auto listScroll = new QScrollArea;
    listScroll->setObjectName("floatingScroll");
    listScroll->setFrameShape(QFrame::NoFrame);
    listScroll->setWidgetResizable(true);
    listScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    listScroll->setWidget(listPage);
    // Quick add stays anchored at the bottom of the window, however long the lists are.
    auto listHost = new QWidget;
    auto hostLayout = new QVBoxLayout(listHost);
    hostLayout->setContentsMargins(0, 0, 0, 0);
    hostLayout->setSpacing(0);
    hostLayout->addWidget(listScroll, 1);
    hostLayout->addWidget(quickBar("添加事项", [this](QString t) {
        bool created = false;
        guard([&] { created = add(t); });
        return created;
    }));
    stack->addWidget(listHost);
    auto calendarPage = new QWidget;
    auto cv = new QVBoxLayout(calendarPage);
    cv->setContentsMargins(0, 0, 0, 0);
    auto calendarContent = new QWidget;
    auto calendarLayout = new QVBoxLayout(calendarContent);
    calendarLayout->setContentsMargins(0, 0, 0, 0);
    calendarLayout->setSpacing(6);
    calendarLayout->setSizeConstraint(QLayout::SetMinAndMaxSize);
    floatCal = new Calendar;
    floatCal->wheelChangesMonth = false;
    floatCal->wheelExpansion = [this](QWheelEvent *event) { return floatingCalendarWheel(event); };
    calendarLayout->addWidget(floatCal, 1);
    floatDay = new TaskList;
    floatDay->setObjectName("floatingDay");
    floatDay->setAccessibleName("选中日期的事项");
    floatDay->setProperty("dayList", true);
    floatDay->setProperty("emptyText", "这一天没有事项");
    bindList(floatDay);
    calendarLayout->addWidget(floatDay);
    // The stack may be shorter than the calendar's minimum plus its day list.
    // Scroll that content instead of forcing overlapping minimum-size children.
    // Keep quick entry outside the scroller so it remains reachable.
    auto calendarScroll = new QScrollArea;
    calendarScroll->setObjectName("floatingCalendarScroll");
    calendarScroll->setFrameShape(QFrame::NoFrame);
    calendarScroll->setWidgetResizable(true);
    calendarScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    calendarScroll->setWidget(calendarContent);
    cv->addWidget(calendarScroll, 1);
    cv->addWidget(quickBar("添加到选中日期", [this](QString t) {
        bool created = false;
        guard([&] { created = add(t, day); });
        return created;
    }));
    stack->addWidget(calendarPage);

    connect(switchButton, &QPushButton::clicked, this, [this] {
        finishFloatingExpansion();
        floatingWheelClock.invalidate();
        calendarView = !calendarView;
        stack->setCurrentIndex(calendarView ? 1 : 0);
        // Only the calendar page borrows extra height. Keep its expansion preference while browsing lists.
        const bool expanded = calendarView && settings.value("floatingCalendarExpanded", false).toBool();
        if (floatCal->expanded != expanded)
            expandCalendar(floatCal, expanded, false);
        switchButton->setText(calendarView ? "日历" : "任务");
        switchButton->setAccessibleName(calendarView ? "返回任务列表" : "切换到日历");
    });
    connect(manage, &QPushButton::clicked, this, [this] {
        manager->show();
        manager->raise();
        manager->activateWindow();
    });
    connect(config, &QPushButton::clicked, this, [this] { settingsDialog(); });

    connect(pinMore, &QPushButton::clicked, this, [this] {
        pinExpand = !pinExpand;
        updateLists();
    });
    connect(planMore, &QPushButton::clicked, this, [this] {
        planExpand = !planExpand;
        updateLists();
    });

    floatCal->schedule = [this](qint64 id, QDate d) { guard([&] { schedule(id, d); }); };
    // Start focus in the list rather than ringing the first button in the window.
    tasks->setFocus();
}
void Controller::setupFloatingScaling() {
    floatingExpansion = new QVariantAnimation(this);
    floatingExpansion->setDuration(200);
    floatingExpansion->setEasingCurve(QEasingCurve::OutCubic);
    floatingExpansion->setStartValue(0.0);
    floatingExpansion->setEndValue(1.0);
    connect(floatingExpansion, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
        if (!floatingExpansionActive)
            return;
        const qreal t = value.toReal();
        const auto between = [t](int a, int b) { return qRound(a + (b - a) * t); };
        floatingExpansionFrame = true;
        floatCal->setMinimumHeight(between(floatingMinimumFrom, floatingMinimumTo));
        floating->setGeometry(QRect(between(floatingExpansionFrom.x(), floatingExpansionTo.x()),
                                    between(floatingExpansionFrom.y(), floatingExpansionTo.y()),
                                    floatingExpansionTo.width(),
                                    between(floatingExpansionFrom.height(), floatingExpansionTo.height())));
        floatingExpansionFrame = false;
    });
    connect(floatingExpansion, &QVariantAnimation::finished, this, [this] { finishFloatingExpansion(); });
    floating->beforeGeometryInteraction = [this] { finishFloatingExpansion(); };
    floating->installEventFilter(this);
    if (auto grip = floating->findChild<QSizeGrip *>())
        grip->installEventFilter(this);
    // Text size is folded into the floating factor, so start from the unscaled sheet.
    floatingBaseStyle = theme::baseStyle;
    floatingBaseStyle.replace(QRegularExpression("([0-9]+)tx"), "\\1px");
    for (auto layout : floating->findChildren<QLayout *>())
        floatingLayouts.append({layout, layout->contentsMargins(), layout->spacing()});
    floating->setProperty("uiScale", 1.0);
    // Restyling on every resize step makes drags stutter; coalesce them. Tests stay synchronous.
    auto rescale = new QTimer(this);
    rescale->setSingleShot(true);
    rescale->setInterval(40);
    connect(rescale, &QTimer::timeout, this, [this] { scaleFloating(); });
    floating->onResize = [this, rescale] {
        if (floatingExpansionActive) {
            if (floatingExpansionFrame)
                return;
            const QSize requested = floating->size();
            finishFloatingExpansion();
            floating->resize(requested);
        }
        if (testing)
            scaleFloating();
        else
            rescale->start();
    };
    scaleFloating();
}
void Controller::scaleFloating(bool force) {
    if (scalingFloating || floatingExpansionActive)
        return;
    // The area-derived factor responds to either resize axis and applies uniformly
    // to text and geometry. Always scale from the original metrics, never cumulatively.
    // Windows text size enlarges the default window, so with window scaling the size carries it.
    // A tall, narrow window stops growing its text where the calendar would no longer fit its width.
    const qreal font = settings.value("fontSize", 15).toDouble() / 15.0;
    const qreal factor =
        qBound(0.7,
               settings.value("scaleWithWindow", true).toBool()
                   ? qMin(font * qSqrt(qreal(floating->width()) * floating->height() /
                                         (420.0 * 480.0 * (floatCal->expanded ? 1.5 : 1.0))),
                          floating->width() / FULL_CONTENT_WINDOW_WIDTH)
                   : font * theme::textScale,
               3.0);
    if (!force && qAbs(factor - floatingScale) < 0.005)
        return;
    scalingFloating = true;
    const qreal previous = floatingScale;
    floatingScale = factor;
    floating->setProperty("uiScale", factor);
    QString style;
    int offset = 0;
    QRegularExpression pixels("([0-9]+(?:\\.[0-9]+)?)px");
    auto matches = pixels.globalMatch(floatingBaseStyle);
    while (matches.hasNext()) {
        auto match = matches.next();
        style += floatingBaseStyle.mid(offset, match.capturedStart() - offset);
        style += QString::number(qMax(1, qRound(match.captured(1).toDouble() * factor))) + "px";
        offset = match.capturedEnd();
    }
    style += floatingBaseStyle.mid(offset);
    // Menus opened from the window inherit this sheet but are windows of their own: they keep opaque colours.
    QString menus = QString("QMenu{color:%1;}").arg(theme::color("ink").name());
    for (const auto &rule : style.split('\n'))
        if (rule.startsWith("QMenu"))
            menus += rule;
    // Each pass maps a colour to its light-text counterpart before applying that pass's opacity.
    const auto recolor = [&](QString text, const QRegularExpression &pattern, qreal alpha, const char *key) {
        QString out;
        int position = 0;
        auto matches = pattern.globalMatch(text);
        while (matches.hasNext()) {
            auto match = matches.next();
            out += text.mid(position, match.capturedStart() - position);
            const QColor color = floatingTone(floating, QColor(match.captured(2)), key);
            out += match.captured(1) + QString("rgba(%1,%2,%3,%4)")
                                           .arg(color.red())
                                           .arg(color.green())
                                           .arg(color.blue())
                                           .arg(qRound(alpha * 255));
            position = match.capturedEnd();
        }
        return out + text.mid(position);
    };
    const qreal textAlpha = floating->property("foregroundOpacity").isValid()
                                ? floating->property("foregroundOpacity").toDouble()
                                : 1.0;
    // Scrollbar handles are controls: like quick add they stay visible however see-through the background is.
    style = recolor(style, QRegularExpression("(::handle:vertical[^{}]*\\{[^{}]*background\\s*:\\s*)(#[a-fA-F0-9]{6})\\b"),
                    qMax(textAlpha, 0.7), "foregroundOpacity");
    style = recolor(
        style, QRegularExpression("((?:background|background-color)\\s*:\\s*)(#[a-fA-F0-9]{6}|white)\\b"),
        floating->backgroundOpacity, "surfaceOpacity");
    style = recolor(
        style, QRegularExpression("(?<![a-zA-Z-])((?:selection-)?color\\s*:\\s*)(#[a-fA-F0-9]{6}|white)\\b"),
        floating->property("foregroundOpacity").isValid() ? floating->property("foregroundOpacity").toDouble()
                                                          : 1.0,
        "foregroundOpacity");
    // Control borders fade with the text. Quick add is the window's main action: its fill ignores the
    // see-through background and stops fading at 70%, so it never reads as disabled.
    style = recolor(style, QRegularExpression("(border(?:-[a-z]+)?\\s*:\\s*[^;{}#]*)(#[a-fA-F0-9]{6})\\b"),
                    textAlpha, "foregroundOpacity");
    const auto fill = [textAlpha](const char *token) {
        const QColor color = theme::color(token);
        return QString("rgba(%1,%2,%3,%4)")
            .arg(color.red())
            .arg(color.green())
            .arg(color.blue())
            .arg(qRound(qMax(textAlpha, 0.7) * 255));
    };
    style += QString("QPushButton#quickAdd{background:%1;}QPushButton#quickAdd:hover{background:%2;}"
                     "QPushButton#quickAdd:disabled{background:%3;}")
                 .arg(fill("accent"), fill("accent-hover"), fill("control-off"));
    style += menus;
    floating->setStyleSheet(style);
    // Polishing resets each input's palette, so the placeholder's opacity goes on afterwards.
    for (auto input : floating->findChildren<QLineEdit *>()) {
        auto palette = input->palette();
        palette.setColor(QPalette::PlaceholderText, foregroundColor(floating, theme::color("ink-soft")));
        input->setPalette(palette);
    }
    auto px = [factor](int value) { return qRound(value * factor); };
    for (auto metrics : floatingLayouts) {
        auto m = metrics.margins;
        metrics.layout->setContentsMargins(px(m.left()), px(m.top()), px(m.right()), px(m.bottom()));
        if (metrics.spacing >= 0)
            metrics.layout->setSpacing(px(metrics.spacing));
    }
    for (auto input : floating->findChildren<SmartEntry *>()) {
        input->setFixedHeight(px(36));
        auto palette = input->palette();
        palette.setColor(QPalette::PlaceholderText, foregroundColor(floating, theme::color("ink-soft")));
        input->setPalette(palette);
    }
    const int row = scaled(floating, ROW_HEIGHT);
    tasks->setMinimumHeight(row);
    tasks->setProperty("preferredRows", settings.value("taskRows", 5).toInt());
    tasks->updateGeometry();
    fitDayList();
    for (auto list : {pins, plans})
        list->setFixedHeight(qMax(1, qMin(6, list->count())) * row);
    for (auto list : {pins, tasks, plans, floatDay}) {
        const int position = list->verticalScrollBar()->value();
        list->setMinimumWidth(px(MIN_CONTENT_WIDTH));
        list->verticalScrollBar()->setSingleStep(row);
        list->doItemsLayout();
        list->verticalScrollBar()->setValue(qRound(position * factor / previous));
        list->viewport()->update();
    }
    floatCal->setMinimumSize(px(MIN_CONTENT_WIDTH), px(floatCal->expanded ? 440 : 250));
    floatCal->repaintCells();
    if (auto grip = floating->findChild<QSizeGrip *>())
        grip->setFixedSize(px(16), px(16));
    tasks->snapToRows();
    floating->update();
    scalingFloating = false;
}
bool Controller::floatingCalendarWheel(QWheelEvent *event) {
    const QPoint delta = event->pixelDelta().isNull() ? event->angleDelta() : event->pixelDelta();
    if (event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier | Qt::AltModifier) ||
        qAbs(delta.x()) > qAbs(delta.y())) {
        floatingWheelClock.invalidate();
        return false;
    }
    if (event->phase() == Qt::ScrollEnd) {
        const bool consumed = floatingWheelClock.isValid() && floatingWheelConsumed;
        floatingWheelClock.invalidate();
        return consumed;
    }
    // Touchpads can announce a new gesture before sending any movement.
    if (event->phase() == Qt::ScrollBegin)
        floatingWheelClock.invalidate();
    if (!delta.y())
        return false;
    const int direction = delta.y() < 0 ? -1 : 1;
    const bool pixels = !event->pixelDelta().isNull();
    if (event->phase() == Qt::ScrollBegin || !floatingWheelClock.isValid() || floatingWheelClock.elapsed() > 180 ||
        direction != floatingWheelDirection || pixels != floatingWheelPixels) {
        floatingWheelDistance = 0;
        floatingWheelConsumed = false;
    }
    floatingWheelClock.start();
    floatingWheelDirection = direction;
    floatingWheelPixels = pixels;
    if (floatingWheelConsumed)
        return true;
    const bool expand = direction < 0;
    if (floatCal->expanded == expand)
        return floatingExpansionActive;
    floatingWheelDistance += qAbs(delta.y());
    if (floatingWheelDistance >= (pixels ? 48 : 120)) {
        floatingWheelConsumed = true;
        expandCalendar(floatCal, expand);
    }
    return true;
}
void Controller::finishFloatingExpansion() {
    if (!floatingExpansionActive)
        return;
    floatingExpansion->stop();
    floatingExpansionFrame = true;
    floatCal->setMinimumHeight(floatingMinimumTo);
    floating->setGeometry(floatingExpansionTo);
    floatingExpansionFrame = false;
    floatingExpansionActive = false;
    if (!floatCal->expanded)
        floatingShift = floatingCompactHeight = 0;
}
// The day list is as tall as its items, from one row (also its empty state) to four; more of them scroll.
void Controller::fitDayList() {
    floatDay->setFixedHeight(qBound(1, floatDay->count(), 4) * scaled(floating, ROW_HEIGHT));
}
void Controller::applyFloatingAppearance() {
    bool visible = floating->isVisible();
    floating->setWindowFlag(Qt::FramelessWindowHint, settings.value("frameless", true).toBool());
    floating->setWindowOpacity(1.0);
    floating->setProperty("lightText", settings.value("floatingText", "dark") == "light");
    floating->backgroundOpacity = qBound(0, settings.value("opacity", 100).toInt(), 100) / 100.0;
    floating->setProperty("surfaceOpacity", floating->backgroundOpacity);
    floating->setProperty("foregroundOpacity",
                          qBound(MIN_TEXT_OPACITY, settings.value("textOpacity", 100).toInt(), 100) / 100.0);
    // The halo, and secondary text at full ink, only while the desktop shows through.
    const bool halo = settings.value("floatingHalo", true).toBool() && floating->backgroundOpacity < HALO_BELOW;
    floating->setProperty("strongInk", halo);
    // Only weekends carry a format, as on the manager calendar, so weekday headers keep the muted header ink.
    for (int weekday = 6; weekday <= 7; ++weekday) {
        QTextCharFormat format;
        format.setForeground(foregroundColor(floatCal, theme::color("ink-soft")));
        floatCal->setWeekdayTextFormat(Qt::DayOfWeek(weekday), format);
    }
    auto headerFormat = floatCal->headerTextFormat();
    headerFormat.setForeground(foregroundColor(floatCal, theme::color("ink-muted")));
    floatCal->setHeaderTextFormat(headerFormat);
    for (auto input : floating->findChildren<QLineEdit *>()) {
        auto palette = input->palette();
        palette.setColor(QPalette::PlaceholderText, foregroundColor(floating, theme::color("ink-soft")));
        input->setPalette(palette);
    }
    if (auto grip = floating->findChild<QSizeGrip *>())
        grip->setVisible(settings.value("frameless", true).toBool());
    for (auto area : {switchButton->parentWidget(), static_cast<QWidget *>(stack)})
        area->setGraphicsEffect(halo ? haloEffect(floating, area) : nullptr);
    if (visible)
        floating->show();
    scaleFloating(true);
    floating->update();
    settings.sync();
}
