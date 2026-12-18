#include <fstream>
#include "input.hpp"
#include <unistd.h>
#ifdef __linux__
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#endif

Input::Input(Uint32 window, bool handheld) : bottom(window) {
#ifdef __linux__
    if (!handheld)
        return;
    // KMSDRM may omit the window ID. Identify the lower panel by its physical bus.
    const char *bus = getenv("BANANA_TOUCH");
    if (!bus || !*bus)
        bus = "fe5e0000.i2c";
    namespace fs = std::filesystem;
    std::error_code ec;
    for (fs::directory_iterator it("/sys/class/input", ec), end; !ec && it != end; it.increment(ec)) {
        auto node = it->path().filename();
        if (!node.native().starts_with("event"))
            continue;
        std::error_code error;
        auto path = fs::canonical(it->path() / "device", error);
        if (error || path.native().find(bus) == std::string::npos)
            continue;
        int f = open((fs::path("/dev/input") / node).c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (f < 0)
            continue;
        input_absinfo ax{}, ay{}, slots{};
        if (!ioctl(f, EVIOCGABS(ABS_MT_SLOT), &slots) && !ioctl(f, EVIOCGABS(ABS_MT_POSITION_X), &ax) &&
            !ioctl(f, EVIOCGABS(ABS_MT_POSITION_Y), &ay) && ax.maximum > ax.minimum &&
            ay.maximum > ay.minimum) {
            fd = f;
            xmin = ax.minimum;
            xmax = ax.maximum;
            ymin = ay.minimum;
            ymax = ay.maximum;
            slot = slots.value;
            x = ax.value;
            y = ay.value;
            fprintf(stderr, "Bottom touch: %s (%s)\n", node.c_str(), bus);
            return;
        }
        close(f);
    }
    fprintf(stderr, "No lower touch device for %s. Only window-specific SDL taps enabled.\n", bus);
#endif
}
Input::~Input() {
    if (fd >= 0)
        close(fd);
}

void Input::begin(App *a, int x, int y) {
    waking = a->hidden;
    if (waking)
        tap(a, x, y);
    else
        a->activity = NOW;
    tracking = true;
    dragged = false;
    origin = a->page;
    sx = x;
    sy = last_y = y;
}
void Input::motion(App *a, int x, int y) {
    if (!tracking || waking || a->page != origin || a->hidden)
        return;
    if (std::max(abs(x - sx), abs(y - sy)) > 20)
        dragged = true;
    a->activity = NOW;
    if (!dragged || abs(y - sy) < abs(x - sx))
        return;
    if (a->page == REMOTE && (!a->music || sy < 320 || sy >= 608))
        return;
    int steps = (last_y - y) / 64;
    if (!steps)
        return;
    last_y -= steps * 64;
    if (a->page == REMOTE)
        scroll(a, steps);
    else if (!a->rows.empty()) {
        a->focus = {-1, -1};
        int n = page_size(a);
        a->first = std::clamp(a->first + steps, 0, std::max(0, int(a->rows.size()) - n));
        a->cursor = std::clamp(a->cursor, a->first, a->first + n - 1);
        a->dirty = true;
    }
}
void Input::finish(App *a, int x, int y) {
    if (!tracking || waking || origin != a->page) {
        tracking = false;
        return;
    }
    motion(a, x, y);
    tracking = false;
    if (a->hidden || !dragged) {
        tap(a, x, y);
        return;
    }
    if (a->page == SONGS && abs(x - sx) > 82 && abs(x - sx) > abs(y - sy))
        swipe_album(a, x < sx ? 1 : -1);
    if (a->page == REMOTE && abs(y - sy) < 45) {
        for (auto &hit : layout(a, nullptr)) {
            SDL_Point pt{sx, sy};
            if (hit.cmd == Cmd::Seek && SDL_PointInRect(&pt, &hit.rect)) {
                dispatch(a, Cmd::Seek, x);
                break;
            }
        }
    }
}
void Input::poll_panel(App *a) {
#ifdef __linux__
    if (fd < 0)
        return;
    input_event events[64];
    ssize_t bytes;
    while ((bytes = read(fd, events, sizeof events)) > 0) {
        for (size_t i = 0; i < size_t(bytes) / sizeof(input_event); ++i) {
            auto [time, type, code, value] = events[i];
            if (type == EV_SYN && code == SYN_DROPPED) {
                tracking = down = release = false;
                dropped = true;
            }
            if (type == EV_SYN && code == SYN_REPORT) {
                int px = std::clamp((x - xmin) * 1023 / (xmax - xmin), 0, 1023);
                int py = std::clamp((y - ymin) * 767 / (ymax - ymin), 0, 767);
                if (release)
                    finish(a, px, py);
                else if (down && !tracking)
                    begin(a, px, py);
                else if (down)
                    motion(a, px, py);
                release = dropped = false;
            }
            if (type != EV_ABS || dropped)
                continue;
            if (code == ABS_MT_SLOT)
                slot = value;
            if (slot != 0)
                continue;
            if (code == ABS_MT_POSITION_X)
                x = value;
            if (code == ABS_MT_POSITION_Y)
                y = value;
            if (code == ABS_MT_TRACKING_ID) {
                release = down && value < 0;
                down = value >= 0;
            }
        }
    }
#endif
}
static SDL_Keycode button(int b) {
    switch (b) {
    case SDL_CONTROLLER_BUTTON_A:
        return SDLK_b;
    case SDL_CONTROLLER_BUTTON_B:
        return SDLK_RETURN;
    case SDL_CONTROLLER_BUTTON_X:
        return SDLK_x;
    case SDL_CONTROLLER_BUTTON_Y:
        return SDLK_y;
    case SDL_CONTROLLER_BUTTON_START:
        return SDLK_SPACE;
    case SDL_CONTROLLER_BUTTON_BACK:
        return SDLK_TAB;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:
        return SDLK_q;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:
        return SDLK_e;
    case SDL_CONTROLLER_BUTTON_LEFTSTICK:
        return SDLK_s;
    case SDL_CONTROLLER_BUTTON_RIGHTSTICK:
        return SDLK_v;
    case SDL_CONTROLLER_BUTTON_DPAD_UP:
        return SDLK_UP;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
        return SDLK_DOWN;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
        return SDLK_LEFT;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
        return SDLK_RIGHT;
    default:
        return 0;
    }
}
void Input::process(App *a, const SDL_Event *e) {
    if (a->locked)
        repeating = 0;
    if (!e) {
        poll_panel(a);
        if (repeating && NOW >= next) {
            action(a, repeating, true);
            next = NOW + 145;
        }
        return;
    }
    switch (e->type) {
    case SDL_QUIT:
        a->quit = true;
        break;
    case SDL_WINDOWEVENT:
        if (e->window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
            held = pressed = tracking = false;
            repeating = 0;
        }
        if (e->window.event == SDL_WINDOWEVENT_CLOSE)
            a->quit = true;
        break;
    case SDL_KEYDOWN:
        action(a, e->key.keysym.sym, e->key.repeat);
        break;
    case SDL_CONTROLLERBUTTONDOWN: {
        if (a->locked)
            break;
        SDL_Keycode k = button(e->cbutton.button);
        if (k)
            action(a, k, false);
        if (k == SDLK_LEFT || k == SDLK_RIGHT || k == SDLK_DOWN || k == SDLK_UP) {
            repeating = k;
            next = NOW + 420;
        }
        break;
    }
    case SDL_CONTROLLERBUTTONUP:
        if (button(e->cbutton.button) == repeating)
            repeating = 0;
        break;
    case SDL_CONTROLLERAXISMOTION: {
        int axis = e->caxis.axis;
        if (axis >= SDL_CONTROLLER_AXIS_MAX)
            break;
        int v = (e->caxis.value > 17500) - (e->caxis.value < -17500);
        if (v == axes[axis])
            break;
        axes[axis] = v;
        if (!v || a->locked)
            break;
        if (axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT)
            action(a, SDLK_1, false);
        if (axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT)
            action(a, SDLK_2, false);
        if (axis == SDL_CONTROLLER_AXIS_RIGHTX)
            action(a, v < 0 ? SDLK_F1 : SDLK_F2, false);
        if (axis == SDL_CONTROLLER_AXIS_RIGHTY)
            action(a, v < 0 ? SDLK_F3 : SDLK_F4, false);
        if (axis == SDL_CONTROLLER_AXIS_LEFTX)
            action(a, v < 0 ? SDLK_j : SDLK_l, false);
        if (axis == SDL_CONTROLLER_AXIS_LEFTY)
            action(a, v < 0 ? SDLK_i : SDLK_k, false);
        break;
    }
    case SDL_MOUSEBUTTONDOWN:
        held = e->button.which != SDL_TOUCH_MOUSEID && e->button.windowID == bottom &&
               e->button.button == SDL_BUTTON_LEFT;
        if (held)
            begin(a, e->button.x, e->button.y);
        break;
    case SDL_MOUSEMOTION:
        if (held && e->motion.windowID == bottom)
            motion(a, e->motion.x, e->motion.y);
        break;
    case SDL_MOUSEBUTTONUP:
        if (held && e->button.windowID == bottom && e->button.which != SDL_TOUCH_MOUSEID &&
            e->button.button == SDL_BUTTON_LEFT)
            finish(a, e->button.x, e->button.y);
        held = false;
        break;
    case SDL_FINGERDOWN:
        if (fd < 0 && !pressed && e->tfinger.windowID == bottom) {
            pressed = true;
            begin(a, int(e->tfinger.x * 1024), int(e->tfinger.y * 768));
            device = e->tfinger.touchId;
            finger = e->tfinger.fingerId;
        }
        break;
    case SDL_FINGERMOTION:
        if (pressed && device == e->tfinger.touchId && finger == e->tfinger.fingerId &&
            e->tfinger.windowID == bottom)
            motion(a, int(e->tfinger.x * 1024), int(e->tfinger.y * 768));
        break;
    case SDL_FINGERUP:
        if (pressed && device == e->tfinger.touchId && finger == e->tfinger.fingerId) {
            pressed = false;
            if (e->tfinger.windowID == bottom)
                finish(a, int(e->tfinger.x * 1024), int(e->tfinger.y * 768));
        }
        break;
    }
}

BottomScreen::BottomScreen(bool device) {
    if (!device)
        return;
    std::string dir;
    std::ifstream map("/run/banana/backlight-bottom");
    if (std::getline(map, dir) && std::filesystem::path(dir).parent_path() == "/sys/class/backlight" &&
        std::filesystem::path(dir).filename().string().starts_with("backlight")) {
        power = dir + "/bl_power";
        fprintf(stderr, "Bottom screen: %s\n", power.c_str());
    } else
        fprintf(stderr, "No BananaOS bottom backlight mapping\n");
}
bool BottomScreen::set(bool dark) {
    if (power.empty() || off == dark)
        return true;
    std::ofstream file(power);
    if (!(file << (dark ? 4 : 0) << '\n' << std::flush)) {
        fprintf(stderr, "Cannot switch bottom backlight %s\n", dark ? "off" : "on");
        return false;
    }
    off = dark;
    return true;
}
void BottomScreen::sync(App &app) {
    if (!set(app.hidden)) {
        app.hidden = false;
        app.activity = NOW;
        message(&app, "Bottom screen power control unavailable");
    }
}
BottomScreen::~BottomScreen() { set(false); }
