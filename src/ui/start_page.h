// SPDX-License-Identifier: Apache-2.0
#pragma once

namespace sw
{
class Window;
void installStartPage(Window *window);
void showStartPage(Window *window);
void leaveStartPage(Window *window);
bool onStartPage(const Window *window);
void resizeNavigation(Window *window);
}
