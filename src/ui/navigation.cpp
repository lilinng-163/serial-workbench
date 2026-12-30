// SPDX-License-Identifier: Apache-2.0
#include "navigation.h"
#include "window.h"
#include "openocd_dialog.h"

namespace sw
{
namespace
{
enum Role { PageId = Qt::UserRole, Destination, NodeKey, OwnerId };
struct Tool
{
    QString kind;
    QString title;
    QString glyph;
};

const QList<Tool> tools {
    {"control", "串口控制", "control"}, {"waveform", "数值波形", "wave"},
    {"json", "JSON", "json"}, {"xml", "XML", "xml"}, {"model3d", "3D 模型", "cube"}
};

class DeviceTree final : public QTreeWidget
{
public:
    explicit DeviceTree(Window *host) : window(host)
    {
        setObjectName("deviceTree");
        setHeaderHidden(true);
        setIndentation(13);
        setIconSize(QSize(16, 16));
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        setTextElideMode(Qt::ElideRight);
        setUniformRowHeights(true);
        setExpandsOnDoubleClick(false);
        setMouseTracking(true);
        setContextMenuPolicy(Qt::CustomContextMenu);
        connect(this, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *item) { open(item); });
        connect(this, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos)
        {
            auto item = itemAt(pos);
            if (!item) { return; }
            const auto id = item->data(0, PageId).toString();
            if (!page(id)) { return; }
            QMenu menu(this);
            auto rename = menu.addAction("重命名标签");
            auto close = menu.addAction("关闭标签");
            auto action = menu.exec(viewport()->mapToGlobal(pos));
            auto target = page(id);
            if (!target || !action) { return; }
            if (action == rename)
            {
                window->showPane(target);
                window->beginTabRename(window->tabs->currentIndex());
            }
            else if (action == close)
            {
                window->closeTab(indexOf(target));
            }
        });
    }

    void setCompact(bool value)
    {
        if (compact == value) { return; }
        compact = value;
        setRootIsDecorated(!compact);
        previous.clear();
        sync();
    }

    void sync()
    {
        if (!window->tabs || window->closing || !window->active) { return; }
        QList<Pane *> ordered;
        QStringList signature {window->theme.text.name(), window->theme.accentText.name()};
        for (int i = 0; i < window->tabs->count(); ++i)
        {
            auto p = qobject_cast<Pane *>(window->tabs->tabData(i).value<QObject *>());
            if (!p) { continue; }
            ordered << p;
            signature << p->searchViewId << window->tabs->tabText(i) << p->sourceKey
                      << (p->pendingSource ? p->pendingSource->searchViewId : QString())
                      << (p->channel ? p->channel->id + p->channel->state + p->channel->name : QString())
                      << (p->instrument && p->instrument->flasherService && p->instrument->flasherService->busy() ? "busy" : "");
        }
        const QSignalBlocker blocker(this);
        if (signature != previous)
        {
            previous = signature;
            rebuild(ordered);
        }
        auto active = window->active;
        const auto flasher = active->instrument ? active->instrument->flasher : nullptr;
        const QString kind = flasher && flasher->workspace() == OpenOcdDialog::Workspace::Rtt ? "rtt"
            : active->instrument ? active->instrument->kind : "receive";
        auto selected = leaves.value(active->searchViewId + "/" + kind);
        if (!selected) { return; }
        const auto key = selected->data(0, NodeKey).toString();
        if (selected->parent() != activeGroup)
        {
            if (activeGroup) { activeGroup->setData(0, Qt::ForegroundRole, groupColor); }
            activeGroup = selected->parent();
            if (activeGroup)
            {
                groupColor = activeGroup->data(0, Qt::ForegroundRole);
                activeGroup->setForeground(0, window->theme.accentText);
            }
        }
        if (key != previousSelection || !currentItem())
        {
            previousSelection = key;
            for (auto group = selected->parent(); group; group = group->parent())
            {
                group->setExpanded(true);
            }
            scrollToItem(selected, QAbstractItemView::EnsureVisible);
        }
        if (currentItem() != selected || !selected->isSelected())
        {
            setCurrentItem(selected, 0, QItemSelectionModel::ClearAndSelect);
        }
    }

protected:
    void drawRow(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        const bool selected = selectionModel()->isSelected(index);
        if (selected || option.state.testFlag(QStyle::State_MouseOver))
        {
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setPen(Qt::NoPen);
            auto color = selected ? window->theme.accent : window->theme.text;
            color.setAlpha(selected ? (window->theme.dark ? 42 : 24) : 12);
            painter->setBrush(color);
            painter->drawRoundedRect(QRectF(0, option.rect.top() + 1, viewport()->width(), option.rect.height() - 2), 8, 8);
            painter->restore();
        }
        QTreeWidget::drawRow(painter, option, index);
    }

    void keyPressEvent(QKeyEvent *event) override
    {
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter || event->key() == Qt::Key_Space)
        {
            if (currentItem()) { open(currentItem()); }
            return;
        }
        QTreeWidget::keyPressEvent(event);
    }

private:
    Window *window;
    bool compact = false;
    QStringList previous;
    QString previousSelection;
    QTreeWidgetItem *activeGroup = nullptr;
    QVariant groupColor;
    QSet<QString> collapsed;
    QHash<QString, QTreeWidgetItem *> leaves;

    Pane *page(const QString &id) const
    {
        for (auto pane : window->panes)
        {
            if (pane->searchViewId == id) { return pane; }
        }
        return nullptr;
    }

    int indexOf(Pane *pane) const
    {
        for (int i = 0; i < window->tabs->count(); ++i)
        {
            if (window->tabs->tabData(i).value<QObject *>() == pane) { return i; }
        }
        return -1;
    }

    void open(QTreeWidgetItem *item)
    {
        const auto kind = item->data(0, Destination).toString();
        auto target = page(item->data(0, PageId).toString());
        auto owner = page(item->data(0, OwnerId).toString());
        if (item->childCount())
        {
            if (target)
            {
                item->setExpanded(true);
                window->showPane(target);
            }
            else
            {
                item->setExpanded(!item->isExpanded());
            }
            sync();
            return;
        }
        if (kind == "newBoard") { window->openOpenOcd(); return; }
        if (target)
        {
            window->showPane(target);
            if (target->instrument && target->instrument->flasher)
            {
                target->instrument->flasher->selectWorkspace(kind == "rtt"
                    ? OpenOcdDialog::Workspace::Rtt : OpenOcdDialog::Workspace::Flash);
            }
        }
        else if (owner) { window->openTool(kind, owner); }
        sync();
    }

    QTreeWidgetItem *row(QTreeWidgetItem *parent, const QString &text, const QString &key,
                         const QString &glyph = {}, Pane *target = nullptr)
    {
        auto item = new QTreeWidgetItem(parent, {compact ? QString() : text});
        item->setToolTip(0, text);
        item->setData(0, NodeKey, key);
        item->setData(0, Qt::AccessibleTextRole, text);
        if (target) { item->setData(0, PageId, target->searchViewId); }
        if (!glyph.isEmpty()) { item->setIcon(0, icon(glyph, window->theme.text, 16)); }
        return item;
    }

    QTreeWidgetItem *group(QTreeWidgetItem *parent, const QString &name, const QString &key,
                           Pane *target = nullptr, const QString &glyph = {})
    {
        auto item = row(parent, name, key, glyph, target);
        item->setFlags(item->flags() & ~Qt::ItemIsSelectable);
        item->setExpanded(!collapsed.contains(key));
        auto font = window->font();
        font.setPixelSize(13);
        font.setWeight(QFont::DemiBold);
        item->setFont(0, font);
        if (!target) { item->setForeground(0, window->theme.muted); }
        return item;
    }

    void leaf(QTreeWidgetItem *parent, const Tool &tool, Pane *target, Pane *owner = nullptr)
    {
        const auto key = (target ? target : owner)->searchViewId + "/" + tool.kind;
        auto item = row(parent, tool.title, key, tool.glyph, target);
        item->setData(0, Destination, tool.kind);
        if (owner)
        {
            item->setData(0, OwnerId, owner->searchViewId);
            item->setToolTip(0, window->tabs->tabText(indexOf(owner)) + " · " + tool.title);
        }
        if (target)
        {
            leaves.insert(key, item);
            const int tab = indexOf(target);
            auto caption = window->tabs->tabText(tab);
            if (target->instrument && target->channel) { caption.prepend(target->channel->name + " · "); }
            item->setToolTip(0, QString("标签 %1 · %2 · %3").arg(tab + 1).arg(caption, tool.title));
        }
        else { item->setForeground(0, window->theme.muted); }
    }

    void rebuild(const QList<Pane *> &ordered);
};

void DeviceTree::rebuild(const QList<Pane *> &ordered)
{
    const int scroll = verticalScrollBar()->value();
    for (QTreeWidgetItemIterator it(this); *it; ++it)
    {
        if (!(*it)->childCount()) { continue; }
        const QString key = (*it)->data(0, NodeKey).toString();
        if ((*it)->isExpanded()) { collapsed.remove(key); }
        else { collapsed.insert(key); }
    }
    activeGroup = nullptr;
    leaves.clear();
    clear();
    auto root = invisibleRootItem();
    auto serial = compact ? root : group(root, "串口", "serial");
    auto boards = compact ? root : group(root, "OpenOCD", "boards");
    QHash<QString, Pane *> sources;
    QHash<Pane *, QList<Pane *>> linked;
    QList<Pane *> unbound;
    QHash<QString, int> duplicates;
    for (auto p : ordered)
    {
        if (!p->instrument && p->channel) { sources.insert(p->channel->config.key(), p); }
        duplicates[window->tabs->tabText(indexOf(p))]++;
    }
    for (auto p : ordered)
    {
        if (!p->instrument || p->instrument->flasher) { continue; }
        auto source = p->sourceKey.isEmpty() ? p->pendingSource.data() : sources.value(p->sourceKey);
        if (source && ordered.contains(source)) { linked[source].append(p); }
        else { unbound.append(p); }
    }
    auto title = [&](Pane *p)
    {
        const int index = indexOf(p);
        auto text = window->tabs->tabText(index);
        if (duplicates.value(text) > 1) { text += " · " + QString::number(index + 1); }
        return text;
    };
    auto addTool = [&](QTreeWidgetItem *parent, Pane *p, const Tool &tool)
    {
        auto text = title(p);
        if (!text.startsWith(tool.title)) { text = tool.title + " · " + text; }
        leaf(parent, {tool.kind, text, tool.glyph}, p);
    };
    for (auto p : ordered)
    {
        if (p->instrument && !p->instrument->flasher) { continue; }
        const auto id = p->searchViewId;
        if (p->instrument)
        {
            auto service = p->instrument->flasherService;
            auto board = compact ? root : group(boards, title(p), id, p, "chip");
            if (!compact)
            {
                board->setToolTip(0, title(p) + (service->busy() ? " · 任务运行中" : " · 空闲"));
                if (service->busy()) { board->setIcon(0, icon("chip", window->theme.green, 16)); }
            }
            leaf(board, {"openocd", "烧录与调试", "chip"}, p);
            leaf(board, {"rtt", "RTT 日志", "terminal"}, p);
            continue;
        }

        QString name = title(p);
        if (p->channel && p->channel->config.kind == "serial")
        {
            const auto port = p->channel->config.port;
            if (!name.contains(port, Qt::CaseInsensitive)) { name.prepend(port + " · "); }
        }
        auto device = compact ? root : group(serial, name, id, p, "plug");
        if (!compact)
        {
            const auto state = p->channel ? p->channel->state : QString();
            const QColor color = state == "connected" || state == "listening" ? window->theme.green
                : state == "error" ? window->theme.red : state == "connecting" || state == "reconnecting"
                ? window->theme.amber : window->theme.muted;
            device->setIcon(0, icon("plug", color, 16));
            device->setToolTip(0, name + " · " + (p->channel ? stateText(state) : QString("未连接")));
        }
        leaf(device, {"receive", "收发工作台", "receive"}, p);
        for (const auto &tool : tools)
        {
            bool found = false;
            for (auto child : linked.value(p))
            {
                if (child->instrument->kind != tool.kind) { continue; }
                addTool(device, child, tool);
                found = true;
            }
            if (!found && (tool.kind != "control" || !p->channel || p->channel->config.kind == "serial"))
            {
                leaf(device, tool, nullptr, p);
            }
        }
    }
    // A detached tool may have its receive page in a different window.
    QHash<QString, QTreeWidgetItem *> other;
    for (auto p : unbound)
    {
        const auto key = p->sourceKey;
        if (!other.contains(key))
        {
            auto text = p->channel ? p->channel->name : key.isEmpty() ? QString("未绑定工具") : key;
            other.insert(key, compact ? root : group(serial, text, "source/" + key));
        }
        for (const auto &tool : tools)
        {
            if (p->instrument->kind == tool.kind) { addTool(other.value(key), p, tool); }
        }
    }
    if (!compact && !serial->childCount()) { serial->setHidden(true); }
    auto add = row(boards, "新建板卡", "newBoard", "plus");
    add->setData(0, Destination, "newBoard");
    verticalScrollBar()->setValue(scroll);
}
}

QTreeWidget *createDeviceTree(Window *window)
{
    return new DeviceTree(window);
}

void Window::syncNavigationSelection()
{
    if (deviceTree) { static_cast<DeviceTree *>(deviceTree)->sync(); }
}

void resizeNavigation(Window *window)
{
    auto rail = window->rail;
    const bool compact = window->width() < 960;
    const bool moving = !compact && window->navigationMotion.state() == QAbstractAnimation::Running;
    const qreal amount = moving ? window->navigationMotion.currentValue().toReal()
                                : (window->navigationCollapsed ? 0.0 : 1.0);
    const int expandedWidth = qBound(232, window->width() / 5, 272);
    const int width = qRound((compact ? 54 : expandedWidth) * amount);
    rail->setVisible(width > 0);
    rail->setFixedWidth(width);
    const bool labels = !compact && width >= 140;
    rail->findChild<QWidget *>("navBrand")->setVisible(labels);
    static_cast<DeviceTree *>(window->deviceTree)->setCompact(compact);
    for (auto item : rail->findChildren<IconButton *>())
    {
        item->setFixedWidth(qMax(36, width - 20));
    }
    window->tabHeader->layout()->setContentsMargins(qMax(6, 52 - width), 4, 12, 0);
    auto toggle = window->centralWidget()->findChild<IconButton *>("workspaceNavigation");
    toggle->move(9, 8);
    toggle->raise();
}
}
