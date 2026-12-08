#include "ui/widgets/itemhovercard.h"
#include "ui/theme/appearance.h"
#include <QtWidgets>

QString hoverPlanType(const Item &item) {
    if (item.type != "plan")
        return {};
    const auto kind = item.rule.value("kind").toString();
    if (kind == "quota") {
        const auto period = item.rule.value("period").toString();
        return period == "day" ? "每天次数" : period == "week" ? "每周次数" : period == "month" ? "每月次数" : "计划";
    }
    if (kind == "dates")
        return item.rule.value("mode").toString() == "week" ? "指定星期" : "指定日期";
    if (kind == "interval")
        return "间隔重复";
    if (kind == "total")
        return "累计目标";
    return "计划";
}

ItemHoverCard::ItemHoverCard(QWidget *owner)
    : QWidget(owner, Qt::ToolTip | Qt::FramelessWindowHint), source(owner) {
    setObjectName("itemHoverCard");
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setFocusPolicy(Qt::NoFocus);
    setWindowOpacity(1.0);
    auto column = new QVBoxLayout(this);
    column->setSizeConstraint(QLayout::SetNoConstraint);
    heading = new QWidget(this);
    auto row = new QHBoxLayout(heading);
    row->setContentsMargins(0, 0, 0, 0);
    name = new QLabel(heading);
    name->setObjectName("hoverName");
    name->setTextFormat(Qt::PlainText);
    name->setWordWrap(true);
    name->setMinimumWidth(0);
    name->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    name->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    row->addWidget(name, 3);
    auto categoryBox = new QWidget(heading);
    auto categoryRow = new QHBoxLayout(categoryBox);
    categoryRow->setContentsMargins(0, 0, 0, 0);
    auto dotBox = new QWidget(categoryBox);
    dot = new QLabel(dotBox);
    dot->setObjectName("hoverCategoryDot");
    category = new QLabel(categoryBox);
    category->setObjectName("hoverCategory");
    category->setTextFormat(Qt::PlainText);
    category->setWordWrap(true);
    category->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    category->setMinimumWidth(0);
    category->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    categoryRow->addWidget(dotBox, 0, Qt::AlignTop);
    categoryRow->addWidget(category, 1);
    row->addWidget(categoryBox, 2);
    column->addWidget(heading);
    planType = new QLabel(this);
    planType->setObjectName("hoverPlanType");
    planType->setTextFormat(Qt::PlainText);
    planType->setWordWrap(true);
    column->addWidget(planType);
    notes = new QTextBrowser(this);
    notes->setObjectName("hoverNotes");
    notes->setFrameShape(QFrame::NoFrame);
    notes->setOpenLinks(false);
    notes->setFocusPolicy(Qt::NoFocus);
    notes->setMinimumSize(0, 0);
    notes->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    notes->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    notes->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    notes->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    notes->document()->setDocumentMargin(0);
    column->addWidget(notes, 1);
    qApp->installEventFilter(this);
    auto timer = new QTimer(this);
    timer->setInterval(100);
    connect(timer, &QTimer::timeout, this, [this] {
        if (!isVisible())
            return;
        if (!source || !source->isVisibleTo(source->window()) || !source->window()->isVisible()) {
            hide();
            return;
        }
        const auto pointer = QCursor::pos();
        if (sourceRect.contains(pointer) || frameGeometry().contains(pointer)) {
            outside.invalidate();
        } else if (!outside.isValid()) {
            outside.start();
        } else if (outside.elapsed() > 250) {
            hide();
        }
    });
    timer->start();
    hide();
}

void ItemHoverCard::showFor(const HoverCardContent &content, const QPoint &position,
                          const QRect &rowRect, const QRect &bounds) {
    QRect available = bounds;
    if (!available.isValid()) {
        auto screen = QGuiApplication::screenAt(position);
        if (!screen)
            screen = QGuiApplication::primaryScreen();
        available = screen->availableGeometry();
    }
    scale = qMax(theme::textScale, widgetScale(source));
    const auto px = [this](int value) { return qMax(1, qRound(value * scale)); };
    const int width = qMin(px(280), qMax(1, available.width() - 8));
    const int padding = qMin(px(16), qMax(1, width / 8)); // 12px content + 4px shadow.
    auto column = qobject_cast<QVBoxLayout *>(layout());
    column->setContentsMargins(padding, padding, padding, padding);
    column->setSpacing(px(6));
    heading->layout()->setSpacing(px(8));
    name->setStyleSheet(QString("QLabel { color:#1f2328; background:transparent; border:0; font-size:%1px; font-weight:600; }").arg(px(14)));
    const auto secondary = QString("QLabel { color:#5f6670; background:transparent; border:0; font-size:%1px; font-weight:400; }").arg(px(12));
    category->setStyleSheet(secondary);
    planType->setStyleSheet(secondary);
    dot->setFixedSize(px(6), px(6));
    dot->setStyleSheet(QString("QLabel { background:%1; border:0; border-radius:%2px; }")
                          .arg(content.categoryColor.isValid() ? content.categoryColor.name() : "#aaaeb8").arg(px(3)));
    auto categoryRow = category->parentWidget()->layout();
    categoryRow->setSpacing(px(4));
    dot->setContentsMargins(0, 0, 0, 0);
    name->setText(content.name);
    category->setText(content.category);
    planType->setText(content.planType);
    planType->setVisible(!content.planType.isEmpty());
    notes->setVisible(!content.notes.trimmed().isEmpty());
    notes->setStyleSheet(QString("QTextBrowser#hoverNotes { background:#ffffff; color:#4b5360; border:0; padding:0; font-size:%1px; font-weight:400; }").arg(px(12)));
    for (auto widget : {static_cast<QWidget *>(name), static_cast<QWidget *>(category),
                        static_cast<QWidget *>(planType), static_cast<QWidget *>(notes)})
        widget->ensurePolished();
    dot->parentWidget()->setFixedSize(px(6), category->fontMetrics().height());
    dot->move(0, qMax(0, (dot->parentWidget()->height() - px(6)) / 2));
    QFont font = notes->font();
    font.setPixelSize(px(12));
    font.setWeight(QFont::Normal);
    notes->document()->setDefaultFont(font);
    notes->setPlainText(content.notes);
    QTextCursor cursor(notes->document());
    cursor.select(QTextCursor::Document);
    QTextCharFormat textFormat;
    textFormat.setFont(font);
    textFormat.setForeground(QColor("#4b5360"));
    cursor.setCharFormat(textFormat);
    QTextBlockFormat format;
    format.setLineHeight(150, QTextBlockFormat::ProportionalHeight);
    cursor.mergeBlockFormat(format);
    const int inner = qMax(1, width - 2 * padding);
    const int nameWidth = qMax(1, (inner - px(8)) * 3 / 5);
    const int categoryWidth = qMax(1, inner - px(8) - nameWidth - px(10));
    heading->setFixedHeight(qMax(name->heightForWidth(nameWidth), category->heightForWidth(categoryWidth)));
    const int typeHeight = content.planType.isEmpty() ? 0 : planType->heightForWidth(inner) + px(6);
    const bool hasNotes = !content.notes.trimmed().isEmpty();
    const int notesGap = hasNotes ? px(4) : 0; // layout spacing + 4px = 10px above the body.
    notes->setContentsMargins(0, notesGap, 0, 0);
    // Measure independently: QTextBrowser otherwise rewrites the document width to its
    // old viewport while the hidden popup is being resized, leaving excess blank space.
    QScopedPointer<QTextDocument> measurement(notes->document()->clone());
    measurement->setTextWidth(inner);
    const int bodyHeight = hasNotes ? qCeil(measurement->size().height()) + notesGap + px(6) : 0;
    const int desiredHeight = 2 * padding + heading->height() + typeHeight + bodyHeight;
    resize(width, qMin(desiredHeight, qMin(px(500), qMax(1, available.height() - 8))));
    sourceRect = rowRect;
    outside.invalidate();
    int x = position.x() + px(12), y = position.y() + px(18);
    if (y + height() > available.bottom() - 3)
        y = position.y() - height() - px(10);
    x = qBound(available.left() + 4, x, qMax(available.left() + 4, available.right() - this->width() - 3));
    y = qBound(available.top() + 4, y, qMax(available.top() + 4, available.bottom() - height() - 3));
    move(x, y);
    notes->verticalScrollBar()->setValue(0);
    setAccessibleName(content.name + "，" + content.category +
                      (content.planType.isEmpty() ? QString() : "，" + content.planType) +
                      (hasNotes ? "\n" + content.notes : QString()));
    show();
    raise();
}

void ItemHoverCard::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const qreal shadow = qMax(1.0, 4 * scale);
    for (int n = 3; n > 0; --n) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(0, 0, 0, 6));
        painter.drawRoundedRect(QRectF(rect()).adjusted(shadow - n, shadow - n + 1, -shadow + n, -shadow + n + 1), 6 * scale, 6 * scale);
    }
    painter.setPen(QColor("#d9dce1"));
    painter.setBrush(Qt::white);
    painter.drawRoundedRect(QRectF(rect()).adjusted(shadow, shadow, -shadow, -shadow), 6 * scale, 6 * scale);
}

bool ItemHoverCard::eventFilter(QObject *watched, QEvent *event) {
    if (!isVisible())
        return false;
    const auto widget = qobject_cast<QWidget *>(watched);
    const bool insideCard = widget && (widget == this || isAncestorOf(widget));
    if (event->type() == QEvent::ApplicationDeactivate ||
        (source && watched == source->window() &&
         (event->type() == QEvent::Hide || event->type() == QEvent::Move || event->type() == QEvent::Resize)))
        hide();
    if (!insideCard && (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonDblClick ||
                        event->type() == QEvent::KeyPress || event->type() == QEvent::Wheel || event->type() == QEvent::ContextMenu))
        hide();
    return false;
}
