#pragma once
// The Win32 names the input engine (input.h, icons.h) uses, served on SDL builds so the engine stays one source.
// Keys keep the Windows virtual-key numbers: controls.cfg is the same file on every system. The main thread copies
// SDL's keyboard and mouse state into in_vk[] (input_sdl_poll, devices_sdl.inc); the engine may run on a game thread.
#include <SDL.h>
#include <atomic>
#include <mutex>
#include <cstdint>
#include <cwchar>

typedef uint32_t DWORD;
typedef int32_t LONG;
typedef uint16_t WORD;
typedef uint8_t BYTE;
typedef int16_t SHORT;
typedef unsigned UINT;
typedef SDL_Window* HWND;

static inline DWORD GetTickCount() { return (DWORD)SDL_GetTicks(); }
static inline uint64_t GetTickCount64() { return (uint64_t)SDL_GetTicks64(); }
static inline LONG InterlockedExchange(volatile LONG* p, LONG v) { return __atomic_exchange_n(p, v, __ATOMIC_SEQ_CST); }
static inline LONG InterlockedAdd(volatile LONG* p, LONG v) { return __atomic_add_fetch(p, v, __ATOMIC_SEQ_CST); }
static inline LONG InterlockedAnd(volatile LONG* p, LONG v) { return __atomic_fetch_and(p, v, __ATOMIC_SEQ_CST); }

struct CRITICAL_SECTION { std::recursive_mutex m; };
static inline void InitializeCriticalSection(CRITICAL_SECTION*) {}
static inline void EnterCriticalSection(CRITICAL_SECTION* c) { c->m.lock(); }
static inline void LeaveCriticalSection(CRITICAL_SECTION* c) { c->m.unlock(); }

enum {
    VK_LBUTTON = 0x01, VK_RBUTTON = 0x02, VK_MBUTTON = 0x04, VK_XBUTTON1 = 0x05, VK_XBUTTON2 = 0x06,
    VK_BACK = 0x08, VK_TAB = 0x09, VK_RETURN = 0x0D, VK_SHIFT = 0x10, VK_CONTROL = 0x11, VK_MENU = 0x12, VK_PAUSE = 0x13,
    VK_CAPITAL = 0x14, VK_ESCAPE = 0x1B, VK_SPACE = 0x20, VK_PRIOR = 0x21, VK_NEXT = 0x22, VK_END = 0x23, VK_HOME = 0x24,
    VK_LEFT = 0x25, VK_UP = 0x26, VK_RIGHT = 0x27, VK_DOWN = 0x28, VK_INSERT = 0x2D, VK_DELETE = 0x2E, VK_HELP = 0x2F,
    VK_NUMPAD0 = 0x60, VK_MULTIPLY = 0x6A, VK_ADD = 0x6B, VK_SUBTRACT = 0x6D, VK_DECIMAL = 0x6E, VK_DIVIDE = 0x6F,
    VK_F1 = 0x70, VK_F2, VK_F3, VK_F4, VK_F5, VK_F6, VK_F7, VK_F8, VK_F9, VK_F10, VK_F11, VK_F12,
    VK_NUMLOCK = 0x90, VK_SCROLL = 0x91, VK_LSHIFT = 0xA0, VK_RSHIFT = 0xA1, VK_LCONTROL = 0xA2, VK_RCONTROL = 0xA3,
    VK_LMENU = 0xA4, VK_RMENU = 0xA5, VK_OEM_1 = 0xBA, VK_OEM_PLUS = 0xBB, VK_OEM_COMMA = 0xBC, VK_OEM_MINUS = 0xBD,
    VK_OEM_PERIOD = 0xBE, VK_OEM_2 = 0xBF, VK_OEM_3 = 0xC0, VK_OEM_4 = 0xDB, VK_OEM_5 = 0xDC, VK_OEM_6 = 0xDD, VK_OEM_7 = 0xDE,
    VK_OEM_102 = 0xE2
};

// SDL scancode of a virtual key (0 = none); letters and digits are their ASCII codes, as on Windows
static inline SDL_Scancode vk_scancode(int vk) {
    if (vk >= 'A' && vk <= 'Z') return (SDL_Scancode)(SDL_SCANCODE_A + (vk - 'A'));
    if (vk >= '1' && vk <= '9') return (SDL_Scancode)(SDL_SCANCODE_1 + (vk - '1'));
    if (vk == '0') return SDL_SCANCODE_0;
    if (vk >= VK_F1 && vk <= VK_F12) return (SDL_Scancode)(SDL_SCANCODE_F1 + (vk - VK_F1));
    if (vk >= VK_NUMPAD0 + 1 && vk <= VK_NUMPAD0 + 9) return (SDL_Scancode)(SDL_SCANCODE_KP_1 + (vk - VK_NUMPAD0 - 1));
    switch (vk) {
        case VK_NUMPAD0: return SDL_SCANCODE_KP_0;
        case VK_BACK: return SDL_SCANCODE_BACKSPACE; case VK_TAB: return SDL_SCANCODE_TAB; case VK_RETURN: return SDL_SCANCODE_RETURN;
        case VK_PAUSE: return SDL_SCANCODE_PAUSE; case VK_CAPITAL: return SDL_SCANCODE_CAPSLOCK; case VK_ESCAPE: return SDL_SCANCODE_ESCAPE;
        case VK_SPACE: return SDL_SCANCODE_SPACE; case VK_PRIOR: return SDL_SCANCODE_PAGEUP; case VK_NEXT: return SDL_SCANCODE_PAGEDOWN;
        case VK_END: return SDL_SCANCODE_END; case VK_HOME: return SDL_SCANCODE_HOME;
        case VK_LEFT: return SDL_SCANCODE_LEFT; case VK_UP: return SDL_SCANCODE_UP; case VK_RIGHT: return SDL_SCANCODE_RIGHT; case VK_DOWN: return SDL_SCANCODE_DOWN;
        case VK_INSERT: return SDL_SCANCODE_INSERT; case VK_DELETE: return SDL_SCANCODE_DELETE; case VK_HELP: return SDL_SCANCODE_HELP;
        case VK_MULTIPLY: return SDL_SCANCODE_KP_MULTIPLY; case VK_ADD: return SDL_SCANCODE_KP_PLUS; case VK_SUBTRACT: return SDL_SCANCODE_KP_MINUS;
        case VK_DECIMAL: return SDL_SCANCODE_KP_PERIOD; case VK_DIVIDE: return SDL_SCANCODE_KP_DIVIDE;
        case VK_NUMLOCK: return SDL_SCANCODE_NUMLOCKCLEAR; case VK_SCROLL: return SDL_SCANCODE_SCROLLLOCK;
        case VK_LSHIFT: return SDL_SCANCODE_LSHIFT; case VK_RSHIFT: return SDL_SCANCODE_RSHIFT;
        case VK_LCONTROL: return SDL_SCANCODE_LCTRL; case VK_RCONTROL: return SDL_SCANCODE_RCTRL;
        case VK_LMENU: return SDL_SCANCODE_LALT; case VK_RMENU: return SDL_SCANCODE_RALT;
        case VK_OEM_1: return SDL_SCANCODE_SEMICOLON; case VK_OEM_PLUS: return SDL_SCANCODE_EQUALS; case VK_OEM_COMMA: return SDL_SCANCODE_COMMA;
        case VK_OEM_MINUS: return SDL_SCANCODE_MINUS; case VK_OEM_PERIOD: return SDL_SCANCODE_PERIOD; case VK_OEM_2: return SDL_SCANCODE_SLASH;
        case VK_OEM_3: return SDL_SCANCODE_GRAVE; case VK_OEM_4: return SDL_SCANCODE_LEFTBRACKET; case VK_OEM_5: return SDL_SCANCODE_BACKSLASH;
        case VK_OEM_6: return SDL_SCANCODE_RIGHTBRACKET; case VK_OEM_7: return SDL_SCANCODE_APOSTROPHE; case VK_OEM_102: return SDL_SCANCODE_NONUSBACKSLASH;
    }
    return SDL_SCANCODE_UNKNOWN;
}

// state copied by the main thread: keys and mouse buttons by virtual key, the focused window (nullptr without focus)
static std::atomic<uint8_t> in_vk[256];
static std::atomic<HWND> in_focus_win{nullptr};
static std::atomic<bool> in_cursor_ok{false};   // a real mouse is over the window (not a finger, not over the touch controls)
static inline SHORT GetAsyncKeyState(int vk) { return vk > 0 && vk < 256 && in_vk[vk].load(std::memory_order_relaxed) ? (SHORT)0x8000 : 0; }
static inline HWND GetForegroundWindow() { return in_focus_win.load(std::memory_order_relaxed); }
