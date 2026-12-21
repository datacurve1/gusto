#pragma once

#include "gusto/client/rof2/compatibility.hpp"

#include <string>
#include <windows.h>

namespace gusto::client::rof2 {

bool InitializeChatInput(HMODULE module, const ValidatedClient& validation);

bool SetNativeChatInputFocus(bool focus);
bool NativeChatFocusReadback(void*& focused, void*& input, BYTE& editable);
// Set by hud_overlay while the advanced chat input is focused; KeyboardHook
// in chat_input.cpp swallows EQ keyboard-manager keys while this is true.
extern bool g_advChatSuppressKeys;

// Hide (CXWnd Show(false)) only the native chat window labeled "Other Chat"
// (fallback: second chat window). RestoreOtherChatWindow reverses it.
bool HideOtherChatWindow();
bool RestoreOtherChatWindow();

// The native chat routing table (ChannelMap at manager+0x8c, 57 channels,
// one window index per channel; window 0 is Main Chat). The client persists
// it to the UI ini on exit. hud_overlay uses these to move every channel off
// Main Chat (to window 1) and back, keeping the original map in hud.ini.
bool ReadMainChannelMap(int outMap[57]);
bool WriteMainChannelMap(const int map[57]);

} // namespace gusto::client::rof2
