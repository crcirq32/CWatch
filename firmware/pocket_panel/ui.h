// The interface. ui.cpp draws every screen.
#pragma once

void uiBegin();
void uiAskButton();   // the BOOT button
bool uiKeepAwake();  // true while the screen should not switch itself off
