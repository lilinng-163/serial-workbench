// SPDX-License-Identifier: Apache-2.0
#pragma once

class QVBoxLayout;
class QString;

namespace sw
{
class Window;
QVBoxLayout *addNavigationGroup(QVBoxLayout *layout, const QString &name, const QString &title);
void resizeNavigation(Window *window);
}
