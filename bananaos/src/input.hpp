#pragma once
#include "cmp.hpp"

class Input {
    Uint32 bottom;
    int axes[SDL_CONTROLLER_AXIS_MAX]{};
    bool held{}, pressed{};
    SDL_TouchID device{};
    SDL_FingerID finger{};
    SDL_Keycode repeating{};
    uint64_t next{};
    int fd = -1;
    int slot{}, x{}, y{}, xmin{}, ymin{}, xmax{}, ymax{};
    bool down{}, release{}, dropped{};
    bool tracking{}, dragged{}, waking{};
    int sx{}, sy{}, last_y{};
    Page origin{};
    void begin(App *, int, int);
    void motion(App *, int, int);
    void finish(App *, int, int);
    void poll_panel(App *);

  public:
    Input(Uint32 bottom, bool handheld);
    ~Input();
    Input(const Input &) = delete;
    Input &operator=(const Input &) = delete;
    void process(App *, const SDL_Event *);
};

// Use BananaOS's panel mapping instead of relying on backlight numbering.
class BottomScreen {
    std::string power;
    bool off{};
    bool set(bool);

  public:
    explicit BottomScreen(bool device);
    explicit BottomScreen(const std::filesystem::path &node) : power(node.string()) {}
    ~BottomScreen();
    BottomScreen(const BottomScreen &) = delete;
    BottomScreen &operator=(const BottomScreen &) = delete;
    void sync(App &);
};
