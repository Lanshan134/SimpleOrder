#include "app/controller.h"
#include "wheelevent.h"

// Calendar navigation (#20) and expansion (#3). Runs last, after floatingSmokeTest; it replaces the items.
void Controller::calendarSmokeTest(const QString &directory) {
    const auto require = [](bool ok, const QString &label) {
        if (!ok)
            throw std::runtime_error(label.toStdString());
    };
    const auto settle = [this] {
        if (floatingExpansionActive) {
            QEventLoop loop;
            QTimer timeout;
            timeout.setSingleShot(true);
            QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
            QObject::connect(floatingExpansion, &QVariantAnimation::finished, &loop, &QEventLoop::quit);
            timeout.start(2000);
            loop.exec();
            if (floatingExpansionActive)
                throw std::runtime_error("floating expansion did not finish");
        }
        for (int pass = 0; pass < 4; ++pass)
            QApplication::processEvents();
    };
    const auto page = [](Calendar *c) { return QDate(c->yearShown(), c->monthShown(), 1); };
    // Opens a header menu as a click would, then chooses an entry; returns what the menu offered.
    const auto choose = [](QPushButton *owner, const QString &entry) {
        emit owner->menu()->aboutToShow();
        const auto actions = owner->menu()->actions();
        QString checked;
        QAction *chosen = nullptr;
        for (auto action : actions) {
            if (action->isChecked())
                checked = action->text();
            if (action->text() == entry)
                chosen = action;
        }
        if (chosen)
            chosen->trigger();
        return QString("%1..%2 (%3) %4")
            .arg(actions.first()->text(), actions.last()->text())
            .arg(actions.size())
            .arg(checked);
    };
    const auto header = [](Calendar *c) { return c->todayButton->parentWidget(); };
    openEditor();
    settle();
    date->findChild<QAbstractButton *>("fieldCalendar")->click();
    auto popup = QApplication::activePopupWidget();
    require(popup && popup->findChild<Calendar *>(), "the date picker opens");
    for (auto c : {cal, floatCal, popup->findChild<Calendar *>()}) {
        const QString name = c == cal ? " (manager)" : c == floatCal ? " (floating)" : " (picker)";
        c->setCurrentPage(2026, 11);
        require(choose(c->yearButton, "2020 年") == "2020 年..2032 年 (13) 2026 年" &&
                    page(c) == QDate(2020, 11, 1) && c->yearButton->text() == "2020 年" &&
                    c->monthButton->text() == "11 月",
                "the year menu keeps the month" + name);
        require(choose(c->monthButton, "3 月") == "1 月..12 月 (12) 11 月" && page(c) == QDate(2020, 3, 1) &&
                    c->yearButton->text() == "2020 年" && c->monthButton->text() == "3 月",
                "the month menu keeps the year" + name);
        c->setCurrentPage(3, 5);
        require(choose(c->yearButton, {}).startsWith("1 年..9 年 (9)"),
                "the year menu starts at year 1" + name);
        c->setCurrentPage(9996, 5);
        require(choose(c->yearButton, {}).startsWith("9990 年..9999 年 (10)"),
                "the year menu ends at 9999" + name);
        const auto arrow = [c](const QString &label) {
            for (auto button : c->findChildren<QPushButton *>("calendarArrow"))
                if (button->accessibleName() == label)
                    return button;
            return static_cast<QPushButton *>(nullptr);
        };
        c->setCurrentPage(2026, 12);
        arrow("下个月")->click();
        require(page(c) == QDate(2027, 1, 1) && c->yearButton->text() == "2027 年" &&
                    c->monthButton->text() == "1 月",
                "next month crosses into the next year" + name);
        arrow("上个月")->click();
        arrow("上个月")->click();
        require(page(c) == QDate(2026, 11, 1) && c->yearButton->text() == "2026 年",
                "previous month crosses back" + name);
        require(header(c)->minimumSizeHint().width() <= c->width(), "the calendar header fits" + name);
    }
    popup->close();
    closeEditor();
    settle();
    // The menus are not drawn with the floating window's see-through stylesheet.
    settings.setValue("opacity", 0);
    applyFloatingAppearance();
    auto menu = floatCal->monthButton->menu();
    emit menu->aboutToShow();
    menu->ensurePolished();
    menu->adjustSize();
    const QImage shot = menu->grab().toImage();
    shot.save(directory + "/calendar-month-menu-clear.png");
    const QColor paper = shot.pixelColor(shot.width() - 8, shot.height() / 2);
    require(paper.alpha() == 255 && paper.lightness() > 230,
            "the month menu stays opaque on a see-through window");
    settings.setValue("opacity", 100);
    applyFloatingAppearance();
    // Larger text widens the header; the picker and the manager's calendar keep room for it.
    const auto appStyle = qApp->styleSheet();
    theme::textScale = 2.0;
    qApp->setStyleSheet(theme::scaleText(theme::baseStyle));
    scaleManager();
    openEditor();
    managerSplit->setSizes(
        {managerSplit->sizes()[0] + managerSplit->sizes()[1], 0, managerSplit->sizes()[2]});
    settle();
    require(header(cal)->minimumSizeHint().width() <= cal->width(),
            QString("the manager calendar header fits at 200% text (%1 in %2)")
                .arg(header(cal)->minimumSizeHint().width())
                .arg(cal->width()));
    date->findChild<QAbstractButton *>("fieldCalendar")->click();
    popup = QApplication::activePopupWidget();
    settle();
    auto picker = popup->findChild<Calendar *>();
    auto grid = picker->findChild<QTableView *>();
    int rows = 0;
    for (int row = 0; row < grid->model()->rowCount(); ++row)
        rows += grid->rowHeight(row);
    popup->grab().save(directory + "/date-picker-text-200.png");
    require(header(picker)->minimumSizeHint().width() <= picker->width() &&
                rows <= grid->viewport()->height(),
            "the date picker shows its whole header and grid at 200% text");
    popup->close();
    closeEditor();
    theme::textScale = 1.0;
    qApp->setStyleSheet(appStyle);
    scaleManager();
    settle();

    // Expansion (#3): cells name their items, the windows give the calendar height but keep their width.
    const QDate busy(2026, 11, 18);
    store.clearItems();
    for (int n = 0; n < 6; ++n) {
        Item item;
        item.title = QString("展开验证事项 %1").arg(n + 1);
        item.date = busy.toString(Qt::ISODate);
        item.time = n == 0 ? "09:30" : QString();
        store.save(item);
    }
    dirty = false;
    selected = 0;
    settings.setValue("scaleWithWindow", true);
    settings.setValue("fontSize", 15);
    floating->show();
    calendarView = true;
    stack->setCurrentIndex(1);
    setDate(busy);
    refresh();
    // The busy day's cell (18 appears once, in a middle row), whatever the first day of the week.
    const auto busyCell = [&](QTableView *grid) {
        for (int row = 2; row < 6; ++row)
            for (int column = 0; column < 7; ++column)
                if (grid->model()->index(row, column).data().toInt() == busy.day())
                    return grid->model()->index(row, column);
        return QModelIndex();
    };
    // Dark pixels in the lower half of the busy day's cell: dots alone are lighter than any text.
    const auto inkBelowNumber = [&](Calendar *c, const QString &shot) {
        settle();
        auto grid = c->findChild<QTableView *>();
        const QRect cell = grid->visualRect(busyCell(grid));
        const QImage image = c->grab().toImage();
        image.save(directory + "/" + shot);
        int ink = 0;
        const QPoint origin = grid->viewport()->mapTo(c, cell.topLeft());
        for (int y = cell.height() / 2; y < cell.height(); ++y)
            for (int x = 0; x < cell.width(); ++x)
                ink += image.pixelColor(origin + QPoint(x, y)).lightness() < 140;
        return ink;
    };
    require(floatCal->itemsOn(busy).size() == 6, "the calendar finds the day's items");
    floating->resize(420, 480);
    settle();
    const qreal compactScale = floatingScale;
    const int compactInk = inkBelowNumber(floatCal, "calendar-floating-compact.png");
    const QPoint compactAt = floating->pos();
    floatCal->expandButton->click();
    settle();
    auto scroller = floating->findChild<QScrollArea *>("floatingCalendarScroll");
    require(floating->size() == QSize(420, 720) && qAbs(floatingScale - compactScale) < .01 &&
                scroller->horizontalScrollBar()->maximum() == 0 &&
                settings.value("floatingCalendarExpanded").toBool(),
            "the floating window grows downward at the same width and scale");
    const int expandedInk = inkBelowNumber(floatCal, "calendar-floating-expanded-cal.png");
    require(expandedInk > compactInk + 40,
            QString("expanded cells name their items (%1 against %2)").arg(expandedInk).arg(compactInk));
    floating->grab().save(directory + "/calendar-floating-expanded.png");
    // #24: actual wheel delivery, not direct callback calls, drives the same transition as the strip.
    const auto wheel = [&](int angle, QPoint pixels = QPoint(), Qt::ScrollPhase phase = Qt::NoScrollPhase,
                           Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        auto grid = floatCal->findChild<QAbstractItemView *>();
        const QPoint at = grid->visualRect(grid->model()->index(2, 2)).center();
        sendWheel(grid->viewport(), at, angle, pixels, phase, modifiers);
    };
    const auto pause = [](int milliseconds) {
        QEventLoop loop;
        QTimer::singleShot(milliseconds, &loop, &QEventLoop::quit);
        loop.exec();
    };
    const QDate wheelMonth(floatCal->yearShown(), floatCal->monthShown(), 1), wheelDate = day;
    wheel(120, {}, Qt::ScrollBegin);
    require(floatingExpansionActive && !floatCal->expanded, "upward wheel begins collapse");
    pause(60);
    require(floating->height() > 480 && floating->height() < 720 && floating->width() == 420 &&
                qAbs(floatingScale - compactScale) < .01,
            "animation has an intermediate frame with stable width and type size");
    const int reversingHeight = floating->height();
    wheel(-120);
    require(floatingExpansionActive && floatCal->expanded && floatingExpansionFrom.height() == reversingHeight,
            "opposite wheel smoothly reverses from the current geometry");
    settle();
    wheel(0, {}, Qt::ScrollEnd);
    wheel(120, {}, Qt::ScrollBegin);
    settle();
    require(floating->height() == 480, "upward wheel ends at compact height");
    wheel(0, {}, Qt::ScrollEnd);
    wheel(-15, {}, Qt::ScrollBegin);
    require(!floatCal->expanded && !floatingExpansionActive, "partial notch waits for threshold");
    for (int n = 0; n < 7; ++n)
        wheel(-15);
    require(floatCal->expanded && floatingExpansionActive, "small angle steps accumulate to one notch");
    settle();
    auto wheelPage = floating->findChild<QScrollArea *>("floatingCalendarScroll")->verticalScrollBar();
    const int pageBeforeTail = wheelPage->value();
    wheel(-120);
    require(wheelPage->value() == pageBeforeTail && floating->height() == 720,
            "same-gesture tail neither scrolls the page nor expands again");
    wheel(0, {}, Qt::ScrollEnd);
    wheel(0, QPoint(0, 24), Qt::ScrollBegin);
    require(floatCal->expanded && !floatingExpansionActive, "touchpad waits below 48 pixels");
    wheel(0, QPoint(0, 24), Qt::ScrollUpdate);
    settle();
    require(!floatCal->expanded && floating->height() == 480, "touchpad threshold collapses");
    wheel(0, {}, Qt::ScrollEnd);
    wheel(-120, {}, Qt::ScrollBegin, Qt::ControlModifier);
    require(!floatCal->expanded, "modified wheel never expands");
    wheel(0, QPoint(60, -10), Qt::ScrollBegin);
    require(!floatCal->expanded, "horizontal-dominant wheel never expands");
    wheel(-60, {}, Qt::ScrollBegin);
    wheel(0, {}, Qt::ScrollBegin);
    wheel(-60, {}, Qt::ScrollUpdate);
    require(!floatCal->expanded, "a movement-free gesture begin resets the previous partial input");
    wheel(-60, {}, Qt::ScrollBegin);
    pause(200);
    wheel(-60);
    require(!floatCal->expanded, "idle timeout resets partial input");
    wheel(-60);
    require(floatingExpansionActive, "fresh partial input can complete the threshold");
    switchButton->click();
    require(!calendarView && !floatingExpansionActive && !floatCal->expanded && floating->height() == 480 &&
                settings.value("floatingCalendarExpanded").toBool(),
            "leaving during animation restores lists immediately and keeps the preference");
    switchButton->click();
    settle();
    require(floatCal->expanded && floating->height() == 720 && day == wheelDate &&
                QDate(floatCal->yearShown(), floatCal->monthShown(), 1) == wheelMonth,
            "wheel expansion keeps the month and selected date");
    wheelPage->setValue(0);
    wheel(-120, {}, Qt::ScrollBegin);
    require(!floatingExpansionActive && floatCal->expanded &&
                (wheelPage->maximum() == 0 || wheelPage->value() > 0),
            "a fresh downward gesture on an expanded grid scrolls the page");
    wheel(0, {}, Qt::ScrollEnd);
    wheel(120, {}, Qt::ScrollBegin);
    settle();
    wheelPage->setValue(wheelPage->maximum());
    const int compactPageEnd = wheelPage->value();
    wheel(120, {}, Qt::ScrollBegin);
    require(!floatingExpansionActive && !floatCal->expanded &&
                (compactPageEnd == 0 || wheelPage->value() < compactPageEnd),
            "a fresh upward gesture on a compact grid scrolls the page");
    wheel(0, {}, Qt::ScrollEnd);
    floatCal->expandButton->click();
    pause(50);
    auto dragHandle = floating->findChild<QLabel *>("windowTitle")->parentWidget();
    const QPoint handleAt(4, 4);
    QMouseEvent dragPress(QEvent::MouseButtonPress, handleAt, dragHandle->mapToGlobal(handleAt),
                          Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(dragHandle, &dragPress);
    require(!floatingExpansionActive && floating->height() == 720,
            "pressing the drag handle finishes the transition before dragging");
    QMouseEvent dragRelease(QEvent::MouseButtonRelease, handleAt, dragHandle->mapToGlobal(handleAt),
                            Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(dragHandle, &dragRelease);
    floatCal->expandButton->click();
    pause(50);
    persistGeometry();
    require(!floatingExpansionActive && floating->height() == 480 &&
                !settings.value("floatingGeometryExpanded").toBool(),
            "saving geometry during animation stores the final compact state");
    floatCal->expandButton->click();
    settle();
    // #23: list view gets its compact geometry and scale back without forgetting the calendar preference.
    for (int pass = 0; pass < 3; ++pass) {
        switchButton->click();
        settle();
        require(!calendarView && stack->currentIndex() == 0 && !floatCal->expanded &&
                    floating->size() == QSize(420, 480) && floating->pos() == compactAt &&
                    qAbs(floatingScale - compactScale) < .01 &&
                    settings.value("floatingCalendarExpanded").toBool(),
                "switching to lists restores compact geometry and scale, keeping the calendar preference");
        switchButton->click();
        settle();
        require(calendarView && floatCal->expanded && floating->size() == QSize(420, 720) &&
                    qAbs(floatingScale - compactScale) < .01,
                "returning to the calendar restores expansion without accumulating height");
    }
    for (QSize size : {QSize(390, 340), QSize(390, 1200), QSize(800, 1000)}) {
        floating->resize(size);
        settle();
        require(scroller->horizontalScrollBar()->maximum() == 0 &&
                    floatCal->todayButton->parentWidget()->minimumSizeHint().width() <= floatCal->width(),
                QString("the expanded floating calendar fits %1x%2").arg(size.width()).arg(size.height()));
        if (size == QSize(390, 340))
            floating->grab().save(directory + "/calendar-floating-expanded-min.png");
    }
    floating->resize(420, 720);
    settle();
    // Narrow cells cut long titles without measuring them character by character.
    {
        QList<qint64> filler;
        const auto paintWith = [&](int length) {
            for (auto id : filler)
                store.remove(id);
            filler.clear();
            for (int date = 1; date <= 28; ++date)
                for (int n = 0; n < 3; ++n) {
                    Item item;
                    item.title = QString(length, QChar(0x957f)) + QString::number(n);
                    item.date = QDate(2026, 11, date).toString(Qt::ISODate);
                    filler << store.save(item).id;
                }
            refresh();
            settle();
            QElapsedTimer timer;
            timer.start();
            for (int pass = 0; pass < 3; ++pass)
                floatCal->grab();
            return timer.elapsed();
        };
        floatCal->setCurrentPage(2026, 11);
        const qint64 brief = paintWith(4), lengthy = paintWith(199);
        floatCal->grab().save(directory + "/calendar-floating-long-titles.png");
        for (auto id : filler)
            store.remove(id);
        refresh();
        require(
            lengthy < 2 * brief + 60,
            QString("long titles paint as fast as short ones (%1 ms against %2 ms)").arg(lengthy).arg(brief));
    }
    floatCal->expandButton->click();
    settle();
    require(floating->size() == QSize(420, 480) && qAbs(floatingScale - compactScale) < .01 &&
                floating->pos() == compactAt && !settings.value("floatingCalendarExpanded").toBool(),
            "collapsing restores the floating window");
    // Near the bottom of the screen the window moves up to stay on screen, and back down when collapsed.
    const QRect screen = floating->screen()->availableGeometry();
    floating->move(screen.left() + 40, screen.bottom() - floating->frameGeometry().height() - 10);
    const QPoint low = floating->pos();
    floatCal->expandButton->click();
    settle();
    require(floating->frameGeometry().bottom() <= screen.bottom() && floating->y() < low.y(),
            "an expanded window stays on screen");
    switchButton->click();
    settle();
    require(floating->height() == 480 && floating->pos() == low && !floatCal->expanded,
            "switching to lists restores position after screen-limited expansion");
    switchButton->click();
    settle();
    floatCal->expandButton->click();
    settle();
    require(floating->pos() == low && floating->height() == 480, "collapsing moves the window back down");
    // A window the screen cuts short when expanded collapses to the height it had.
    const int tall = screen.height() * 4 / 5;
    floating->resize(420, tall);
    floating->move(screen.left() + 40, screen.top() + 20);
    const QPoint high = floating->pos();
    floatCal->expandButton->click();
    settle();
    require(floating->frameGeometry().height() <= screen.height() && floating->height() < tall * 3 / 2,
            "the screen cuts a tall window's expansion short");
    floatCal->expandButton->click();
    settle();
    require(floating->height() == tall && floating->pos() == high,
            QString("collapsing restores the height before the expansion (%1, was %2)")
                .arg(floating->height())
                .arg(tall));
    floating->resize(420, 480);
    settle();
    floating->move(compactAt);

    // The manager takes the height from the day list, never from the editor or its draft.
    manager->resize(1180, 780);
    openEditor();
    title->setText("展开时保留的草稿");
    notes->setPlainText("草稿备注");
    settle();
    const auto sizes = managerSplit->sizes();
    const int compactCalendar = cal->height(), compactDay = dayItems->height();
    const int managerInk = inkBelowNumber(cal, "calendar-manager-compact.png");
    cal->expandButton->click();
    settle();
    require(dayItems->height() == 2 * ROW_HEIGHT && cal->height() > compactCalendar + 150 &&
                managerSplit->sizes() == sizes && title->text() == "展开时保留的草稿" &&
                notes->toPlainText() == "草稿备注" && hasEditorChanges(),
            "the manager calendar grows into the day list and keeps the draft");
    require(inkBelowNumber(cal, "calendar-manager-expanded-cal.png") > managerInk + 40,
            "expanded manager cells name their items");
    auto weeks = cal->findChild<QTableView *>();
    require(2 * weeks->rowHeight(0) < weeks->rowHeight(1), "the weekday row keeps its text height");
    manager->grab().save(directory + "/calendar-manager-expanded-editor.png");
    // The tooltip spells out the whole day.
    grid = cal->findChild<QTableView *>();
    const QPoint busyAt = grid->visualRect(busyCell(grid)).center();
    QHelpEvent help(QEvent::ToolTip, busyAt, grid->viewport()->mapToGlobal(busyAt));
    QApplication::sendEvent(grid->viewport(), &help);
    const QString tip = QToolTip::text();
    QToolTip::hideText();
    // In the day lists' order: untimed items before timed ones.
    require(tip.count('\n') == 5 && tip.endsWith("\n09:30 展开验证事项 1"),
            "the tooltip lists the day's items: " + tip);
    cal->expandButton->click();
    settle();
    require(dayItems->height() == compactDay && cal->height() == compactCalendar &&
                title->text() == "展开时保留的草稿" && hasEditorChanges() && managerSplit->sizes() == sizes,
            "collapsing restores the manager and keeps the draft");
    dirty = false;
    fillEditor();
    closeEditor();
    // Drops still land on the cell under the pointer in the tall rows.
    expandCalendar(cal, true);
    settle();
    const qint64 moved = store.all().first().id;
    for (auto index : {grid->model()->index(1, 0), grid->model()->index(6, 6)}) {
        // Dropping selects the day, which may turn the page; read the cell first.
        cal->setCurrentPage(busy.year(), busy.month());
        const int target = index.data().toInt();
        const QPoint at = grid->viewport()->mapTo(cal, grid->visualRect(index).center());
        QMimeData mime;
        mime.setData("application/x-lighttask-id", QByteArray::number(moved));
        QDragEnterEvent enter(at, Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(cal, &enter);
        QDropEvent drop(QPointF(at), Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(cal, &drop);
        Item stored;
        for (const auto &i : store.all())
            if (i.id == moved)
                stored = i;
        require(drop.isAccepted() && QDate::fromString(stored.date, Qt::ISODate).day() == target,
                "a drop on an expanded cell schedules that day");
    }
    // Both windows reopen the way they were left.
    expandCalendar(floatCal, true);
    settings.setValue("defaultView", "calendar");
    settings.sync();
    {
        Controller reopened(store, settings.fileName(), true);
        require(reopened.cal->expanded && reopened.floatCal->expanded &&
                    reopened.dayItems->maximumHeight() == 2 * ROW_HEIGHT &&
                    reopened.floating->height() == 720 && reopened.cal->expandButton->isChecked(),
                "expansion is remembered per window");
        require(reopened.floatCal->minimumHeight() == qRound(440 * reopened.floatingScale),
                QString("a reopened expanded calendar keeps its expanded height (%1 at scale %2)")
                    .arg(reopened.floatCal->minimumHeight())
                    .arg(reopened.floatingScale));
    }
    settings.setValue("defaultView", "tasks");
    settings.sync();
    {
        Controller reopened(store, settings.fileName(), true);
        require(!reopened.calendarView && !reopened.floatCal->expanded && reopened.floating->height() == 480 &&
                    reopened.settings.value("floatingCalendarExpanded").toBool(),
                "starting in lists stays compact while keeping the calendar expansion preference");
        reopened.switchButton->click();
        require(reopened.floatCal->expanded && reopened.floating->height() == 720,
                "the remembered expansion is applied when entering the calendar");
    }
    settings.setValue("defaultView", "calendar");
    settings.sync();
    // A window too tall for the screen once expanded is fitted to it on start.
    theme::textScale = 2.5;
    {
        Controller reopened(store, settings.fileName(), true);
        const QRect available = reopened.floating->screen()->availableGeometry(),
                    box = reopened.floating->frameGeometry();
        require(reopened.floatCal->expanded && box.height() <= available.height() &&
                    box.bottom() <= available.bottom() &&
                    reopened.floatCal->minimumHeight() == qRound(440 * reopened.floatingScale),
                QString("a reopened expanded window fits the screen (%1 tall, screen %2)")
                    .arg(box.height())
                    .arg(available.height()));
    }
    theme::textScale = 1.0;
    // Larger text: the manager cells still fit item rows.
    setDate(busy);
    theme::textScale = 1.5;
    qApp->setStyleSheet(theme::scaleText(theme::baseStyle));
    scaleManager();
    expandCalendar(cal, true);
    openEditor();
    require(inkBelowNumber(cal, "calendar-manager-expanded-text-150-cal.png") > managerInk + 40,
            "expanded cells name their items at 150% text");
    manager->grab().save(directory + "/calendar-manager-expanded-text-150.png");
    closeEditor();
    theme::textScale = 1.0;
    qApp->setStyleSheet(appStyle);
    scaleManager();
    expandCalendar(cal, false);
    expandCalendar(floatCal, false);
    settle();

    // A cell lists a day's items in the day list's order, with each plan's progress on that day.
    const QDate later = QDate::currentDate().addDays(7);
    settings.setValue("sortMode", "name");
    Item ahead;
    ahead.title = "A 计划";
    ahead.type = "plan";
    ahead.done = true;
    ahead.progress = 1;
    ahead.showCalendar = true;
    ahead.rule = {
        {"kind", "dates"}, {"mode", "week"}, {"days", QJsonArray{later.dayOfWeek()}}, {"missing", "skip"}};
    ahead.records = {
        {planBucket(ahead, later),
         QJsonObject{{"count", 1}, {"at", QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)}}}};
    const qint64 planId = store.save(ahead).id;
    Item behind;
    behind.title = "B 任务";
    behind.date = later.toString(Qt::ISODate);
    const qint64 taskId = store.save(behind).id;
    applyPreferences();
    setDate(later);
    settle();
    QList<qint64> cellOrder, listOrder;
    for (const auto &i : floatCal->itemsOn(later))
        cellOrder << i.id;
    for (int n = 0; n < floatDay->count(); ++n)
        listOrder << floatDay->item(n)->data(Qt::UserRole).toLongLong();
    require(listOrder == QList<qint64>{taskId, planId} && cellOrder == listOrder,
            "a cell lists the day's items in the day list's order");
    // Changing a setting keeps each plan's progress for today.
    bool planOpen = false;
    for (int n = 0; n < plans->count(); ++n)
        if (plans->item(n)->data(Qt::UserRole).toLongLong() == planId)
            planOpen = !plans->item(n)->data(Qt::UserRole + 3).toBool();
    require(planOpen, "a plan done on another day stays open today after a settings change");
    store.remove(planId);
    store.remove(taskId);
    settings.setValue("sortMode", "date");
    applyPreferences();
    setDate(QDate::currentDate());
}
