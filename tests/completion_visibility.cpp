#include "app/controller.h"
#include <memory>

void Controller::completionVisibilitySmokeTest(const QString &dir) {
    auto require = [](bool ok, const char *why) { if (!ok) throw std::runtime_error(why); };
    auto get = [this](qint64 id) {
        for (const auto &item : store.all()) if (item.id == id) return item;
        return Item{};
    };
    auto contains = [](TaskList *list, qint64 id) {
        for (int n = 0; n < list->count(); ++n)
            if (list->item(n)->data(Qt::UserRole).toLongLong() == id) return true;
        return false;
    };
    const auto savedDay = day;
    const auto savedCompleted = settings.value("showCompleted", true);
    const auto savedRetention = settings.value("retentionHours", 48);
    const auto savedHistory = showHistory->isChecked();
    const auto savedSearch = search->text();
    const auto today = QDate::currentDate();
    QList<qint64> created;
    selected = 0;
    dirty = false;
    day = today;
    search->clear();
    settings.setValue("showCompleted", true);
    settings.setValue("retentionHours", -1);
    showHistory->setChecked(false);
    Item task;
    task.title = "单条隐藏验证";
    task.date = today.toString(Qt::ISODate);
    task.done = true;
    task = store.save(task);
    created << task.id;
    Item sibling = task;
    sibling.id = 0;
    sibling.title = "隐藏不影响其他事项";
    sibling = store.save(sibling);
    created << sibling.id;
    refresh();
    std::unique_ptr<QMenu> menu(tasks->createItemMenu(task.id));
    auto action = menu->findChild<QAction *>("setCompletionHidden");
    require(action && action->text() == "隐藏此项", "completed task has hide entry");
    const auto calendarBefore = cal->itemsOn(today);
    action->trigger();
    require(get(task.id).completedHidden && get(task.id).completedAt == task.completedAt &&
                get(task.id).done && !get(sibling.id).completedHidden, "hide is isolated and preserves completion");
    for (auto list : {tasks, all, dayItems, floatDay})
        require(!contains(list, task.id), "hidden task leaves every active list");
    require(cal->itemsOn(today).size() == calendarBefore.size() &&
                floatCal->itemsOn(today).size() == calendarBefore.size(), "calendar cells retain hidden completion");
    {
        Store reopened(dir + "/tasks.sqlite");
        bool found = false;
        for (const auto &i : reopened.all()) if (i.id == task.id) found = i.completedHidden;
        require(found, "hidden state survives reopening database");
    }
    showHistory->setChecked(true);
    require(contains(all, task.id) && contains(dayItems, task.id) && !contains(floatDay, task.id),
            "history restores manager lists but not floating lists");
    std::unique_ptr<QMenu> restore(all->createItemMenu(task.id));
    require(restore->findChild<QAction *>("setCompletionHidden")->text() == "取消手动隐藏", "history offers reset");
    settings.setValue("retentionHours", 0);
    restore->findChild<QAction *>("setCompletionHidden")->trigger();
    showHistory->setChecked(false);
    require(!get(task.id).completedHidden && !contains(all, task.id), "unhide follows global retention");
    settings.setValue("retentionHours", -1);
    refresh();
    settings.setValue("showCompleted", false);
    updateLists();
    require(!contains(all, task.id), "global completed switch still applies after restoring default");
    showHistory->setChecked(true);
    require(contains(all, task.id), "history bypasses global completed switch");
    showHistory->setChecked(false);
    settings.setValue("showCompleted", true);
    refresh();
    settingsPreview = true;
    setItemHidden(task.id, today, true, tasks);
    settingsPreview = false;
    require(!get(task.id).completedHidden, "preview cannot hide");

    selected = task.id;
    refresh();
    notes->setPlainText("草稿保留，隐藏状态不能被覆盖");
    const auto draft = editorContents();
    setItemHidden(task.id, today, true, tasks);
    require(editorContents() == draft && saveEditor() && get(task.id).completedHidden,
            "saving a draft retains newest hidden metadata");
    complete(task.id, today);
    require(!get(task.id).done && !get(task.id).completedHidden, "undo completion clears hidden state");
    complete(task.id, today);
    require(get(task.id).done && !get(task.id).completedHidden, "recompletion uses global defaults");
    Item legacyPlan = task;
    legacyPlan.id = 0;
    legacyPlan.type = "plan";
    legacyPlan.progress = 1;
    legacyPlan = store.save(legacyPlan);
    created << legacyPlan.id;
    setItemHidden(legacyPlan.id, today, true, plans);
    require(get(legacyPlan.id).completedHidden, "legacy ruleless plan has item-level hiding");
    complete(legacyPlan.id, today);
    require(!get(legacyPlan.id).done && !get(legacyPlan.id).completedHidden, "legacy plan reset clears hiding");
    selected = 0;
    dirty = false;
    fillEditor();

    for (const auto &period : QStringList{"day", "week", "month"}) {
        Item plan;
        plan.type = "plan";
        plan.title = "周期隐藏";
        plan.rule = {{"kind", "quota"}, {"period", period}};
        plan = recordPlan(plan, today);
        plan = setCompletionHidden(plan, today, true);
        auto next = period == "day" ? today.addDays(1) : period == "week" ? today.addDays(7) : today.addMonths(1);
        require(planState(plan, today).completedHidden && !planState(plan, next).completedHidden,
                "quota next period does not inherit hiding");
        require(!recordPlan(plan, today).completedHidden, "reset period clears hiding");
        auto changed = plan;
        ++changed.target;
        require(!planState(changed, today).completedHidden, "goal change has separate namespace");
        changed = plan;
        changed.rule.insert("start", today.addDays(-2).toString(Qt::ISODate));
        require(!planState(changed, today).completedHidden, "rule change has separate namespace");
    }
    for (const auto &kind : QStringList{"dates", "interval", "total"}) {
        Item plan;
        plan.type = "plan";
        plan.title = "执行周期隐藏";
        if (kind == "dates")
            plan.rule = {{"kind", kind}, {"mode", "week"}, {"days", QJsonArray{today.dayOfWeek()}}, {"missing", "skip"}};
        else if (kind == "interval")
            plan.rule = {{"kind", kind}, {"first", today.toString(Qt::ISODate)}, {"interval", 7}, {"basis", "fixed"}};
        else plan.rule = {{"kind", kind}};
        plan = setCompletionHidden(recordPlan(plan, today), today, true);
        require(planState(plan, today).completedHidden, "execution period can hide");
        require(planState(plan, today.addDays(7)).completedHidden == (kind == "total"), "execution vs cumulative hiding");
    }
    Item historical;
    historical.title = "历史日期隐藏";
    historical.type = "plan";
    historical.showCalendar = true;
    historical.rule = {{"kind", "quota"}, {"period", "day"}};
    // Use the same complete rule shape as a plan created by the editor.
    planEditor->load(historical);
    historical.rule = planEditor->rule();
    const auto past = today.addDays(-40);
    historical = recordPlan(recordPlan(historical, past), today);
    historical = store.save(historical);
    created << historical.id;
    day = past;
    refresh();
    std::unique_ptr<QMenu> historicalMenu(dayItems->createItemMenu(historical.id));
    require(historicalMenu && historicalMenu->findChild<QAction *>("setCompletionHidden")->text() == "隐藏本周期",
            "historical plan menu names period");
    day = today; // Even an old menu keeps its original occurrence context.
    historicalMenu->findChild<QAction *>("setCompletionHidden")->trigger();
    require(planState(get(historical.id), past).completedHidden && !planState(get(historical.id), today).completedHidden,
            "historical menu hides only its captured period");
    selected = historical.id;
    refresh();
    notes->setPlainText("计划编辑草稿");
    setItemHidden(historical.id, today, true, plans);
    require(saveEditor() && planState(get(historical.id), today).completedHidden &&
                planState(get(historical.id), past).completedHidden, "plan draft save retains all period hiding");
    complete(historical.id, past);
    require(!planState(get(historical.id), past).completedHidden && planState(get(historical.id), today).completedHidden,
            "historical reset leaves today's hiding intact");

    // JSON compatibility, roundtrip and transactional failure use a separate database.
    {
        Store isolated(dir + "/hidden-roundtrip.sqlite");
        auto item = task;
        item.id = 0;
        item.completedHidden = true;
        isolated.save(item);
        auto plan = get(historical.id);
        plan.id = 0;
        isolated.save(plan);
        const auto path = dir + "/hidden-roundtrip.json";
        isolated.backup(path);
        isolated.importJson(path);
        require(isolated.all().first().completedHidden &&
                    planState(isolated.all().last(), today).completedHidden, "JSON roundtrip retains task and cycle hiding");
        auto legacy = Store::json(item);
        legacy.remove("completedHidden");
        require(!Store::parse(legacy).completedHidden, "old JSON defaults to not manually hidden");
        auto invalid = Store::json(item);
        invalid.insert("completedHidden", "yes");
        QFile bad(dir + "/hidden-invalid.json");
        require(bad.open(QIODevice::WriteOnly), "open invalid JSON fixture");
        bad.write(QJsonDocument(QJsonObject{{"items", QJsonArray{Store::json(item), invalid}}}).toJson());
        bad.close();
        const auto before = isolated.all();
        bool rejected = false;
        try { isolated.importJson(bad.fileName()); } catch (const std::exception &) { rejected = true; }
        require(rejected && isolated.all().size() == before.size() && isolated.all().first().completedHidden,
                "invalid hidden field rolls back import");
        auto invalidPlan = plan;
        auto record = invalidPlan.records.value(planBucket(invalidPlan, today)).toObject();
        record.insert("hidden", 1);
        invalidPlan.records.insert(planBucket(invalidPlan, today), record);
        rejected = false;
        try { isolated.save(invalidPlan); } catch (const std::exception &) { rejected = true; }
        require(rejected, "period hidden field must be boolean");
    }

    // Build a schema-3 database; inject a metadata write failure to verify DDL rollback.
    for (bool failMigration : {false, true}) {
        const auto path = dir + (failMigration ? "/hidden-migrate-fail.sqlite" : "/hidden-migrate.sqlite");
        const auto name = QUuid::createUuid().toString();
        {
            auto db = QSqlDatabase::addDatabase("QSQLITE", name);
            db.setDatabaseName(path);
            require(db.open(), "open old database fixture");
            QSqlQuery q(db);
            require(q.exec("CREATE TABLE items(id INTEGER PRIMARY KEY AUTOINCREMENT,title TEXT,grp TEXT,type TEXT,"
                           "date TEXT,time TEXT,time_kind TEXT,notes TEXT,pinned INTEGER,done INTEGER,show_calendar INTEGER,"
                           "progress INTEGER,target INTEGER,completed_at TEXT,rule TEXT,records TEXT)"), "create old items");
            require(q.exec("INSERT INTO items VALUES(1,'legacy','other','task','','','due','',0,0,0,0,1,'','{}','{}')"), "seed old item");
            require(q.exec("CREATE TABLE meta(key TEXT PRIMARY KEY,value TEXT)"), "create old meta");
            require(q.exec("INSERT INTO meta VALUES('schema','3')"), "seed old schema");
            if (failMigration)
                require(q.exec("CREATE TRIGGER migration_failure BEFORE UPDATE ON meta BEGIN SELECT RAISE(ABORT,'migration failure'); END"),
                        "inject migration failure");
            db.close();
        }
        const auto beforeConnections = QSqlDatabase::connectionNames();
        bool rejected = false;
        try {
            Store migrated(path);
            require(migrated.all().size() == 1 && !migrated.all().first().completedHidden, "legacy data retained after migration");
        } catch (const std::exception &) { rejected = true; }
        require(rejected == failMigration, "migration reports injected failure");
        for (const auto &connection : QSqlDatabase::connectionNames())
            if (connection != name && !beforeConnections.contains(connection)) QSqlDatabase::removeDatabase(connection);
        {
            auto db = QSqlDatabase::database(name);
            require(db.open(), "reopen migrated fixture");
            require(db.record("items").contains("completed_hidden") != failMigration, "column migration rolls back atomically");
            QSqlQuery q(db);
            require(q.exec("SELECT value FROM meta WHERE key='schema'") && q.next() &&
                        q.value(0).toString() == (failMigration ? "3" : "4"), "schema version migration is atomic");
            db.close();
        }
        QSqlDatabase::removeDatabase(name);
        require(!QDir(dir).entryList({QFileInfo(path).fileName() + ".before-v22-*.bak"}).isEmpty(), "migration creates pre-upgrade backup");
    }
    selected = 0;
    dirty = false;
    for (auto id : created) store.remove(id);
    day = savedDay;
    settings.setValue("showCompleted", savedCompleted);
    settings.setValue("retentionHours", savedRetention);
    showHistory->setChecked(savedHistory);
    search->setText(savedSearch);
    refresh();
    QFile report(dir + "/completion-visibility.txt");
    if (report.open(QIODevice::WriteOnly)) report.write("PASS: task/period hiding, lists/calendar, drafts, schema migration rollback and JSON\n");
}
