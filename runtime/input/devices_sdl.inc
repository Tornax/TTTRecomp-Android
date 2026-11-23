// SDL device layer of the input engine (input.h): what XInput, DirectInput and the HID reads do on Windows.
// Up to 4 SDL game controllers fill the XInput slots (DEV_XI0..); the DirectInput device is unused. The main thread
// copies their state (input_sdl_poll); the engine reads the copy, from whatever thread asks (psp_window_sample).
static CRITICAL_SECTION input_cs;
static volatile bool input_devices_changed = false;
static volatile LONG xi_present = 0;          // bit per connected controller slot
static int inst_claim() { inst_id = 0; return 0; }

static float sdl_pv[4][N_PADCODES];           // per slot, logical codes (deadzone applied later, like XInput)
static float sdl_axes[4][4];                  // lx, ly, rx, ry with Y up
static int sdl_fam[4] = {1, 1, 1, 1};

static int sdl_family(SDL_GameController* p) {
    switch (SDL_GameControllerGetType(p)) {
        case SDL_CONTROLLER_TYPE_PS3: case SDL_CONTROLLER_TYPE_PS4: case SDL_CONTROLLER_TYPE_PS5: return 2;
        case SDL_CONTROLLER_TYPE_XBOX360: case SDL_CONTROLLER_TYPE_XBOXONE: return 1;
        default: return 3;
    }
}

// main thread: keyboard, mouse and controllers into the copy the engine reads.
// focus: the window has the keyboard; mouse_real: a real mouse over the window that the touch controls do not take
static void input_sdl_poll(SDL_GameController* const* pads, int npads, HWND focus, bool mouse_real) {
    int nk = 0;
    const Uint8* k = SDL_GetKeyboardState(&nk);
    for (int vk = 8; vk < 256; vk++) {
        bool on = false;
        if (vk == VK_SHIFT) on = k[SDL_SCANCODE_LSHIFT] || k[SDL_SCANCODE_RSHIFT];
        else if (vk == VK_CONTROL) on = k[SDL_SCANCODE_LCTRL] || k[SDL_SCANCODE_RCTRL];
        else if (vk == VK_MENU) on = k[SDL_SCANCODE_LALT] || k[SDL_SCANCODE_RALT];
        else { SDL_Scancode sc = vk_scancode(vk); on = sc != SDL_SCANCODE_UNKNOWN && (int)sc < nk && k[sc]; }
        in_vk[vk].store(on ? 1 : 0, std::memory_order_relaxed);
    }
    Uint32 mb = mouse_real ? SDL_GetMouseState(nullptr, nullptr) : 0;
    in_vk[VK_LBUTTON] = (mb & SDL_BUTTON_LMASK) ? 1 : 0;
    in_vk[VK_RBUTTON] = (mb & SDL_BUTTON_RMASK) ? 1 : 0;
    in_vk[VK_MBUTTON] = (mb & SDL_BUTTON_MMASK) ? 1 : 0;
    in_vk[VK_XBUTTON1] = (mb & SDL_BUTTON_X1MASK) ? 1 : 0;
    in_vk[VK_XBUTTON2] = (mb & SDL_BUTTON_X2MASK) ? 1 : 0;
    in_focus_win = focus;
    in_cursor_ok = mouse_real;
    EnterCriticalSection(&input_cs);
    LONG bits = 0;
    for (int s = 0; s < 4 && s < npads; s++) {
        SDL_GameController* p = pads[s];
        memset(sdl_pv[s], 0, sizeof(sdl_pv[s]));
        if (!p) continue;
        bits |= 1 << s;
        sdl_fam[s] = sdl_family(p);
        auto B = [&](SDL_GameControllerButton x) { return SDL_GameControllerGetButton(p, x) ? 1.0f : 0.0f; };
        auto A = [&](SDL_GameControllerAxis x) { return SDL_GameControllerGetAxis(p, x) / 32767.0f; };
        float* v = sdl_pv[s];
        v[P_SOUTH] = B(SDL_CONTROLLER_BUTTON_A); v[P_EAST] = B(SDL_CONTROLLER_BUTTON_B);
        v[P_WEST] = B(SDL_CONTROLLER_BUTTON_X); v[P_NORTH] = B(SDL_CONTROLLER_BUTTON_Y);
        v[P_L1] = B(SDL_CONTROLLER_BUTTON_LEFTSHOULDER); v[P_R1] = B(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
        v[P_L3] = B(SDL_CONTROLLER_BUTTON_LEFTSTICK); v[P_R3] = B(SDL_CONTROLLER_BUTTON_RIGHTSTICK);
        v[P_SELECT] = B(SDL_CONTROLLER_BUTTON_BACK); v[P_START] = B(SDL_CONTROLLER_BUTTON_START);
        v[P_DUP] = B(SDL_CONTROLLER_BUTTON_DPAD_UP); v[P_DDOWN] = B(SDL_CONTROLLER_BUTTON_DPAD_DOWN);
        v[P_DLEFT] = B(SDL_CONTROLLER_BUTTON_DPAD_LEFT); v[P_DRIGHT] = B(SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
        float lt = A(SDL_CONTROLLER_AXIS_TRIGGERLEFT), rt = A(SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
        const float tz = 30.0f / 255.0f;   // XInput's trigger threshold
        v[P_L2] = lt <= tz ? 0.0f : std::min(1.0f, (lt - tz) / (1.0f - tz));
        v[P_R2] = rt <= tz ? 0.0f : std::min(1.0f, (rt - tz) / (1.0f - tz));
        sdl_axes[s][0] = A(SDL_CONTROLLER_AXIS_LEFTX); sdl_axes[s][1] = -A(SDL_CONTROLLER_AXIS_LEFTY);
        sdl_axes[s][2] = A(SDL_CONTROLLER_AXIS_RIGHTX); sdl_axes[s][3] = -A(SDL_CONTROLLER_AXIS_RIGHTY);
    }
    xi_present = bits;
    LeaveCriticalSection(&input_cs);
}
