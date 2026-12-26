// SPDX-License-Identifier: Apache-2.0
#include "start_page.h"
#include "window.h"
#include <cmath>

namespace sw
{
namespace
{
class SignalMark final : public QWidget
{
public:
    explicit SignalMark(Window *owner) : window(owner)
    {
        setFixedHeight(80);
        settle.setDuration(820);
        settle.setEasingCurve(QEasingCurve::OutCubic);
        settle.setStartValue(0.0);
        settle.setEndValue(1.0);
        connect(&settle, &QVariantAnimation::valueChanged, this, qOverload<>(&QWidget::update));
        setAttribute(Qt::WA_TransparentForMouseEvents);
    }

    void showEvent(QShowEvent *event) override
    {
        QWidget::showEvent(event);
        if (QApplication::isEffectEnabled(Qt::UI_General)) { settle.start(); }
    }

    void hideEvent(QHideEvent *event) override
    {
        settle.stop();
        QWidget::hideEvent(event);
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const auto &theme = window->theme;
        const double phase = settle.state() == QAbstractAnimation::Running
            ? 1.0 - settle.currentValue().toReal() : 0.0;
        const double radius = qMin(152.0, width() * 0.42) * (1.0 - phase * 0.18);
        painter.translate(width() / 2.0, height() / 2.0);
        QLinearGradient color(-radius, 0, radius, 0);
        QColor fade = theme.accentText;
        fade.setAlpha(0);
        color.setColorAt(0, fade);
        color.setColorAt(0.32, theme.accentText);
        color.setColorAt(0.68, theme.green);
        color.setColorAt(1, fade);
        for (int i = 0; i < 14; ++i)
        {
            QPainterPath wave;
            for (int step = -180; step <= 180; ++step)
            {
                const auto x = step / 180.0;
                const double y = (31 - 16 * phase) * std::exp(-5 * x * x)
                    * std::sin(10 * x + i * 0.13 + phase * 2.3)
                    * std::cos(2.4 * x - i * 0.065);
                if (step == -180) { wave.moveTo(radius * x, y); }
                else { wave.lineTo(radius * x, y); }
            }
            painter.setPen(QPen(color, 1.25));
            painter.setOpacity(0.45 + 0.035 * i);
            painter.drawPath(wave);
        }
    }
private:
    QVariantAnimation settle;
    Window *window;
};

class StartPage final : public QWidget
{
public:
    explicit StartPage(Window *owner) : window(owner)
    {
        setObjectName("startPage");
        setAttribute(Qt::WA_StyledBackground);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
        auto layout = new QVBoxLayout(this);
        layout->setContentsMargins(20, 14, 20, 18);
        auto header = new QHBoxLayout();
        auto collapse = new IconButton("sidebar", "展开或收起导航");
        collapse->setObjectName("navCollapse");
        connect(collapse, &QAbstractButton::clicked, window, &Window::toggleNavigation);
        header->addWidget(collapse);
        header->addStretch();
        auto help = new QPushButton("快速上手  ↗");
        help->setCursor(Qt::PointingHandCursor);
        connect(help, &QPushButton::clicked, window, &Window::openQuickStart);
        header->addWidget(help);
        layout->addLayout(header);
        layout->addStretch(4);

        auto center = new QWidget();
        center->setMaximumWidth(728);
        center->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        auto body = new QVBoxLayout(center);
        body->setContentsMargins(20, 0, 20, 0);
        body->setSpacing(0);
        mark = new SignalMark(window);
        body->addWidget(mark);
        auto heading = new QLabel("连接你的设备");
        heading->setAlignment(Qt::AlignCenter);
        heading->setObjectName("startHeading");
        body->addWidget(heading);
        auto panel = new QFrame();
        panel->setObjectName("connectComposer");
        auto shadow = new QGraphicsDropShadowEffect(panel);
        shadow->setBlurRadius(26);
        shadow->setOffset(0, 4);
        shadow->setColor(QColor(0, 0, 0, 16));
        panel->setGraphicsEffect(shadow);
        auto box = new QVBoxLayout(panel);
        box->setContentsMargins(16, 14, 16, 14);
        box->setSpacing(12);
        auto input = new QHBoxLayout();
        input->setSpacing(8);
        ports = new Combo();
        ports->setAccessibleName("串口");
        ports->setObjectName("startPort");
        ports->setPlaceholderText("选择设备端口");
        ports->setCurrentIndex(-1);
        input->addWidget(ports, 1);
        baud = new Combo();
        baud->setObjectName("startBaud");
        baud->setAccessibleName("波特率");
        baud->setEditable(true);
        baud->setInsertPolicy(QComboBox::NoInsert);
        for (int i = 0; i < window->baud->count(); ++i) { baud->addItem(window->baud->itemText(i)); }
        baud->setCurrentText(window->baud->currentText());
        baud->setFixedWidth(132);
        input->addWidget(baud);
        endpoint = new QLineEdit();
        endpoint->setObjectName("startHost");
        endpoint->setClearButtonEnabled(true);
        input->addWidget(endpoint, 1);
        number = new QSpinBox();
        number->setRange(1, 65535);
        number->setValue(window->remotePort->value());
        number->setAccessibleName("网络端口");
        number->setFixedWidth(110);
        input->addWidget(number);
        box->addLayout(input);
        auto row = new QHBoxLayout();
        kind = new Combo();
        kind->setObjectName("startKind");
        kind->setAccessibleName("连接协议");
        kind->addItems({"串口", "TCP 客户端", "TCP 服务端", "UDP", "SSH"});
        kind->setFixedWidth(132);
        row->addWidget(kind);
        auto options = new IconButton("control", "详细连接设置");
        options->setObjectName("startOptions");
        row->addWidget(options);
        row->addStretch();
        go = new QPushButton();
        go->setObjectName("startConnect");
        go->setCursor(Qt::PointingHandCursor);
        row->addWidget(go);
        box->addLayout(row);
        body->addWidget(panel);
        auto shortcuts = new QHBoxLayout();
        shortcuts->setSpacing(8);
        shortcuts->setContentsMargins(0, 20, 0, 0);
        shortcuts->addStretch();
        const QList<QPair<QString, QString>> links {
            {"openocd", "OpenOCD"}, {"waveform", "数值波形"}, {"control", "串口控制"}
        };
        for (const auto &[destination, title] : links)
        {
            auto button = new QPushButton(title);
            button->setObjectName("startShortcut");
            button->setCursor(Qt::PointingHandCursor);
            const auto target = window->rail->findChild<IconButton *>("rail_" + destination);
            connect(button, &QPushButton::clicked, target, &QAbstractButton::click);
            button->setProperty("symbol", target->glyph);
            shortcuts->addWidget(button);
        }
        shortcuts->addStretch();
        body->addLayout(shortcuts);
        auto middle = new QHBoxLayout();
        middle->addWidget(center);
        layout->addLayout(middle);
        layout->addStretch(6);
        connect(kind, &QComboBox::currentIndexChanged, this, [this] { changeKind(); });
        connect(go, &QPushButton::clicked, this, [this] { submit(true); });
        connect(options, &QAbstractButton::clicked, this, [this] { submit(false); });
        connect(endpoint, &QLineEdit::returnPressed, go, &QPushButton::click);
        connect(baud->lineEdit(), &QLineEdit::returnPressed, go, &QPushButton::click);
        changeKind();
    }

    void refreshPorts()
    {
        if (ports->view()->isVisible()) { return; }
        const QString previous = ports->currentText();
        QStringList names;
        for (int i = 1; i < window->port->count(); ++i) { names.append(window->port->itemText(i)); }
        if (names == devices) { return; }
        devices = names;
        ports->clear();
        ports->addItems(names);
        for (int i = 0; i < names.size(); ++i)
        {
            ports->setItemData(i, window->port->itemData(i + 1, Qt::ToolTipRole), Qt::ToolTipRole);
        }
        ports->setCurrentIndex(names.indexOf(previous.isEmpty() ? window->port->currentText() : previous));
    }

    void changeKind()
    {
        const int index = kind->currentIndex();
        const bool serial = index == 0;
        ports->setVisible(serial);
        baud->setVisible(serial);
        endpoint->setVisible(!serial);
        number->setVisible(!serial && index != 4);
        endpoint->clear();
        endpoint->setPlaceholderText(index == 4 ? "SSH 主机别名或地址" : index == 2 ? "监听地址" : "目标主机或 IP 地址");
        endpoint->setAccessibleName(endpoint->placeholderText());
        number->setValue(index == 2 ? window->bindPort->value() : window->remotePort->value());
        go->setText(index == 2 ? "开始监听" : index >= 3 ? "继续  →" : "连接  →");
    }

    void submit(bool immediate)
    {
        const int index = kind->currentIndex();
        const auto name = ports->currentText();
        const auto address = endpoint->text().trimmed();
        if (immediate && index == 0 && name.isEmpty())
        {
            refreshPorts();
            if (ports->count()) { ports->showPopup(); return; }
            immediate = false;
        }
        leaveStartPage(window);
        if (!window->active || window->active->isInstrument() || window->active->channel
            || window->active->property("startedDraft").toBool())
        {
            window->newConnection();
        }
        window->active->setProperty("startedDraft", true);
        window->protocol->setCurrentIndex(index);
        if (index == 0)
        {
            window->port->setCurrentText(name.isEmpty() ? "NULL" : name);
            window->baud->setCurrentText(baud->currentText());
        }
        else if (index == 4)
        {
            window->sshTarget->setCurrentText(address);
        }
        else if (index == 2)
        {
            window->bindHost->setText(address.isEmpty() ? "127.0.0.1" : address);
            window->bindPort->setValue(number->value());
        }
        else
        {
            window->host->setText(address);
            window->remotePort->setValue(number->value());
        }
        window->parameterToggle->setChecked(true);
        if (immediate && (index == 0 || (index < 3 && !address.isEmpty())))
        {
            window->connectionAction();
            if (window->active && window->active->channel && window->active->channel->state != "error")
            {
                window->parameterToggle->setChecked(false);
            }
        }
    }

    void bodyMargins(bool narrow)
    {
        const int margin = narrow ? 4 : 20;
        mark->parentWidget()->layout()->setContentsMargins(margin, 0, margin, 0);
    }

    void resizeEvent(QResizeEvent *event) override
    {
        QWidget::resizeEvent(event);
        mark->setVisible(height() >= 500);
        const bool narrow = width() < 500;
        bodyMargins(narrow);
        for (auto button : findChildren<QPushButton *>("startShortcut"))
        {
            button->setVisible(height() >= 400 && (!narrow || button->property("symbol") != "control"));
        }
    }

    void paintEvent(QPaintEvent *event) override
    {
        QWidget::paintEvent(event);
        if (accent == window->theme.accentText) { return; }
        accent = window->theme.accentText;
        for (auto button : findChildren<QPushButton *>("startShortcut"))
        {
            button->setIcon(icon(button->property("symbol").toString(), accent, 16));
        }
    }

    Window *window;
    QWidget *mark;
    Combo *ports;
    Combo *kind;
    Combo *baud;
    QLineEdit *endpoint;
    QSpinBox *number;
    QPushButton *go;
    QStringList devices;
    QColor accent;
};

StartPage *page(Window *window)
{
    return static_cast<StartPage *>(window->centralWidget()->findChild<QWidget *>("startPage", Qt::FindDirectChildrenOnly));
}
}

bool onStartPage(const Window *window)
{
    return window->property("showStart").toBool();
}

void showStartPage(Window *window)
{
    auto start = page(window);
    if (!start) { return; }
    window->setProperty("showStart", true);
    window->setProperty("startChannel", window->active && window->active->channel ? window->active->channel->id : QString());
    window->parameterMotion.stop();
    window->workspace->hide();
    window->parameterToggle->setChecked(false);
    window->statusBar()->hide();
    start->refreshPorts();
    start->show();
    window->aiToast->raise();
    for (auto item : window->rail->findChildren<IconButton *>())
    {
        if (item->property("destination").isValid()) { item->setChecked(false); }
    }
    window->arrangeParameters();
}

void leaveStartPage(Window *window)
{
    if (!onStartPage(window)) { return; }
    window->setProperty("showStart", false);
    page(window)->hide();
    window->workspace->show();
    window->statusBar()->show();
    if (window->active)
    {
        const auto current = window->active->instrument ? window->active->instrument->kind : QString("receive");
        for (auto item : window->rail->findChildren<IconButton *>())
        {
            if (item->property("destination").isValid()) { item->setChecked(item->property("destination") == current); }
        }
    }
    window->arrangeParameters();
}

void resizeNavigation(Window *window)
{
    auto rail = window->rail;
    const bool compact = window->width() < 960;
    rail->setVisible(!compact || !window->navigationCollapsed);
    const bool moving = !compact && window->navigationMotion.state() == QAbstractAnimation::Running;
    const qreal amount = moving ? window->navigationMotion.currentValue().toReal()
                                : (!compact && !window->navigationCollapsed ? 1.0 : 0.0);
    const bool wide = amount > 0.0;
    rail->setFixedWidth(54 + qRound(178 * amount));
    for (auto item : rail->findChildren<IconButton *>())
    {
        item->setFixedWidth(36 + qRound(176 * amount));
        if (item->objectName() == "navBrand") { item->setFixedHeight(36 + qRound(14 * amount)); }
        if (item->objectName() == "navAI" || item->objectName() == "navCreate")
        {
            item->setVisible(window->height() >= 540);
        }
    }
    for (auto caption : rail->findChildren<QLabel *>("navCaption"))
    {
        caption->setVisible(wide && window->height() >= 660);
        caption->setFixedHeight(qRound(40 * amount));
    }
    auto sessions = rail->findChild<QListWidget *>("navSessions");
    sessions->setVisible(wide && window->height() >= 660);
    const qreal opacity = qBound(0.0, (amount - 0.45) / 0.55, 1.0);
    for (auto effect : rail->findChildren<QGraphicsOpacityEffect *>("navigationFade"))
    {
        effect->setEnabled(moving);
        effect->setOpacity(opacity);
    }
}

void installStartPage(Window *window)
{
    auto start = new StartPage(window);
    start->hide();
    window->centralWidget()->layout()->addWidget(start);
    auto sessions = window->rail->findChild<QListWidget *>("navSessions");
    auto addFade = [](QWidget *widget)
    {
        auto fade = new QGraphicsOpacityEffect(widget);
        fade->setObjectName("navigationFade");
        fade->setEnabled(false);
        widget->setGraphicsEffect(fade);
    };
    addFade(sessions);
    for (auto caption : window->rail->findChildren<QLabel *>("navCaption")) { addFade(caption); }
    auto select = [window](QListWidgetItem *item)
    {
        auto target = item->data(Qt::UserRole).value<QObject *>();
        for (auto pane : window->panes)
        {
            if (pane == target)
            {
                leaveStartPage(window);
                window->showPane(pane);
                return;
            }
        }
    };
    QObject::connect(sessions, &QListWidget::itemClicked, window, select);
    QObject::connect(sessions, &QListWidget::itemActivated, window, select);
    auto timer = new QTimer(start);
    QObject::connect(timer, &QTimer::timeout, start, [window, start, sessions]
    {
        if (window->closing || !window->isVisible()) { return; }
        if (onStartPage(window)) { start->refreshPorts(); }
        if (!sessions->isVisible()) { return; }
        while (sessions->count() > window->tabs->count()) { delete sessions->takeItem(sessions->count() - 1); }
        for (int i = 0; i < window->tabs->count(); ++i)
        {
            auto item = sessions->item(i);
            if (!item) { item = new QListWidgetItem(sessions); }
            const auto text = window->tabs->tabText(i);
            const auto key = window->tabs->tabData(i);
            if (item->text() != text || item->data(Qt::UserRole) != key)
            {
                item->setText(text);
                item->setToolTip(text);
                item->setData(Qt::UserRole, key);
            }
        }
        if (!sessions->hasFocus()) { sessions->setCurrentRow(onStartPage(window) ? -1 : window->tabs->currentIndex()); }
    });
    timer->start(350);
    resizeNavigation(window);
}
}
