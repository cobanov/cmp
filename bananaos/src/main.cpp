#include "covers.hpp"
#include <SDL_image.h>
#include "input.hpp"
#include "cmp.hpp"
#include <locale.h>
#include <sys/stat.h>
#include <signal.h>
#include <errno.h>
#include <unistd.h>
static volatile sig_atomic_t interrupted;
static void stop(int n) {
    (void)n;
    interrupted = 1;
}
struct SDLSession {
    ~SDLSession() {
        release_fonts();
        IMG_Quit();
        TTF_Quit();
        SDL_Quit();
    }
};
struct Screen {
    SDL_Window *window;
    SDL_Renderer *r;
    int w, h;
    ~Screen() {
        SDL_DestroyRenderer(r);
        SDL_DestroyWindow(window);
    }
    Screen(const Screen &) = delete;
    Screen &operator=(const Screen &) = delete;
    Screen(SDL_Window *window, SDL_Renderer *r, int w, int h) : window(window), r(r), w(w), h(h) {}
};
static Screen screen(int id, bool device, int w, int h) {
    int pos = SDL_WINDOWPOS_UNDEFINED_DISPLAY(id);
    SDL_Window *window =
        SDL_CreateWindow(id ? "CMP Controls" : "CMP", device ? pos : 60, device ? pos : 50 + id * (h + 36), w,
                         h, device ? SDL_WINDOW_FULLSCREEN_DESKTOP : SDL_WINDOW_SHOWN);
    SDL_Renderer *r = window ? SDL_CreateRenderer(window, -1, 0) : nullptr;
    if (!r) {
        fprintf(stderr, "SDL: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        throw std::runtime_error("Failed to open display");
    }
    SDL_GetRendererOutputSize(r, &w, &h);
    SDL_RenderSetLogicalSize(r, 1024, 768);
    return Screen{window, r, w, h};
}
static void shot(Screen *s, const char *file) {
    std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> p(
        SDL_CreateRGBSurfaceWithFormat(0, s->w, s->h, 32, SDL_PIXELFORMAT_ARGB8888), SDL_FreeSurface);
    if (!p || SDL_RenderReadPixels(s->r, nullptr, p->format->format, p->pixels, p->pitch) ||
        SDL_SaveBMP(p.get(), file))
        throw std::runtime_error(std::string("snapshot ") + file + ": " + SDL_GetError());
}
static int state_dir(Library *l) {
    const char *s = getenv("CMP_STATE");
    char *p = nullptr;
    if (!s)
        s = p = SDL_GetPrefPath("cobanov", "cmp-native");
    int ok = s && *s && strlen(s) < sizeof l->state && (!mkdir(s, 0755) || errno == EEXIST);
    struct stat st{};
    ok = ok && !stat(s, &st) && S_ISDIR(st.st_mode);
    if (ok)
        strcpy(l->state, s);
    else
        fprintf(stderr, "Invalid state directory: %s\n", s ? s : "(unset)");
    SDL_free(p);
    return ok;
}
int main(int argc, char **argv) try {
    bool universal = (argc == 4 || argc == 6) && !strcmp(argv[1], "--library");
    Media filter = Media::All;
    if (argc == 3 && !strcmp(argv[1], "--music"))
        filter = Media::Music;
    else if (argc == 3 && !strcmp(argv[1], "--video"))
        filter = Media::Video;
    else if (!universal && argc != 2) {
        fprintf(stderr,
                "Usage: %s --library VIDEO_DIR MUSIC_DIR [EXTRA_VIDEO_DIR EXTRA_MUSIC_DIR] | "
                "[--music|--video] FILE_OR_FOLDER\n",
                argv[0]);
        return 2;
    }
    setlocale(LC_NUMERIC, "C");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
    SDLSession session;
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) || TTF_Init()) {
        fprintf(stderr, "%s\n", SDL_GetError());
        return 1;
    }
    if (access("assets/Inter-Regular.ttf", R_OK)) {
        fprintf(stderr, "Start in the cmp-native folder.\n");
        return 1;
    }
    App a = {};
    if (!state_dir(&a.lib)) {
        fprintf(stderr, "Cannot open state folder\n");
        return 1;
    }
    int index = -1;
    if (universal) {
        a.video_root = argv[2];
        a.music_root = argv[3];
        if (argc == 6) {
            a.extra_video = argv[4];
            a.extra_music = argv[5];
        }
        refresh(&a);
    } else {
        index = scan(&a.lib, argv[argc - 1], filter);
        if (index < 0) {
            fprintf(stderr, "No playable media in %s\n", argv[argc - 1]);
            return 2;
        }
        a.video_root = a.music_root = a.lib.dir;
    }
    bool device = !strcasecmp(SDL_GetCurrentVideoDriver(), "KMSDRM");
    if (device && SDL_GetNumVideoDisplays() < 2) {
        fprintf(stderr, "CMP needs both panels\n");
        return 1;
    }
    bool capture = getenv("CMP_CAPTURE") != nullptr;
    int width = capture && !getenv("CMP_SMALL") ? 1024 : 640;
    Screen top = screen(0, device, width, width * 3 / 4), bot = screen(1, device, width, width * 3 / 4);
    std::unique_ptr<SDL_GameController, decltype(&SDL_GameControllerClose)> pad(nullptr,
                                                                                SDL_GameControllerClose);
    for (int i = 0; !pad && i < SDL_NumJoysticks(); i++)
        if (SDL_IsGameController(i))
            pad.reset(SDL_GameControllerOpen(i));
    if (device)
        SDL_ShowCursor(SDL_DISABLE);
    IMG_Init(IMG_INIT_PNG | IMG_INIT_JPG);
    Covers covers(top.r);
    Input input(SDL_GetWindowID(bot.window), device);
    BottomScreen power(device);
    if (open_player(&a)) {
        fprintf(stderr, "libmpv initialization failed\n");
        return 1;
    }
    fprintf(stderr, "CMP Universal %s, top %dx%d, bottom %dx%d, %d media files\n",
            SDL_GetCurrentVideoDriver(), top.w, top.h, bot.w, bot.h, a.lib.count());
    signal(SIGTERM, stop);
    signal(SIGINT, stop);
    if (!universal)
        load(&a, index);
    else if (capture) {
        draw_library(&a, top.r, covers);
        shot(&top, "build/brand.bmp");
        draw_controls(&a, bot.r);
        shot(&bot, "build/home.bmp");
        open_page(&a, EXIT);
        back(&a);
        draw_library(&a, top.r, covers);
        shot(&top, "build/return.bmp");
        return 0;
    }
    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> video(nullptr, SDL_DestroyTexture);
    int prev = -1, frames = 0, generation = a.generation;
    uint64_t tick = 0, refresh = 0, save = NOW, begin = NOW;
    bool have_frame = false, captured = false;
    bool presented = false;
    while (!a.quit && !interrupted) {
        SDL_Event ev;
        bool sliding = a.flow && a.flow_pos != a.flow_target;
        if (SDL_WaitEventTimeout(&ev, sliding ? 16 : 50))
            do
                input.process(&a, &ev);
            while (SDL_PollEvent(&ev));
        input.process(&a, nullptr);
        handle_events(&a);
        if (generation != a.generation) {
            covers.clear();
            generation = a.generation;
        }
        if (covers.poll())
            a.dirty = true;
        bool changed = prev != a.load_id;
        if (changed) {
            prev = a.load_id;
            have_frame = false;
            video.reset(SDL_CreateTexture(top.r, SDL_PIXELFORMAT_RGB888, SDL_TEXTUREACCESS_STREAMING,
                                          a.music ? 540 : top.w, a.music ? 540 : top.h));
            if (!video) {
                fprintf(stderr, "%s\n", SDL_GetError());
                return 1;
            }
            SDL_SetRenderDrawColor(top.r, 0, 0, 0, 255);
            SDL_RenderClear(top.r);
            SDL_RenderPresent(top.r);
        }
        bool frame = mpv_render_context_update(a.render) & MPV_RENDER_UPDATE_FRAME;
        if (frame) {
            int wh[] = {a.music ? 540 : top.w, a.music ? 540 : top.h}, pitch;
            void *pixels;
            if (SDL_LockTexture(video.get(), nullptr, &pixels, &pitch) < 0)
                throw std::runtime_error(SDL_GetError());
            size_t stride = pitch;
            char format[] = "bgr0";
            mpv_render_param rp[] = {{MPV_RENDER_PARAM_SW_SIZE, wh},
                                     {MPV_RENDER_PARAM_SW_FORMAT, format},
                                     {MPV_RENDER_PARAM_SW_STRIDE, &stride},
                                     {MPV_RENDER_PARAM_SW_POINTER, pixels},
                                     {}};
            int status = mpv_render_context_render(a.render, rp);
            SDL_UnlockTexture(video.get());
            if (status < 0) {
                fprintf(stderr, "%s\n", mpv_error_string(status));
                return 1;
            }
            have_frame = true;
            frames++;
        }
        uint64_t now = NOW;
        bool snap = capture && a.loaded && now > begin + 1200 && a.duration > 0 &&
                    (a.music ? !covers.busy() : frames >= 2);
        if (now >= tick) {
            tick = now + (!a.lines.empty() ? 100 : 250);
            if (a.loaded) {
                double pos = position(&a);
                if (pos >= 0)
                    a.pos = pos;
            }
            if (((a.page == HOME) || (a.loaded && !a.paused && a.page == REMOTE && !a.hidden)) &&
                now >= refresh) {
                a.dirty = true;
                refresh = now + 1000;
            }
            if (!a.lines.empty() && sync_lyrics(&a))
                a.dirty = true;
            if (a.notice_until && now >= a.notice_until) {
                a.notice_until = 0;
                a.dirty = true;
            }
            if (a.undo_until && now >= a.undo_until) {
                a.undo_until = 0;
                a.dirty = true;
            }
            if (a.loaded && !a.hidden && !a.stay && !a.paused && a.page == REMOTE &&
                now > a.activity + 10000) {
                a.hidden = true;
                a.dirty = true;
            }
            if (now > save + 30000) {
                save_state(&a, false);
                save = now;
            }
        }
        power.sync(a);
        bool library = a.page == HOME || a.page == BROWSER || a.page == ARTISTS || a.page == ALBUMS ||
                       a.page == SONGS || a.page == EXIT || a.index < 0;
        if (frame || snap || sliding || a.dirty) {
            if (library)
                draw_library(&a, top.r, covers);
            else if (a.music)
                draw_music(&a, top.r, have_frame ? video.get() : nullptr, covers);
            else if (have_frame)
                SDL_RenderCopy(top.r, video.get(), nullptr, nullptr);
            if (snap)
                shot(&top, "build/top.bmp");
            SDL_RenderPresent(top.r);
        }
        if (a.dirty || snap) {
            draw_controls(&a, bot.r);
            if (snap)
                shot(&bot, "build/remote.bmp");
            SDL_RenderPresent(bot.r);
            if (!presented) {
                fprintf(stderr, "CMP ready: %s, video history %s, music history %s\n",
                        a.page == HOME ? "home" : "player", a.recent[0] >= 0 ? "yes" : "no",
                        a.recent[1] >= 0 ? "yes" : "no");
                presented = true;
            }
            a.dirty = false;
        }
        if (snap) {
            if (a.music) {
                open_page(&a, SONGS, {}, a.lib.album_count() / 2);
                a.flow_from = a.flow_pos = a.flow_target = a.lib.album_count() / 2;
                // Only automated captures wait for the final artwork.
                for (;;) {
                    draw_music(&a, top.r, video.get(), covers);
                    if (!covers.busy())
                        break;
                    while (!covers.poll()) {
                        if (interrupted || NOW > begin + 15000)
                            throw std::runtime_error("Cover capture timed out");
                        SDL_Delay(5);
                    }
                }
                shot(&top, "build/flow.bmp");
            }
            if (a.music) {
                draw_controls(&a, bot.r);
                shot(&bot, "build/songs.bmp");
                back(&a);
                back(&a);
                draw_library(&a, top.r, covers);
                shot(&top, "build/background.bmp");
                open_page(&a, REMOTE);
            } else {
                open_page(&a, SUBS);
                draw_controls(&a, bot.r);
                shot(&bot, "build/subs.bmp");
                back(&a);
            }
            dispatch(&a, Cmd::Settings);
            draw_controls(&a, bot.r);
            shot(&bot, "build/settings.bmp");
            back(&a);
            open_page(&a, a.music ? ALBUMS : BROWSER);
            draw_controls(&a, bot.r);
            shot(&bot, "build/browser.bmp");
            printf("frames=%d time=%.3f duration=%.3f audio=%s sub=%s\n", frames, a.pos, a.duration, a.audio,
                   a.sub);
            captured = true;
            break;
        }
        if (capture && now > begin + 10000) {
            break;
        }
    }
    save_state(&a, false);
    preference(&a, true);
    a.hidden = false;
    power.sync(a);
    if (a.save_failed && !capture) {
        draw_controls(&a, bot.r);
        SDL_RenderPresent(bot.r);
        SDL_Delay(1500);
    }
    return (capture && !captured) || a.save_failed;
} catch (const std::exception &e) {
    fprintf(stderr, "CMP: %s\n", e.what());
    return 1;
}
