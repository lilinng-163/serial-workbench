// SPDX-License-Identifier: Apache-2.0
#include "navigation.h"
#include "window.h"

namespace sw
{
QVBoxLayout *addNavigationGroup(QVBoxLayout *layout, const QString &name, const QString &title)
{
    auto section = new QWidget();
    auto group = new QVBoxLayout(section);
    group->setContentsMargins(0, 5, 0, 0);
    group->setSpacing(2);
    layout->addWidget(section);
    auto heading = new QToolButton();
    heading->setObjectName(name);
    heading->setProperty("navGroup", true);
    heading->setText(title);
    heading->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    heading->setCursor(Qt::PointingHandCursor);
    heading->setCheckable(true);
    heading->setChecked(true);
    heading->setArrowType(Qt::DownArrow);
    heading->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    heading->setMinimumHeight(32);
    group->addWidget(heading);
    auto children = new QWidget();
    children->setObjectName("navChildren");
    auto items = new QVBoxLayout(children);
    items->setContentsMargins(12, 0, 0, 0);
    items->setSpacing(2);
    group->addWidget(children);
    QObject::connect(heading, &QToolButton::toggled, children, [heading, children](bool expanded)
    {
        heading->setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);
        children->setVisible(expanded);
    });
    return items;
}

void resizeNavigation(Window *window)
{
    auto rail = window->rail;
    const bool compact = window->width() < 960;
    const bool moving = !compact && window->navigationMotion.state() == QAbstractAnimation::Running;
    const qreal amount = moving ? window->navigationMotion.currentValue().toReal()
                                : (window->navigationCollapsed ? 0.0 : 1.0);
    const int width = qRound((compact ? 54 : 232) * amount);
    rail->setVisible(width > 0);
    rail->setFixedWidth(width);
    const bool labels = !compact && width >= 140;
    rail->findChild<QWidget *>("navBrand")->setVisible(labels);
    for (auto heading : rail->findChildren<QToolButton *>())
    {
        if (!heading->property("navGroup").toBool()) { continue; }
        heading->setVisible(!compact);
        auto children = heading->parentWidget()->findChild<QWidget *>("navChildren", Qt::FindDirectChildrenOnly);
        children->setVisible(compact || heading->isChecked());
        children->layout()->setContentsMargins(compact ? 0 : 12, 0, 0, 0);
    }
    for (auto item : rail->findChildren<IconButton *>())
    {
        const bool nested = item->property("destination").isValid();
        item->setFixedWidth(qMax(36, width - 20 - (nested && !compact ? 12 : 0)));
    }
    window->tabHeader->layout()->setContentsMargins(qMax(6, 52 - width), 4, 12, 0);
    auto toggle = window->centralWidget()->findChild<IconButton *>("workspaceNavigation");
    toggle->move(9, 8);
    toggle->raise();
}
}
