#include "input.hpp"
#include "cmp.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <fstream>
#include <sys/resource.h>
#include <signal.h>
namespace fs = std::filesystem;

static double saved(const App &a) {
    for (auto &file : fs::directory_iterator(a.lib.state)) {
        if (file.path().extension() != ".state")
            continue;
        std::ifstream f(file.path());
        std::string name;
        double pos;
        if (std::getline(f, name) && name == a.lib.item[a.index].name && f >> pos)
            return pos;
    }
    return -1;
}

static int prop(App *a, const char *name) {
    int64_t n = -1;
    mpv_get_property(a->mp, name, MPV_FORMAT_INT64, &n);
    return n;
}
static void pump(App *a, int ms) {
    uint32_t frame[320 * 180];
    int size[] = {320, 180};
    size_t pitch = 320 * 4;
    char format[] = "bgr0";
    mpv_render_param rp[] = {{MPV_RENDER_PARAM_SW_SIZE, size},
                             {MPV_RENDER_PARAM_SW_FORMAT, format},
                             {MPV_RENDER_PARAM_SW_STRIDE, &pitch},
                             {MPV_RENDER_PARAM_SW_POINTER, frame},
                             {}};
    uint64_t until = NOW + ms;
    do {
        handle_events(a);
        if (mpv_render_context_update(a->render) & MPV_RENDER_UPDATE_FRAME)
            assert(!mpv_render_context_render(a->render, rp));
        SDL_FlushEvent(SDL_USEREVENT);
        SDL_Delay(4);
    } while (NOW < until);
    mpv_get_property(a->mp, "time-pos", MPV_FORMAT_DOUBLE, &a->pos);
}
static void wait_load(App *a) {
    for (int n = 0; n < 80 && !a->loaded; n++)
        pump(a, 50);
    assert(a->loaded);
    pump(a, 150);
}
static void key(App *a, int k) {
    action(a, k, false);
    pump(a, 160);
}
static void expect(App *a, double pos) {
    fprintf(stderr, "expected %.1f actual %.2f\n", pos, a->pos);
    assert(fabs(a->pos - pos) < 2);
}
static void input_tests() {
    App a;
    a.lib.item.push_back({"/tmp/video.mkv", false});
    a.index = 0;
    a.page = REMOTE;
    a.video_root = "/tmp";
    Input in(2, false);
    SDL_Event e{};
    auto touch = [&](Uint32 type, Uint32 window, int finger = 1, int device = 1) {
        e.tfinger = {type, 0, device, finger, .14f, .85f, 0, 0, 1, window};
        in.process(&a, &e);
    };
    touch(SDL_FINGERUP, 2);
    touch(SDL_FINGERDOWN, 1);
    touch(SDL_FINGERUP, 1);
    touch(SDL_FINGERDOWN, 0);
    touch(SDL_FINGERUP, 0);
    touch(SDL_FINGERDOWN, 2);
    touch(SDL_FINGERUP, 1);
    touch(SDL_FINGERDOWN, 2);
    touch(SDL_FINGERUP, 2, 2);
    touch(SDL_FINGERUP, 2, 1, 2);
    assert(a.page == REMOTE);
    touch(SDL_FINGERUP, 2);
    assert(a.page == BROWSER);
    a.page = REMOTE;
    tap(&a, 500, 50);
    assert(a.locked);
    e = {};
    e.type = SDL_CONTROLLERBUTTONDOWN;
    e.cbutton.button = SDL_CONTROLLER_BUTTON_START;
    in.process(&a, &e);
    assert(!a.quit);
    tap(&a, 500, 50);
    assert(!a.locked);
    a.index = -1;
    in.process(&a, &e);
    assert(!a.quit);
    a.locked = true;
    e = {};
    e.type = SDL_KEYDOWN;
    e.key.keysym.sym = SDLK_ESCAPE;
    in.process(&a, &e);
    assert(a.quit);
    a.quit = false;
    e = {};
    e.type = SDL_WINDOWEVENT;
    e.window.event = SDL_WINDOWEVENT_CLOSE;
    in.process(&a, &e);
    assert(a.quit);
}
static void check_seasons(const Library &lib) {
    App app;
    app.lib = lib;
    app.video_root = lib.dir;
    open_page(&app, BROWSER);
    assert(TTF_Init() == 0);
    SDL_Surface *screens[2]{};
    SDL_Renderer *renderers[2]{};
    for (int i = 0; i < 2; ++i) {
        int width = i ? 1024 : 640, height = width * 3 / 4;
        auto *screen = screens[i] =
            SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, SDL_PIXELFORMAT_ARGB8888);
        assert(screen);
        auto *r = renderers[i] = SDL_CreateSoftwareRenderer(screen);
        assert(r && !SDL_RenderSetLogicalSize(r, 1024, 768));
        auto render = [&]() {
            draw_controls(&app, r);
            SDL_RenderPresent(r);
            auto *data = static_cast<Uint32 *>(screen->pixels);
            return std::vector<Uint32>(data, data + width * height);
        };
        auto first = render();
        std::swap(app.rows[1], app.rows[2]);
        assert(first != render());
        std::swap(app.rows[1], app.rows[2]);
        app.hidden = true;
        auto blank = render();
        app.save_failed = true;
        assert(blank != render());
        app.save_failed = app.hidden = false;
    }
    release_fonts();
    for (int i = 0; i < 2; ++i) {
        SDL_DestroyRenderer(renderers[i]);
        SDL_FreeSurface(screens[i]);
    }
    TTF_Quit();
    puts("PASS: distinct season labels and hidden-screen warning at 640x480 and 1024x768");
}
static void library_tests() {
    Library lib;
    auto root = fs::path(getenv("CMP_STATE")) / "mixed";
    fs::create_directories(root / "Season 1");
    fs::create_directories(root / "Season 2");
    strcpy(lib.state, root.c_str());
    for (auto name : {"Season 1/01.mkv", "Season 2/01.mkv", "Bonus.MP4", "01.mp3", "02.FLAC"})
        std::ofstream{root / name};
    std::ofstream(root / "last-music") << (root / "02.FLAC").string();
    assert(scan(&lib, root.c_str(), Media::Music) == 1 && lib.count() == 2 && lib.album_count() == 1);
    assert(scan(&lib, root.c_str(), Media::Video) == 0 && lib.count() == 3 && lib.album_count() == 0);
    assert(!strcmp(browser_label(lib, 0), "Bonus.MP4"));
    assert(!strcmp(browser_label(lib, 1), "Season 1/01.mkv"));
    assert(!strcmp(browser_label(lib, 2), "Season 2/01.mkv"));
    check_seasons(lib);
    assert(scan(&lib, (root / "Bonus.MP4").c_str(), Media::Music) == 0 && lib.count() == 3);
    assert(scan(&lib, (root / "01.mp3").c_str(), Media::Video) == 0 && lib.count() == 2);
    auto big = root / "large";
    fs::create_directory(big);
    for (int n = 0; n < 5000; ++n)
        std::ofstream{big / (std::to_string(n) + ".flac")};
    assert(scan(&lib, big.c_str()) == 0 && lib.count() == 5000);
    for (auto &item : lib.item)
        assert(item.fraction < 0);
    for (int i = 0; i < 7; ++i)
        assert(progress(lib, i) == 0);
    for (int i = 7; i < lib.count(); ++i)
        assert(lib.item[i].fraction < 0);
}
static void device_button(App *a, int button) {
    Input input(2, false);
    SDL_Event e{};
    e.type = SDL_CONTROLLERBUTTONDOWN;
    e.cbutton.button = button;
    input.process(a, &e);
    e.type = SDL_CONTROLLERBUTTONUP;
    input.process(a, &e);
}
static void drag(App *a, int x, int y, int endx, int endy) {
    Input input(2, false);
    SDL_Event e{};
    for (auto type : {SDL_FINGERDOWN, SDL_FINGERMOTION, SDL_FINGERUP}) {
        float px = type == SDL_FINGERDOWN ? x : endx, py = type == SDL_FINGERDOWN ? y : endy;
        e.tfinger = {Uint32(type), 0, 11, 2, px / 1024, py / 768, 0, 0, 1, 2};
        input.process(a, &e);
    }
}
static void universal_tests(fs::path sample) {
    App app, *a = &app;
    auto root = fs::path(getenv("CMP_STATE")) / "universal";
    fs::create_directories(root / "state");
    strcpy(a->lib.state, (root / "state").c_str());
    a->video_root = (root / "mplayer").string();
    a->music_root = (root / "music").string();
    fs::create_directory(a->video_root);
    fs::create_directory(a->music_root);
    refresh(a);
    assert(a->page == HOME && !a->loaded && a->index == -1);
    assert(!open_player(a));
    tap(a, 220, 510);
    assert(a->page == BROWSER && a->rows.empty());
    {
        App both;
        strcpy(both.lib.state, a->lib.state);
        both.video_root = (root / "Videos").string();
        both.music_root = (root / "Music").string();
        both.extra_music = a->music_root;
        both.extra_video = a->video_root;
        for (auto &dir : {both.video_root, both.extra_video}) {
            fs::create_directories(fs::path(dir) / "Same");
            std::ofstream(fs::path(dir) / "Same" / "01.mkv");
        }
        fs::create_directory(both.music_root);
        std::ofstream(fs::path(both.music_root) / "01.opus");
        std::ofstream(fs::path(both.extra_music) / "02.mp3");
        refresh(&both);
        assert(both.lib.count() == 4 && both.lib.albums == std::vector<int>({2, 3}));
        open_page(&both, BROWSER);
        assert(both.rows.size() == 2 && both.rows[0].text == "Same");
        tap(&both, 150, 244);
        assert(both.path == both.extra_video + "/Same" && both.rows.size() == 1);
        both.extra_music = both.music_root;
        both.extra_video = both.video_root;
        refresh(&both);
        open_page(&both, BROWSER);
        assert(both.lib.count() == 2 && both.rows.size() == 1);
        fs::remove_all(root / "mplayer" / "Same");
        fs::remove(root / "music" / "02.mp3");
    }
    auto season = root / "mplayer" / "Orbit" / "Season 1";
    fs::create_directories(season);
    for (int n = 1; n <= 10; ++n)
        fs::create_hard_link(sample / "Orbit - 002 - Into the Blue.mkv",
                             season / (std::to_string(n) + ".mkv"));
    for (auto album : {"Dawn", "Dusk"}) {
        auto dir = root / "music" / "Orbit" / album;
        fs::create_directories(dir);
        for (int n = 1; n <= 6; ++n)
            fs::create_hard_link(sample / "sample.flac", dir / (std::to_string(n) + ".flac"));
    }
    tap(a, 510, 475);
    assert(a->rows.size() == 1 && a->rows[0].text == "Orbit");
    tap(a, 150, 141);
    tap(a, 150, 141);
    assert(a->rows.size() == 10);
    drag(a, 520, 560, 520, 360);
    assert(a->first == 3 && !a->loaded);
    tap(a, 190, 460);
    wait_load(a);
    assert(a->index == 7 && !a->music);
    device_button(a, SDL_CONTROLLER_BUTTON_START);
    pump(a, 120);
    assert(a->paused && !a->quit);
    auto focus = [&] {
        auto hits = layout(a, nullptr);
        return hits.at(focused(a, hits)).cmd;
    };
    assert(focus() == Cmd::Play);
    device_button(a, SDL_CONTROLLER_BUTTON_DPAD_UP);
    assert(focus() == Cmd::Lock);
    device_button(a, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
    device_button(a, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
    assert(focus() == Cmd::Hide);
    device_button(a, SDL_CONTROLLER_BUTTON_B);
    assert(a->hidden);
    drag(a, 512, 309, 514, 309);
    assert(!a->hidden && a->paused);
    assert(focus() == Cmd::Play);
    device_button(a, SDL_CONTROLLER_BUTTON_DPAD_DOWN);
    device_button(a, SDL_CONTROLLER_BUTTON_DPAD_DOWN);
    assert(focus() == Cmd::Subtitle);
    device_button(a, SDL_CONTROLLER_BUTTON_B);
    assert(a->page == SUBS);
    device_button(a, SDL_CONTROLLER_BUTTON_A);
    assert(focus() == Cmd::Subtitle && a->paused);
    assert(prop(a, "sid") == 1 && prop(a, "aid") == 1);
    tap(a, 350, 650);
    assert(a->page == SUBS && a->rows.size() == 3);
    tap(a, 350, 225);
    pump(a, 150);
    assert(prop(a, "sid") == 2 && prop(a, "aid") == 1);
    tap(a, 350, 650);
    tap(a, 350, 142);
    pump(a, 150);
    assert(prop(a, "sid") == 1);
    tap(a, 870, 650);
    tap(a, 747, 130);
    double scale = a->scale;
    tap(a, 198, 232);
    tap(a, 295, 50);
    assert(a->page == SETTINGS && a->scale == scale);
    tap(a, 920, 230);
    assert(a->scale > scale);
    tap(a, 75, 53);
    assert(a->page == REMOTE);
    jump_to(a, 25);
    pump(a, 150);
    tap(a, 343, 439);
    pump(a, 150);
    expect(a, 85);
    tap(a, 343, 439);
    pump(a, 150);
    expect(a, 25);
    tap(a, 825, 305);
    assert(a->page == CONFIRM);
    tap(a, 190, 502);
    assert(a->index == 7 && a->page == REMOTE);
    tap(a, 896, 50);
    assert(a->hidden);
    tap(a, 509, 310);
    assert(!a->hidden && a->paused);
    tap(a, 85, 50);
    assert(a->page == BROWSER && a->cursor == 7 && a->first == 3 && a->paused);
    for (int n = 0; n < 3; ++n)
        device_button(a, SDL_CONTROLLER_BUTTON_A);
    assert(a->page == HOME);
    tap(a, 770, 526);
    assert(a->page == ALBUMS);
    tap(a, 850, 50);
    assert(a->page == ARTISTS);
    tap(a, 200, 140);
    assert(a->page == ALBUMS && a->rows.size() == 2);
    tap(a, 200, 140);
    assert(a->page == SONGS);
    tap(a, 245, 236);
    wait_load(a);
    int playing = a->index;
    for (int n = 0; n < 6; n++)
        device_button(a, SDL_CONTROLLER_BUTTON_DPAD_DOWN);
    assert(focus() == Cmd::SelectRow && a->first == 2 && a->index == playing);
    device_button(a, SDL_CONTROLLER_BUTTON_DPAD_DOWN);
    assert(focus() == Cmd::Lyrics);
    device_button(a, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
    assert(focus() == Cmd::Settings);
    puts("PASS: D-pad focus, A selection, queue scroll, wake-only touch");
    assert(playing == 10 && a->music);
    device_button(a, SDL_CONTROLLER_BUTTON_START);
    pump(a, 100);
    assert(a->paused && !a->quit);
    device_button(a, SDL_CONTROLLER_BUTTON_START);
    pump(a, 100);
    tap(a, 888, 663);
    assert(a->page == SETTINGS && a->path == "music" && a->tab == 1);
    tap(a, 80, 55);
    device_button(a, SDL_CONTROLLER_BUTTON_A);
    assert(a->page == SONGS);
    drag(a, 825, 303, 180, 302);
    assert(a->preview == 1 && a->rows[0].id == 16 && a->index == playing && !a->paused);
    drag(a, 447, 520, 447, 380);
    assert(a->first == 1 && a->index == playing);
    tap(a, 210, 603);
    wait_load(a);
    assert(a->index == 21 && a->music);
    jump_to(a, 12);
    pump(a, 150);
    while (a->page != HOME)
        back(a);
    assert(!a->paused && a->recent[1] == 21);
    tap(a, 331, 160);
    wait_load(a);
    assert(!a->music && a->index == 7);
    expect(a, 25);
    back(a);
    refresh(a);
    assert(a->recent[0] == 7 && a->recent[1] == 21);
    tap(a, 350, 280);
    wait_load(a);
    expect(a, 12);
    back(a);
    device_button(a, SDL_CONTROLLER_BUTTON_A);
    assert(a->page == EXIT && !a->quit);
    device_button(a, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
    device_button(a, SDL_CONTROLLER_BUTTON_B);
    assert(a->quit);
    puts("PASS: unified home, 8th episode, 6th track, artists, previews, drag, undo, settings, Start, Back, "
         "resume");
}

static void panel_tests() {
    auto read = [](std::string p) {
        int v = -1;
        std::ifstream(p) >> v;
        return v;
    };
    bool live = getenv("CMP_TEST_BACKLIGHT");
    std::string bottom, top;
    if (live) {
        std::getline(std::ifstream("/run/banana/backlight-bottom"), bottom);
        assert(bottom == "/sys/class/backlight/backlight0" || bottom == "/sys/class/backlight/backlight1");
        top = bottom;
        top.back() = bottom.back() == '0' ? '1' : '0';
        top += "/bl_power";
        bottom += "/bl_power";
    } else {
        bottom = std::string(getenv("CMP_STATE")) + "/mock-bottom";
        top = std::string(getenv("CMP_STATE")) + "/mock-top";
        std::ofstream(bottom) << 0;
        std::ofstream(top) << 0;
    }
    assert(read(bottom) == 0 && read(top) == 0);
    App a;
    a.page = REMOTE;
    a.index = 0;
    a.lib.item.push_back({"/tmp/test.mkv", false});
    a.paused = true;
    {
        Input input(2, false);
        auto power = live ? BottomScreen(true) : BottomScreen(fs::path(bottom));
        dispatch(&a, Cmd::Hide);
        power.sync(a);
        SDL_Delay(200);
        assert(read(bottom) == 4 && read(top) == 0);
        SDL_Event e{};
        e.tfinger = {SDL_FINGERDOWN, 0, 2, 1, .5f, .4f, 0, 0, 1, 2};
        input.process(&a, &e);
        power.sync(a);
        assert(!a.hidden && read(bottom) == 0 && read(top) == 0);
        e.type = SDL_FINGERUP;
        input.process(&a, &e);
        assert(a.paused && !a.hidden);
        a.hidden = true;
        power.sync(a);
        assert(read(bottom) == 4);
    }
    assert(read(bottom) == 0 && read(top) == 0);
    puts("PASS: bottom bl_power 0 -> 4 -> 0 on finger down, upper stays 0, destructor restores bottom");
}

int main(int argc, char **argv) {
    assert(argc == 2);
    SDL_Init(SDL_INIT_TIMER | SDL_INIT_EVENTS);
    panel_tests();
    if (getenv("CMP_TEST_PANEL_ONLY"))
        return 0;
    input_tests();
    library_tests();
    {
        App app = {}, *a = &app;
        strcpy(a->lib.state, getenv("CMP_STATE"));
        assert(scan(&a->lib, argv[1]) == 0 && a->lib.count() == 4);
        assert(strstr(a->lib.item[1].name.c_str(), "003") && strstr(a->lib.item[2].name.c_str(), "010"));
        a->video_root = a->music_root = a->lib.dir;
        assert(open_player(a) == 0);
        load(a, 0);
        wait_load(a);
        key(a, SDLK_RETURN);
        assert(a->paused);
        key(a, SDLK_DOWN);
        expect(a, 0);
        key(a, SDLK_RETURN);
        expect(a, 85);
        key(a, SDLK_RETURN);
        key(a, SDLK_UP);
        expect(a, 0);
        action(a, SDLK_2, false);
        assert(save_state(a, false) && fabs(saved(*a) - 85) < .2);
        pump(a, 200);
        expect(a, 85);
        key(a, SDLK_1);
        expect(a, 0);
        key(a, SDLK_2);
        expect(a, 85);
        key(a, SDLK_LEFT);
        expect(a, 85);
        key(a, SDLK_RETURN);
        expect(a, 75);
        key(a, SDLK_l);
        expect(a, 105);
        key(a, SDLK_x);
        key(a, SDLK_y);
        fprintf(stderr, "selected %s %s\n", a->sub, a->audio);
        assert(prop(a, "aid") == 2 && prop(a, "sid") == 2);
        key(a, SDLK_TAB);
        key(a, SDLK_e);
        for (int i = 0; i < 5; i++)
            action(a, SDLK_DOWN, false);
        key(a, SDLK_RETURN);
        key(a, SDLK_TAB);
        assert(fabs(a->delay - .1) < .001);
        key(a, SDLK_e);
        assert(a->index == 0);
        key(a, SDLK_q);
        key(a, SDLK_e);
        assert(a->index == 0);
        a->confirm = 0;
        key(a, SDLK_e);
        assert(a->index == 0);
        key(a, SDLK_e);
        wait_load(a);
        assert(a->index == 1);
        key(a, SDLK_RETURN);
        key(a, SDLK_2);
        expect(a, 60);
        key(a, SDLK_q);
        key(a, SDLK_q);
        wait_load(a);
        assert(a->index == 0);
        expect(a, 105);
        assert(prop(a, "aid") == 2 && prop(a, "sid") == 2);
        double delay = 0;
        assert(!mpv_get_property(a->mp, "sub-delay", MPV_FORMAT_DOUBLE, &delay) && fabs(delay - .1) < .001);
        tap(a, 512, 519);
        save_state(a, false);
        assert(fabs(saved(*a) - 90) < .2);
        action(a, SDLK_RIGHT, false);
        action(a, SDLK_RETURN, false);
        action(a, SDLK_RETURN, false);
        action(a, SDLK_LEFT, false);
        action(a, SDLK_LEFT, false);
        action(a, SDLK_RETURN, false);
        save_state(a, false);
        assert(fabs(saved(*a) - 100) < .2);
        tap(a, 512, 519);
        pump(a, 200);
        expect(a, 90);
        // Force an actual failed write, even when running the tests as root.
        assert(save_state(a, false) && preference(a, true));
        const double good = saved(*a);
        auto record = [&](const char *name) {
            std::ifstream f(fs::path(a->lib.state) / name);
            std::string value;
            assert(std::getline(f, value));
            return value;
        };
        auto prefs = record("preferences"), last = record("last-video");
        struct rlimit old, limit;
        assert(!getrlimit(RLIMIT_FSIZE, &old));
        limit = old;
        limit.rlim_cur = 0;
        auto handler = signal(SIGXFSZ, SIG_IGN);
        assert(!setrlimit(RLIMIT_FSIZE, &limit));
        assert(!save_state(a, true) && !preference(a, true) && !last_file(a));
        assert(!setrlimit(RLIMIT_FSIZE, &old));
        signal(SIGXFSZ, handler);
        assert(a->save_failed && saved(*a) == good);
        assert(record("preferences") == prefs && record("last-video") == last);
        a->save_failed = false;
        tap(a, 380, 519);
        tap(a, 140, 650);
        assert(a->page == BROWSER);
        tap(a, 140, 225);
        assert(fabs(a->lib.item[0].fraction - .35) < .001);
        wait_load(a);
        assert(a->index == 1);
        dispatch(a, Cmd::Hide);
        mpv_command_string(a->mp, "seek 179.7 absolute+exact");
        for (int n = 0; n < 50 && a->index == 1; n++)
            pump(a, 60);
        assert(a->index == 2);
        wait_load(a);
        assert(a->hidden);
        tap(a, 512, 309);
        assert(!a->hidden && !a->paused);
        assert(adjacent(a, 1) < 0);
        key(a, SDLK_q);
        key(a, SDLK_e);
        key(a, SDLK_q);
        assert(a->index == 2);
        Library reopened = {};
        strcpy(reopened.state, a->lib.state);
        assert(scan(&reopened, argv[1]) == 2);
        load(a, 3);
        wait_load(a);
        assert(a->music && a->duration >= 29);
        key(a, SDLK_SPACE);
        assert(a->paused);
        key(a, SDLK_2);
        expect(a, 10);
        key(a, SDLK_1);
        expect(a, 0);
        assert(std::ssize(a->lines) == 2);
        a->pos = 5;
        sync_lyrics(a);
        assert(a->line == 1);
        a->pos = 2;
        sync_lyrics(a);
        assert(a->line == 0);
        key(a, SDLK_x);
        assert(a->show_lyrics);
        key(a, SDLK_y);
        key(a, SDLK_RETURN);
        assert(a->flow);
    }
    universal_tests(argv[1]);
    SDL_Quit();
    puts("PASS: controls, chapters, tracks, resume, browser, EOF, music");
}
