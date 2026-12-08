#include "app/controller.h"
#include "ui/widgets/smartentry.h"
#include "ui/widgets/widgettools.h"

void Controller::postponeSmokeTest(const QString &dir) {
    auto require = [](bool ok, const char *label) { if (!ok) throw std::runtime_error(label); };
    auto get = [this](qint64 id) {
        for (auto i : store.all()) if (i.id == id) return i;
        return Item{};
    };
    const auto previousDay = day;
    QList<qint64> created;
    auto task = [&](const QString &dateText) {
        Item i;
        i.title = "延期测试";
        i.date = dateText;
        i.time = "18:30";
        i.notes = "保留备注";
        i = store.save(i);
        created << i.id;
        return i;
    };
    selected = 0;
    dirty = false;
    fillEditor();
    for (const auto &pair : QList<QPair<QString, QString>>{{"2024-02-28", "2024-02-29"},
             {"2024-02-29", "2024-03-01"}, {"2026-12-31", "2027-01-01"},
             {"2020-01-01", "2020-01-02"}}) {
        auto i = task(pair.first);
        refresh();
        std::unique_ptr<QMenu> menu(tasks->createItemMenu(i.id));
        auto action = menu ? menu->findChild<QAction *>("postponeDay") : nullptr;
        require(action && action->isEnabled(), "dated task offers postpone menu");
        action->trigger();
        const auto saved = get(i.id);
        require(saved.date == pair.second && saved.time == i.time && saved.notes == i.notes,
                "postpone handles leap day, year boundary and overdue without changing fields");
        require(day == previousDay && selected == 0, "postpone does not navigate or select");
    }
    auto i = task(QDate::currentDate().toString(Qt::ISODate));
    refresh();
    for (auto list : {tasks, all, dayItems, floatDay}) {
        std::unique_ptr<QMenu> menu(list->createItemMenu(i.id));
        require(menu && menu->findChild<QAction *>("postponeDay"), "shared list postpone menu");
    }
    postponeDay(i.id, tasks);
    postponeDay(i.id, tasks);
    require(get(i.id).date == QDate::currentDate().addDays(2).toString(Qt::ISODate), "consecutive postpones reread date");

    selected = i.id;
    refresh();
    notes->setPlainText("未保存的备注");
    const auto draft = editorContents();
    const auto savedDate = get(i.id).date;
    postponeDay(i.id, tasks);
    require(get(i.id).date == savedDate && editorContents() == draft &&
                editor->findChild<QFrame *>("draftAttention"), "own draft blocks postpone and highlights editor");
    manager->grab().save(dir + "/postpone-draft-blocked.png");
    auto other = task("2026-01-31");
    postponeDay(other.id, tasks);
    require(get(other.id).date == "2026-02-01" && editorContents() == draft && selected == i.id,
            "other draft survives postpone");
    dirty = false;
    fillEditor();
    postponeDay(i.id, tasks);
    require(get(i.id).date != savedDate && date->text() == get(i.id).date, "clean editor follows postponed date");

    for (int variant = 0; variant < 3; ++variant) {
        auto excluded = task(variant == 0 ? QString() : "2026-01-01");
        if (variant == 1) excluded.done = true;
        if (variant == 2) excluded.type = "plan";
        excluded = store.save(excluded);
        // Fill directly so global completed filters cannot conceal a missing menu check.
        TaskList list;
        list.fill({excluded});
        std::unique_ptr<QMenu> menu(list.createItemMenu(excluded.id));
        require(menu && !menu->findChild<QAction *>("postponeDay"), "excluded items have no postpone entry");
        postponeDay(excluded.id, tasks);
        require(get(excluded.id).date == excluded.date, "controller also rejects excluded items");
    }
    settingsPreview = true;
    postponeDay(other.id, tasks);
    settingsPreview = false;
    require(get(other.id).date == "2026-02-01", "preview blocks postpone");
    // A stale menu must not postpone a task completed after the menu was opened.
    refresh();
    std::unique_ptr<QMenu> stale(tasks->createItemMenu(other.id));
    auto completed = get(other.id);
    completed.done = true;
    store.save(completed);
    stale->findChild<QAction *>("postponeDay")->trigger();
    require(get(other.id).date == completed.date, "postpone revalidates stale menus");

    const auto connection = "postpone-test-" + QUuid::createUuid().toString();
    {
        auto db = QSqlDatabase::addDatabase("QSQLITE", connection);
        db.setDatabaseName(dir + "/tasks.sqlite");
        require(db.open(), "open failure injection connection");
        QSqlQuery query(db);
        require(query.exec(QString("CREATE TRIGGER postpone_failure BEFORE UPDATE ON items WHEN OLD.id=%1 "
                                   "BEGIN SELECT RAISE(ABORT,'postpone failure'); END").arg(i.id)), "create postpone failure trigger");
        const auto beforeFailure = get(i.id).date;
        bool rejected = false;
        try { postponeDay(i.id, tasks); } catch (const std::exception &) { rejected = true; }
        require(rejected && get(i.id).date == beforeFailure, "failed save preserves date");
        require(query.exec("DROP TRIGGER postpone_failure"), "remove postpone failure trigger");
        db.close();
    }
    QSqlDatabase::removeDatabase(connection);
    selected = 0;
    dirty = false;
    for (auto id : created) store.remove(id);
    day = previousDay;
    refresh();
}
#include "ui/windows/settings.h"
#ifdef Q_OS_WIN
#include <windows.h>
#include <shellapi.h>
#endif

namespace {
// Counts drag starts without running a real drag loop.
class DragProbe : public TaskList {
  public:
    int drags = 0;

  protected:
    void startDrag(Qt::DropActions) override {
        ++drags;
    }
};
} // namespace

// Floating list, calendar and title gestures each trigger exactly the action they are meant to (#18).
void Controller::interactionSmokeTest(const QString &dir) {
    auto require = [](bool ok, const char *why) {
        if (!ok)
            throw std::runtime_error(why);
    };
    const QDate today = QDate::currentDate();
    store.clearItems();
    settings.setValue("sortMode", "date");
    settings.setValue("showCompleted", true);
    settings.setValue("retentionHours", 48);
    dirty = false;
    selected = 0;
    day = today;
    fillEditor();
    closeEditor();
    calendarView = false;
    stack->setCurrentIndex(0);
    floating->show();
    floating->resize(420, 480);
    scaleFloating(true);
    auto make = [&](const QString &title, QDate date = {}) {
        Item i;
        i.title = title;
        i.date = date.isValid() ? date.toString(Qt::ISODate) : QString();
        return store.save(i).id;
    };
    // Dated items sort first, so completing the first row moves the next one under the pointer.
    const qint64 a = make("交互甲", today), c = make("交互丙", today), b = make("交互乙");
    const qint64 later = make("交互丁", today.addDays(6));
    auto stored = [&](qint64 id) {
        for (auto i : store.all())
            if (i.id == id)
                return i;
        return Item{};
    };
    auto reset = [&] {
        dirty = false;
        selected = 0;
        day = today;
        fillEditor();
        closeEditor();
        manager->hide();
        for (auto id : {a, b, c}) {
            auto i = stored(id);
            i.done = false;
            store.save(i);
        }
        refresh();
        tasks->setCurrentRow(-1);
        QApplication::processEvents();
    };
    QStringList calls;
    const auto edit = tasks->edit, complete = tasks->complete;
    bool independentEditor = false;
    tasks->edit = [&, edit](qint64 id) {
        calls << "edit";
        // The floating list opens the independent editor; note what opened, then close it.
        QTimer::singleShot(0, this, [&] {
            independentEditor = itemWindow && !manager->isVisible();
            if (itemWindow)
                itemWindow->close();
        });
        edit(id);
    };
    tasks->complete = [&, complete](qint64 id) {
        calls << "complete";
        complete(id);
    };
    auto send = [](QWidget *w, QEvent::Type type, QPoint p, Qt::MouseButton button, Qt::MouseButtons held) {
        QMouseEvent event(type, p, w->mapToGlobal(p), button, held, Qt::NoModifier);
        QApplication::sendEvent(w, &event);
    };
    auto at = [&](TaskList *list, qint64 id, int x) {
        for (int n = 0; n < list->count(); ++n)
            if (list->item(n)->data(Qt::UserRole).toLongLong() == id)
                return QPoint(x, list->visualItemRect(list->item(n)).center().y());
        throw std::runtime_error("row missing");
    };
    auto view = tasks->viewport();
    auto click = [&](QPoint p) {
        send(view, QEvent::MouseButtonPress, p, Qt::LeftButton, Qt::LeftButton);
        send(view, QEvent::MouseButtonRelease, p, Qt::LeftButton, Qt::NoButton);
    };
    const int check = 17, body = 150;

    // D1: a double click on the circle completes one item, not the row that slides under it.
    reset();
    calls.clear();
    click(at(tasks, a, check));
    send(view, QEvent::MouseButtonDblClick, at(tasks, a, check), Qt::LeftButton, Qt::LeftButton);
    send(view, QEvent::MouseButtonRelease, at(tasks, a, check), Qt::LeftButton, Qt::NoButton);
    require(stored(a).done && !stored(c).done && calls == QStringList{"complete"},
            "double click on a circle completes only that item");
    // D2: press and release must land in the same zone.
    reset();
    calls.clear();
    for (auto [from, to] : {QPair<int, int>{33, 27}, {27, 33}}) {
        send(view, QEvent::MouseButtonPress, at(tasks, a, from), Qt::LeftButton, Qt::LeftButton);
        send(view, QEvent::MouseMove, at(tasks, a, to), Qt::NoButton, Qt::LeftButton);
        send(view, QEvent::MouseButtonRelease, at(tasks, a, to), Qt::LeftButton, Qt::NoButton);
    }
    require(calls.isEmpty() && !stored(a).done, "a click that crosses the circle edge does nothing");
    // D3: the event's own position decides, wherever the pointer is now.
    reset();
    calls.clear();
    const QPoint home = floating->pos();
    floating->move(30000, 30000);
    click(at(tasks, a, body));
    require(calls.isEmpty() && !stored(a).done && !itemWindow, "a floating body click has no action");
    tasks->edit(a);
    require(independentEditor, "the full edit entry opens the independent editor, not the manager");
    floating->move(home);
    reset();
    const auto originalName = stored(a).title;
    auto beforeRename = Store::json(stored(a));
    send(view, QEvent::MouseButtonDblClick, at(tasks, a, body), Qt::LeftButton, Qt::LeftButton);
    auto inlineName = tasks->findChild<QLineEdit *>("inlineItemName");
    require(inlineName && inlineName->isVisible() && !itemWindow, "double click opens an inline name editor");
    inlineName->setText("行内改名验证");
    tasks->grab().save(dir + "/floating-inline-name.png");
    QKeyEvent renameEnter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
    QInputMethodEvent namePreedit("ming", {});
    QApplication::sendEvent(inlineName, &namePreedit);
    QApplication::sendEvent(inlineName, &renameEnter);
    require(stored(a).title == originalName && inlineName->isVisible(), "IME candidate Enter does not save the name");
    QInputMethodEvent nameCommit;
    QApplication::sendEvent(inlineName, &nameCommit);
    QApplication::sendEvent(inlineName, &renameEnter);
    auto afterRename = Store::json(stored(a));
    require(afterRename.take("title") == "行内改名验证", "Enter saves the inline name");
    beforeRename.remove("title");
    require(afterRename == beforeRename, "inline rename changes only the name");
    QApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    send(view, QEvent::MouseButtonDblClick, at(tasks, a, body), Qt::LeftButton, Qt::LeftButton);
    inlineName = tasks->findChild<QLineEdit *>("inlineItemName");
    inlineName->setText("不应保存的改名");
    QKeyEvent renameEscape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QApplication::sendEvent(inlineName, &renameEscape);
    require(stored(a).title == "行内改名验证", "Escape cancels inline rename");
    tasks->renameItem(a, originalName);
    const auto deleteId = make("右键删除验证", today);
    refresh();
    auto itemMenu = tasks->createItemMenu(deleteId);
    require(itemMenu->actions().size() == 5 && itemMenu->actions()[0]->text() == "置顶" &&
                itemMenu->actions()[1]->text() == "编辑事项" && itemMenu->actions()[2]->text() == "延期一天" &&
                itemMenu->actions()[3]->isSeparator() && itemMenu->actions()[4]->text() == "删除",
            "floating menu has pin, edit, postpone and separated delete in order");
    itemMenu->setAttribute(Qt::WA_DontShowOnScreen);
    itemMenu->popup(QPoint(100, 100));
    QApplication::processEvents();
    itemMenu->grab().save(dir + "/floating-item-menu.png");
    itemMenu->hide();
    QTimer::singleShot(0, this, [] {
        if (auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            box->button(QMessageBox::No)->click();
    });
    itemMenu->findChild<QAction *>("deleteItem")->trigger();
    require(stored(deleteId).id == deleteId, "cancelled deletion keeps the item");
    QTimer::singleShot(0, this, [] {
        if (auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            box->button(QMessageBox::Yes)->click();
    });
    itemMenu->findChild<QAction *>("deleteItem")->trigger();
    require(stored(deleteId).id == 0, "confirmed context deletion removes the item");
    delete itemMenu;
    // D12: in settings preview the circle does nothing.
    reset();
    calls.clear();
    settingsDialog();
    click(at(tasks, a, check));
    settingsWindow->reject();
    QApplication::processEvents();
    require(calls.isEmpty() && !stored(a).done, "preview circle neither completes nor opens the item");
    // In preview nothing can be dragged, but a press that moves past the drag distance is still no click.
    settingsDialog();
    send(view, QEvent::MouseButtonPress, at(tasks, a, body), Qt::LeftButton, Qt::LeftButton);
    send(view, QEvent::MouseMove, at(tasks, a, body + 25), Qt::NoButton, Qt::LeftButton);
    send(view, QEvent::MouseButtonRelease, at(tasks, a, body + 25), Qt::LeftButton, Qt::NoButton);
    settingsWindow->reject();
    QApplication::processEvents();
    require(calls.isEmpty(), "a drag in preview does not open the item");
    // D4: only the left button drags an item.
    {
        DragProbe probe;
        probe.setAttribute(Qt::WA_DontShowOnScreen);
        probe.resize(300, 120);
        probe.fill({stored(a), stored(b)});
        probe.show();
        QApplication::processEvents();
        for (auto button : {Qt::RightButton, Qt::MiddleButton, Qt::LeftButton}) {
            const QPoint p = at(&probe, a, body);
            send(probe.viewport(), QEvent::MouseButtonPress, p, button, button);
            send(probe.viewport(), QEvent::MouseMove, p + QPoint(8, 0), Qt::NoButton, button);
            send(probe.viewport(), QEvent::MouseMove, p + QPoint(25, 0), Qt::NoButton, button);
            send(probe.viewport(), QEvent::MouseButtonRelease, p + QPoint(25, 0), button, Qt::NoButton);
        }
        require(probe.drags == 1, "right and middle drags do not reschedule");
    }
    // D6: keyboard position survives completion and refresh; held Space toggles once; headings are skipped.
    reset();
    tasks->setFocus();
    tasks->setCurrentRow(tasks->row(tasks->itemAt(at(tasks, a, body))));
    for (bool repeat : {false, true}) {
        QKeyEvent space(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier, " ", repeat);
        QApplication::sendEvent(tasks, &space);
    }
    updateLists();
    require(stored(a).done && tasks->currentItem() &&
                tasks->currentItem()->data(Qt::UserRole).toLongLong() == a &&
                tasks->currentItem()->isSelected(),
            "Space completes once and the keyboard stays on the item, still highlighted");
    // The same after an item was opened and its editor closed: the keyboard row is not pulled back to it.
    reset();
    QTimer::singleShot(0, this, [&] {
        if (itemWindow)
            itemWindow->close();
    });
    editFloatingItem(a);
    tasks->setFocus();
    tasks->setCurrentRow(tasks->row(tasks->itemAt(at(tasks, c, body))));
    QKeyEvent space(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier, " ");
    QApplication::sendEvent(tasks, &space);
    updateLists();
    require(selected == a && stored(c).done && !stored(a).done && tasks->currentItem() &&
                tasks->currentItem()->data(Qt::UserRole).toLongLong() == c,
            "after the editor closes, refreshing keeps the keyboard row");
    QApplication::sendEvent(tasks, &space);
    require(!stored(c).done && !stored(a).done, "the next Space toggles the same item, not the opened one");
    reset();
    all->setCurrentRow(all->row(all->itemAt(at(all, later, body))));
    store.remove(later);
    refresh();
    require(all->currentItem() && all->currentItem()->data(Qt::UserRole).toLongLong(),
            "a removed row hands the keyboard to a neighbouring item, never a heading");
    const qint64 dated = make("交互戊", today.addDays(6));
    // D5: opening an item keeps the selected day.
    reset();
    choose(dated);
    require(day == today, "opening an item keeps the selected day");
    // D8: a panel in a hidden manager does not follow the floating calendar.
    reset();
    choose(a);
    title->setText("交互甲 草稿");
    manager->hide();
    int prompts = 0;
    QTimer watch;
    watch.setInterval(0);
    QMessageBox::StandardButton answer = QMessageBox::Cancel;
    bool saveOffered = true;
    connect(&watch, &QTimer::timeout, this, [&] {
        if (auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
            ++prompts;
            saveOffered = box->button(QMessageBox::Save) != nullptr;
            box->button(answer)->click();
        }
    });
    watch.start();
    setDate(today.addDays(3));
    require(prompts == 0 && selected == a && title->text() == "交互甲 草稿",
            "hidden manager panel keeps its item while the floating calendar browses");
    // D10: after Cancel the list highlight returns to the item being edited.
    tasks->edit(b);
    require(prompts == 1 && selected == a && tasks->currentItem() &&
                tasks->currentItem()->data(Qt::UserRole).toLongLong() == a,
            "Cancel returns the highlight to the edited item");
    // D13: settings preview offers no Save that would do nothing.
    settingsDialog();
    tasks->edit(b);
    settingsWindow->reject();
    QApplication::processEvents();
    require(prompts == 2 && !saveOffered && selected == a, "preview prompt offers only discard or cancel");
    watch.stop();
    // D7: the independent editor keeps its item while the calendar, drops and quick add are used.
    reset();
    bool kept = false;
    QTimer::singleShot(0, this, [&] {
        if (!itemWindow)
            return;
        setDate(today.addDays(2));
        schedule(b, today.addDays(4));
        add("交互快速添加");
        kept = selected == a && title->text() == "交互甲" && stored(b).date == today.addDays(4).toString(Qt::ISODate);
        itemWindow->close();
    });
    editFloatingItem(a);
    require(kept, "independent editor keeps its item");
    // A quick add leaves the independent editor's draft alone, without asking.
    reset();
    prompts = 0;
    answer = QMessageBox::Cancel;
    watch.start();
    bool draftKept = false;
    QTimer::singleShot(0, this, [&] {
        if (!itemWindow)
            return;
        title->setText("交互甲 草稿");
        const bool added = add("交互快速添加二");
        draftKept =
            added && prompts == 0 && selected == a && title->text() == "交互甲 草稿" && hasEditorChanges();
        itemWindow->close();
    });
    editFloatingItem(a);
    watch.stop();
    require(draftKept, "a quick add keeps the independent editor's draft without asking");
    // D9: a press right after a click still drags the window.
    reset();
    auto handle = floatDate;
    const QPoint start = handle->rect().center(), before = floating->pos();
    send(handle, QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
    send(handle, QEvent::MouseButtonRelease, start, Qt::LeftButton, Qt::NoButton);
    send(handle, QEvent::MouseButtonDblClick, start, Qt::LeftButton, Qt::LeftButton);
    send(handle, QEvent::MouseMove, start + QPoint(12, 9), Qt::NoButton, Qt::LeftButton);
    send(handle, QEvent::MouseButtonRelease, start + QPoint(12, 9), Qt::LeftButton, Qt::NoButton);
    require(floating->pos() == before + QPoint(12, 9), "drag right after a click moves the window");
    floating->move(before);
    // The add button's corner is not covered by the size grip.
    auto grip = floating->findChild<QSizeGrip *>();
    auto quickAdd = stack->currentWidget()->findChild<QPushButton *>("quickAdd");
    const QRect overlap = QRect(grip->mapTo(floating, QPoint()), grip->size()) &
                          QRect(quickAdd->mapTo(floating, QPoint()), quickAdd->size());
    require(overlap.isEmpty() || floating->childAt(overlap.center()) == quickAdd, "add button corner is clickable");
    // Rule: actions on another item leave the draft alone; the draft's own circle completes it and keeps the draft.
    reset();
    choose(a);
    title->setText("交互甲 草稿");
    manager->hide();
    prompts = 0;
    watch.start();
    click(at(tasks, b, check));
    schedule(c, today.addDays(5));
    tasks->togglePin(b);
    click(at(tasks, a, check));
    require(prompts == 0 && stored(b).done && stored(b).pinned &&
                stored(c).date == today.addDays(5).toString(Qt::ISODate) && stored(a).done && selected == a &&
                title->text() == "交互甲 草稿",
            "completing, pinning and rescheduling do not ask about the draft");
    saveEditor();
    require(stored(a).done && stored(a).title == "交互甲 草稿", "saving the draft keeps its own completion");
    // Pinning or rescheduling the draft's own item still asks; Cancel leaves the item and the draft.
    title->setText("交互甲 草稿二");
    prompts = 0;
    answer = QMessageBox::Cancel;
    tasks->togglePin(a);
    schedule(a, today.addDays(9));
    require(prompts == 2 && !stored(a).pinned && stored(a).date == today.toString(Qt::ISODate) &&
                title->text() == "交互甲 草稿二" && selected == a,
            "pinning or rescheduling the draft's own item asks first");
    dirty = false;
    fillEditor();
    watch.stop();
    for (auto id : {a, b, c}) {
        auto i = stored(id);
        i.pinned = false;
        i.title = id == a ? "交互甲" : i.title;
        store.save(i);
    }
    // Rule: count and cumulative plans have no date to drag to; interval and chosen-day plans do.
    {
        QList<Item> plans;
        for (auto kind : {"quota", "total", "interval", "dates"}) {
            Item plan;
            plan.type = "plan";
            plan.title = QString("交互计划 ") + kind;
            plan.rule = {{"kind", kind}, {"period", "day"}, {"first", today.toString(Qt::ISODate)}, {"interval", 2},
                         {"basis", "fixed"}, {"mode", "week"}, {"days", QJsonArray{1}}, {"missing", "skip"},
                         {"start", ""}, {"end", ""}};
            plan.id = store.save(plan).id;
            plans << plan;
        }
        DragProbe probe;
        int clicks = 0;
        probe.edit = probe.complete = [&](qint64) { ++clicks; };
        probe.setAttribute(Qt::WA_DontShowOnScreen);
        probe.resize(300, 200);
        probe.fill(plans);
        probe.show();
        QApplication::processEvents();
        for (const auto &plan : plans) {
            const QPoint p = at(&probe, plan.id, body);
            send(probe.viewport(), QEvent::MouseButtonPress, p, Qt::LeftButton, Qt::LeftButton);
            send(probe.viewport(), QEvent::MouseMove, p + QPoint(8, 0), Qt::NoButton, Qt::LeftButton);
            send(probe.viewport(), QEvent::MouseMove, p + QPoint(25, 0), Qt::NoButton, Qt::LeftButton);
            send(probe.viewport(), QEvent::MouseButtonRelease, p + QPoint(25, 0), Qt::LeftButton, Qt::NoButton);
        }
        const auto before = stored(plans[0].id);
        refresh();
        schedule(plans[0].id, today.addDays(3));
        require(probe.drags == 2, qPrintable(QString("only interval and chosen-day plans drag (%1)").arg(probe.drags)));
        require(clicks == 0,
                "a press moved past the drag distance is no click, whether or not the item drags");
        require(stored(plans[0].id).rule == before.rule && stored(plans[0].id).date == before.date,
                "a count plan does not reschedule");
        for (const auto &plan : plans)
            store.remove(plan.id);
        // A plan saved before plans had rules moves by its date, like a task.
        Item legacy;
        legacy.type = "plan";
        legacy.title = "交互旧计划";
        legacy.date = today.toString(Qt::ISODate);
        legacy.target = 2;
        legacy.id = store.save(legacy).id;
        refresh();
        schedule(legacy.id, today.addDays(3));
        require(reschedulable(legacy) && stored(legacy.id).date == today.addDays(3).toString(Qt::ISODate) &&
                    stored(legacy.id).rule.isEmpty(),
                "a plan without a rule reschedules by its date");
        store.remove(legacy.id);
    }
    tasks->edit = edit;
    tasks->complete = complete;
    reset();
    // #2: menus opened from the floating window stay opaque and legible whatever the window's opacity.
    settings.setValue("opacity", 0);
    settings.setValue("textOpacity", 45);
    applyFloatingAppearance();
    auto spare = new QMenu(floatCal);
    spare->addAction("月份");
    for (QMenu *menu : {tasks->createItemMenu(a), spare,
                        stack->currentWidget()->findChild<SmartEntry *>()->createStandardContextMenu()}) {
        menu->setAttribute(Qt::WA_DontShowOnScreen);
        menu->popup(QPoint(100, 100));
        QApplication::processEvents();
        const QImage image = menu->grab().toImage();
        const QColor inside = image.pixelColor(6, image.height() / 2);
        require(inside.alpha() == 255 && inside.lightness() > 240 &&
                    menu->palette().color(QPalette::WindowText).alpha() == 255,
                "menus from the floating window stay opaque");
        delete menu;
    }
    settings.setValue("opacity", 100);
    settings.setValue("textOpacity", 100);
    applyFloatingAppearance();

    // The view title switches pages; only manager/settings remain as icons.
    auto config = floating->findChild<QPushButton *>("floatingSettings");
    auto openManager = floating->findChild<QPushButton *>("openManager");
    require(config && openManager && switchButton->text() == "任务" && switchButton->icon().isNull() &&
                switchButton->accessibleName() == "切换到日历" && switchButton->toolTip().isEmpty() &&
                switchButton->cursor().shape() == Qt::PointingHandCursor &&
                openManager->accessibleName() == "打开管理窗口" && config->accessibleName() == "设置",
            "clickable view title without tooltip and two named icons");
    switchButton->click();
    require(calendarView && switchButton->text() == "日历" && switchButton->accessibleName() == "返回任务列表",
            "view switch updates its title");
    switchButton->click();
    // Text colour and halo round-trip through settings; the halo applies only below the threshold.
    settingsDialog();
    auto tone = settingsWindow->findChild<QComboBox *>("setting_floatingText");
    auto halo = settingsWindow->findChild<QCheckBox *>("setting_floatingHalo");
    auto opacity = settingsWindow->findChild<QSlider *>("setting_opacity");
    require(tone && halo && halo->isChecked() && tone->currentData() == "dark", "legibility settings default");
    auto haloOn = [&] {
        return switchButton->parentWidget()->graphicsEffect() && stack->graphicsEffect();
    };
    opacity->setValue(qRound(HALO_BELOW * 100));
    require(!haloOn() && foregroundColor(tasks, theme::color("ink-muted")) == theme::color("ink-muted"),
            "no halo at the threshold");
    opacity->setValue(qRound(HALO_BELOW * 100) - 1);
    require(haloOn() && foregroundColor(tasks, theme::color("ink-muted")).rgb() == theme::color("ink").rgb(),
            "halo and full ink below the threshold");
    tone->setCurrentIndex(tone->findData("light"));
    opacity->setValue(20);
    require(settings.value("floatingText") == "light" &&
                foregroundColor(tasks, theme::color("ink")).rgb() == QColor("#f5f7fa").rgb(),
            "light text persists and applies");
    QImage dark(floating->size(), QImage::Format_RGB32);
    {
        QPainter painter(&dark);
        QLinearGradient gradient(0, 0, dark.width(), dark.height());
        gradient.setColorAt(0, QColor("#10141c"));
        gradient.setColorAt(1, QColor("#2a3242"));
        painter.fillRect(dark.rect(), gradient);
        painter.drawImage(0, 0, floating->grab().toImage());
    }
    dark.save(dir + "/floating-light-text-20-over-dark.png");
    // Opaque, the calendar page's day list is a dark panel under light text too.
    opacity->setValue(100);
    stack->setCurrentIndex(1);
    setDate(today.addDays(40));
    QApplication::processEvents();
    const QImage lightCalendar = floating->grab().toImage();
    lightCalendar.save(dir + "/floating-light-text-calendar.png");
    require(floatDay->count() == 0 &&
                lightCalendar.pixelColor(floatDay->mapTo(floating, QPoint(4, floatDay->height() / 2)))
                        .lightness() < 80,
            "the day list is a dark panel under light text");
    stack->setCurrentIndex(0);
    setDate(today);
    opacity->setValue(20);
    tone->setCurrentIndex(tone->findData("dark"));
    {
        QPainter painter(&dark);
        QLinearGradient gradient(0, 0, dark.width(), dark.height());
        gradient.setColorAt(0, QColor("#10141c"));
        gradient.setColorAt(1, QColor("#2a3242"));
        painter.fillRect(dark.rect(), gradient);
        painter.drawImage(0, 0, floating->grab().toImage());
    }
    dark.save(dir + "/floating-halo-20-over-dark.png");
    halo->setChecked(false);
    require(settings.value("floatingHalo") == false && !haloOn(), "halo can be turned off");
    settingsWindow->findChild<QListWidget *>("settingsNavigation")->setCurrentRow(0);
    for (auto button : settingsWindow->findChildren<QPushButton *>())
        if (button->text() == "恢复本页默认值")
            button->click();
    require(halo->isChecked() && tone->currentData() == "dark" && !haloOn(), "page reset restores the defaults");
    settingsWindow->reject();
    QApplication::processEvents();

    // #17: the application icon reaches every window, the tray's source and the executable itself.
    const auto sizes = qApp->windowIcon().availableSizes();
    require(sizes.contains(QSize(16, 16)) && sizes.contains(QSize(24, 24)) && sizes.contains(QSize(256, 256)) &&
                floating->windowIcon().pixmap(16, 16).toImage().pixelColor(8, 1) ==
                    QImage(":/theme/app-icon-16.png").pixelColor(8, 1),
            "application icon set on the windows");
#ifdef Q_OS_WIN
    const auto exe = QDir::toNativeSeparators(QCoreApplication::applicationFilePath()).toStdWString();
    require(ExtractIconExW(exe.c_str(), -1, nullptr, nullptr, 0) >= 1, "the executable carries the icon");
#endif
}

void Controller::planFeedbackSmokeTest(const QString &directory) {
    const auto require = [](bool ok, const char *why) {
        if (!ok)
            throw std::runtime_error(why);
    };
    const auto pause = [](int milliseconds) {
        QEventLoop loop;
        QTimer::singleShot(milliseconds, &loop, &QEventLoop::quit);
        loop.exec();
    };
    const auto rowFor = [](TaskList *list, qint64 id) -> QListWidgetItem * {
        for (int n = 0; n < list->count(); ++n)
            if (list->item(n)->data(Qt::UserRole).toLongLong() == id)
                return list->item(n);
        return nullptr;
    };
    const auto click = [&](TaskList *list, qint64 id) {
        auto row = rowFor(list, id);
        require(row != nullptr, "ring click row exists");
        list->scrollToItem(row);
        QApplication::processEvents();
        const QPoint at(scaled(list, 17), list->visualItemRect(row).center().y());
        QMouseEvent press(QEvent::MouseButtonPress, at, list->viewport()->mapToGlobal(at),
                           Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QMouseEvent release(QEvent::MouseButtonRelease, at, list->viewport()->mapToGlobal(at),
                             Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(list->viewport(), &press);
        QApplication::sendEvent(list->viewport(), &release);
    };
    const QDate today = QDate::currentDate();
    const auto stored = [&](qint64 id, QDate date = QDate::currentDate()) {
        for (const auto &i : store.all())
            if (i.id == id)
                return planState(i, date);
        return Item{};
    };
    const auto oldShow = settings.value("showCompleted", true), oldRows = settings.value("planRows", 2);
    dirty = false;
    selected = 0;
    closeEditor();
    store.clearItems();
    settings.setValue("showCompleted", true);
    settings.setValue("planRows", 6);
    applyPreferences();
    manager->show();
    manager->resize(1180, 780);
    floating->show();
    calendarView = false;
    stack->setCurrentIndex(0);
    Item task;
    task.title = "圆环普通任务";
    task.date = today.toString(Qt::ISODate);
    task.id = store.save(task).id;
    Item quota;
    quota.type = "plan";
    quota.title = "圆环三次计划";
    quota.target = 3;
    quota.showCalendar = true;
    quota.rule = {{"kind", "quota"}, {"period", "week"}, {"start", today.addDays(-14).toString(Qt::ISODate)}};
    quota.id = store.save(quota).id;
    QList<qint64> samples;
    for (int goal : {1, 12, 13}) {
        Item sample;
        sample.type = "plan";
        sample.title = QString("圆环 %1 次示例").arg(goal);
        sample.target = goal;
        sample.progress = goal / 2;
        sample.id = store.save(sample).id;
        samples << sample.id;
    }
    refresh();
    // Render independently of animation clocks: partial fills must be visible at small icon sizes.
    QImage examples(340, 180, QImage::Format_ARGB32_Premultiplied);
    examples.fill(Qt::white);
    QWidget sampleWindow;
    sampleWindow.setProperty("uiScale", 1.5);
    sampleWindow.setProperty("lightText", true);
    sampleWindow.setProperty("strongInk", true);
    sampleWindow.setProperty("surfaceOpacity", 0.0);
    sampleWindow.setProperty("foregroundOpacity", .4);
    TaskList sampleList(&sampleWindow);
    QImage lightExamples(510, 270, QImage::Format_ARGB32_Premultiplied);
    lightExamples.fill(QColor("#1f2328"));
    QImage transparentExamples(510, 270, QImage::Format_ARGB32_Premultiplied);
    transparentExamples.fill(Qt::transparent);
    const QList<QPair<int, int>> amounts{{0, 3}, {1, 3}, {2, 3}, {3, 3}, {6, 12}, {6, 13}};
    QList<int> blueCounts;
    for (int n = 0; n < amounts.size(); ++n) {
        const int progress = amounts[n].first, goal = amounts[n].second;
        QStandardItemModel model(1, 1);
        const QModelIndex index = model.index(0, 0);
        model.setData(index, QString("圆环 %1/%2").arg(progress).arg(goal));
        model.setData(index, -100 - n, Qt::UserRole);
        model.setData(index, QColor("#6b97c6"), Qt::UserRole + 1);
        model.setData(index, true, Qt::UserRole + 2);
        model.setData(index, progress == goal, Qt::UserRole + 3);
        model.setData(index, progress, Qt::UserRole + 8);
        model.setData(index, goal, Qt::UserRole + 9);
        QImage row(340, 30, QImage::Format_ARGB32_Premultiplied);
        row.fill(Qt::white);
        QStyleOptionViewItem option;
        option.rect = row.rect();
        option.widget = all;
        option.font = all->font();
        {
            QPainter painter(&row);
            all->itemDelegate()->paint(&painter, option, index);
        }
        int blue = 0;
        for (int x = 7; x < 27; ++x)
            for (int y = 4; y < 25; ++y) {
                const QColor color = row.pixelColor(x, y);
                blue += color.blue() > color.red() + 50 && color.blue() > color.green() + 20;
            }
        blueCounts << blue;
        QPainter painter(&examples);
        painter.drawImage(0, n * 30, row);
        QImage lightRow(510, 45, QImage::Format_ARGB32_Premultiplied);
        lightRow.fill(Qt::transparent);
        option.rect = lightRow.rect();
        option.widget = &sampleList;
        option.font.setPixelSize(qRound(all->font().pixelSize() * 1.5));
        {
            QPainter lightPainter(&lightRow);
            sampleList.itemDelegate()->paint(&lightPainter, option, index);
        }
        QPainter lightPainter(&lightExamples), transparentPainter(&transparentExamples);
        lightPainter.drawImage(0, n * 45, lightRow);
        transparentPainter.drawImage(0, n * 45, lightRow);
    }
    require(blueCounts[0] == 0 && blueCounts[1] > 0 && blueCounts[2] > blueCounts[1] &&
                blueCounts[3] > blueCounts[2] && blueCounts[4] > 0 && blueCounts[5] > 0,
            "segmented and continuous rings visibly represent their progress");
    examples.save(directory + "/ring-examples.png");
    lightExamples.save(directory + "/ring-examples-light-150.png");
    transparentExamples.save(directory + "/ring-examples-transparent-150.png");
    click(all, task.id);
    require(stored(task.id).done && all->feedbackFrame(task.id).has_value(), "task saves before ring animation");
    pause(70);
    auto frame = all->feedbackFrame(task.id);
    require(frame && frame->fraction > 0 && frame->fraction < 1 && frame->tick == 0,
            "task ring has an intermediate fill before the checkmark");
    all->viewport()->grab().save(directory + "/ring-task-filling.png");
    pause(260);
    click(all, task.id);
    pause(60);
    frame = all->feedbackFrame(task.id);
    require(!stored(task.id).done && frame && frame->fraction > 0 && frame->fraction < 1,
            "undoing a task reverses the ring");
    pause(260);
    click(all, quota.id);
    require(stored(quota.id).progress == 1 && !stored(quota.id).done, "plan ring click records exactly once");
    pause(60);
    frame = all->feedbackFrame(quota.id);
    require(frame && frame->fraction > 0 && frame->fraction < 1.0 / 3 && frame->tick == 0,
            "partial plan fills a segment without a completion check");
    const qreal partial = frame->fraction;
    click(all, quota.id);
    frame = all->feedbackFrame(quota.id);
    require(stored(quota.id).progress == 2 && frame && qAbs(frame->fraction - partial) < .12,
            "rapid progress continues from the currently displayed fill");
    pause(330);
    auto toast = manager->findChild<QWidget *>("planFeedbackToast");
    require(!toast || !toast->isVisible(), "visible rows do not show routine text popups");
    click(all, quota.id);
    pause(220);
    frame = all->feedbackFrame(quota.id);
    require(stored(quota.id).done && frame && frame->fraction == 1 && frame->tick > 0 && frame->tick < 1,
            "completed plan fills the ring before drawing the checkmark");
    require(!all->feedbackFrame(task.id), "reordering never transfers animation to another item");
    pause(110);
    manager->grab().save(directory + "/rings-manager.png");
    click(all, quota.id);
    pause(60);
    require(stored(quota.id).progress == 0 && !stored(quota.id).done && all->feedbackFrame(quota.id)->fraction > 0,
            "completed plan reset empties its ring gradually");
    pause(270);
    // Historical calendar progress must use the clicked day, rather than today's bucket.
    const QDate historical = today.addDays(-7);
    setDate(historical);
    click(dayItems, quota.id);
    require(stored(quota.id, historical).progress == 1 && stored(quota.id).progress == 0 &&
                dayItems->feedbackFrame(quota.id).has_value(), "day list animates the correct historical occurrence");
    pause(330);
    setDate(today);
    // Keyboard Space and preview keep their existing semantics.
    all->setCurrentItem(rowFor(all, samples[0]));
    QKeyEvent space(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier);
    QApplication::sendEvent(all, &space);
    QKeyEvent held(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier, " ", true);
    QApplication::sendEvent(all, &held);
    require(stored(samples[0]).done && all->feedbackFrame(samples[0]).has_value(),
            "keyboard completion animates once, including held Space");
    pause(330);
    all->setPreviewOnly(true);
    click(all, quota.id);
    require(stored(quota.id).progress == 0 && !all->feedbackFrame(quota.id), "settings preview never counts or animates");
    all->setPreviewOnly(false);
    bool failed = false;
    try {
        complete(quota.id, today.addDays(-30), all);
    } catch (const std::exception &) {
        failed = true;
    }
    require(failed && stored(quota.id).progress == 0 && !all->feedbackFrame(quota.id),
            "a rejected record has no success animation");
    // Last visible completion can disappear entirely; keep a short, non-interactive result in the window.
    settings.setValue("showCompleted", false);
    applyPreferences();
    click(tasks, task.id);
    auto hiddenToast = floating->findChild<QWidget *>("planFeedbackToast");
    require(stored(task.id).done && !rowFor(tasks, task.id) && hiddenToast && hiddenToast->isVisible() &&
                hiddenToast->accessibleName().contains("已完成") &&
                hiddenToast->testAttribute(Qt::WA_TransparentForMouseEvents), "hidden completion retains clear feedback");
    pause(160);
    floating->grab().save(directory + "/ring-hidden-result.png");
    pause(1100);
    require(!hiddenToast->isVisible(), "result hint dismisses automatically");
    settings.setValue("showCompleted", oldShow);
    settings.setValue("planRows", oldRows);
    applyPreferences();
    store.backup(directory + "/ring-demo.json");
    store.clearItems();
    selected = 0;
    dirty = false;
    refresh();
}
