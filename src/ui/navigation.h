// SPDX-License-Identifier: Apache-2.0
#pragma once

class QTreeWidget;

namespace sw
{
class Window;
QTreeWidget *createDeviceTree(Window *window);
void resizeNavigation(Window *window);
}
