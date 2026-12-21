#pragma once

#include "gusto/client/rof2/compatibility.hpp"

#include <windows.h>

namespace gusto::client::rof2 {

bool InitializeChatInput(HMODULE module, const ValidatedClient& validation);

bool SetNativeChatInputFocus(bool focus);
// Set by hud_overlay while the advanced chat input is focused; KeyboardHook
// in chat_input.cpp swallows EQ keyboard-manager keys while this is true.
extern bool g_advChatSuppressKeys;

// Hide (CXWnd Show(false)) only the native chat window labeled "Other Chat"
// (fallback: second chat window). RestoreOtherChatWindow reverses it.
bool HideOtherChatWindow();
bool RestoreOtherChatWindow();

} // namespace gusto::client::rof2
