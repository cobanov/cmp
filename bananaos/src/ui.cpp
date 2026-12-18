#include "covers.hpp"
#include "cmp.hpp"
#include <time.h>

enum {
    WHITE = 0xffffff,
    GRAY = 0xb2b7c1,
    DARK = 0x2c2c2e,
    BLUE = 0x0a84ff,
    ICE = 0x63b6ff,
    FOCUS = 0x102944,
    PANEL = 0x1c1c1e
};
static SDL_Renderer *r;

static void flow(App *, Covers &);

static TTF_Font *fonts[64];
static void color(int c) { SDL_SetRenderDrawColor(r, c >> 16, c >> 8, c, 255); }
static void box(int x, int y, int w, int h, int radius, int c) {
    if (!r)
        return;
    color(c);
    SDL_Rect center{x, y + radius, w, h - 2 * radius};
    SDL_RenderFillRect(r, &center);
    for (int i = 0; i < radius; i++) {
        double d = radius - i - .5;
        int dx = radius - (int)round(sqrt(radius * radius - d * d));
        SDL_RenderDrawLine(r, x + dx, y + i, x + w - 1 - dx, y + i);
        SDL_RenderDrawLine(r, x + dx, y + h - i - 1, x + w - 1 - dx, y + h - i - 1);
    }
}
static void circle(int x, int y, int size, int c) { box(x - size, y - size, 2 * size, 2 * size, size, c); }
static void triangle(int x, int y, int h, int d, int c) {
    if (!r)
        return;
    color(c);
    for (int i = -h; i <= h; i++)
        SDL_RenderDrawLine(r, x - d * h, y + i, x + d * (h - 2 * abs(i)), y + i);
}
// Renderer-specific text textures. Time counters expire without evicting frequently drawn labels.
typedef struct {
    SDL_Renderer *owner;
    SDL_Texture *tex;
    int px, c, w, h;
    unsigned long age;
    std::string text;
} Label;
static Label labels[160];
static unsigned long clock_id;
static void label(const char *s, int x, int y, int px, int c, int width, bool center) {
    if (!r || !s || !*s)
        return;
    Label *slot = labels;
    for (size_t i = 0; i < 160; i++) {
        Label *it = labels + i;
        if (it->owner == r && it->px == px && it->c == c && it->text == s) {
            slot = it;
            goto draw;
        }
        if (it->age < slot->age)
            slot = it;
    }
    {
        if (!fonts[px])
            fonts[px] = TTF_OpenFont("assets/Inter-Regular.ttf", px);
        if (!fonts[px])
            return;
        SDL_Color rgb{Uint8(c >> 16), Uint8(c >> 8), Uint8(c), 255};
        SDL_Surface *surf = TTF_RenderUTF8_Blended(fonts[px], s, rgb);
        if (!surf)
            return;
        SDL_Texture *tex = SDL_CreateTextureFromSurface(r, surf);
        int sw = surf->w, sh = surf->h;
        SDL_FreeSurface(surf);
        if (!tex)
            return;
        SDL_DestroyTexture(slot->tex);
        *slot = Label{r, tex, px, c, sw, sh, 0, s};
    }
draw:
    slot->age = ++clock_id;
    int w = slot->w < width ? slot->w : width;
    SDL_Rect dst = {x - (center ? w / 2 : 0), y - slot->h / 2, w, slot->h};
    SDL_Rect src{0, 0, w, slot->h};
    SDL_RenderCopy(r, slot->tex, &src, &dst);
}
void release_fonts(void) {
    for (auto &f : fonts) {
        if (f)
            TTF_CloseFont(f);
        f = nullptr;
    }
    for (auto &l : labels)
        l = Label{};
}
void draw_music(App *a, SDL_Renderer *renderer, SDL_Texture *art, Covers &covers) {
    r = renderer;
    color(0);
    SDL_RenderClear(r);
    if (a->flow) {
        flow(a, covers);
        return;
    }
    label("Now playing", 44, 48, 36, WHITE, 550, false);
    box(44, 100, 540, 540, 24, PANEL);
    label("CMP", 314, 370, 58, GRAY, 120, true);
    SDL_Texture *cover_img = covers.get(a->lib, a->album_index);
    if (cover_img)
        art = cover_img;
    if (std::ssize(a->lines) && a->show_lyrics) {
        box(44, 100, 540, 540, 0, 0);
        for (int n = -3; n <= 3; n++) {
            int i = a->line + n;
            if (i < 0 || i >= std::ssize(a->lines))
                continue;
            label(a->lines[i].text.c_str(), 314, 370 + 62 * n, n ? 21 : 25, n ? GRAY : WHITE, 530, true);
        }
    } else {
        if (art) {
            SDL_Rect dst{44, 100, 540, 540};
            SDL_RenderCopy(r, art, nullptr, &dst);
        }
        if (a->line >= 0)
            label(a->lines[a->line].text.c_str(), 512, 708, 27, WHITE, 940, true);
    }
    if (std::ssize(a->lines))
        label(a->show_lyrics ? "X   Artwork" : "X   Lyrics", 628, 617, 21, GRAY, 328, false);
    label(a->album, 628, 128, 24, GRAY, 360, false);
    label(a->title, 628, 186, 36, WHITE, 360, false);
    label(a->artist, 628, 246, 25, GRAY, 360, false);
    label(a->paused ? "Paused" : "Playing", 628, 570, 23, GRAY, 340, false);
}

static SDL_Vertex vertex(float x, float y, int shade, float u, float v) {
    auto c = Uint8(shade);
    return SDL_Vertex{{x, y}, {c, c, c, 255}, {u, v}};
}
static void card(SDL_Texture *tex, double p) {
    double d = fabs(p), t = fmin(1, d);
    double cx = 512 + copysign(d <= 1 ? 255 * t : 255 + (d - 1) * 70, p);
    double half = 200 - 135 * t, x = cx - half, z = cx + half;
    double left = 200 - (p > 0 ? 76 : 16) * t, right = 200 - (p > 0 ? 16 : 76) * t;
    int g = tex ? (int)(255 - 102 * t) : 45;
    SDL_Vertex v[] = {vertex(x, 244 - left, g, 0, 0),          vertex(z, 244 - right, g, 1, 0),
                      vertex(x, 244 + left, g, 0, 1),          vertex(z, 244 + right, g, 1, 1),
                      vertex(x, 247 + left, g / 5, 0, 1),      vertex(z, 247 + right, g / 5, 1, 1),
                      vertex(x, 247 + left * 1.52, 0, 0, .74), vertex(z, 247 + right * 1.52, 0, 1, .74)};
    int idx[] = {0, 1, 2, 1, 3, 2, 4, 5, 6, 5, 7, 6};
    SDL_RenderGeometry(r, tex, v, 8, idx, 12);
    if (!tex && d < .6)
        label("CMP", (int)cx, 244, 60, GRAY, 140, true);
}
static std::string quantity(int count, const char *noun) {
    return std::to_string(count) + " " + noun + (count == 1 ? "" : "s");
}
static void flow(App *a, Covers &covers) {
    double t = LIMIT((NOW - a->slide) / 220.0, 0, 1);
    double p = a->flow_pos = a->flow_target + (a->flow_from - a->flow_target) * pow(1 - t, 3);
    int mid = (int)round(p);
    // Schedule from the centre out, then paint from back to front.
    covers.get(a->lib, a->flow_target);
    SDL_Texture *visible[11]{};
    visible[5] = covers.get(a->lib, mid);
    for (int j = 1; j <= 5; ++j) {
        if (mid - j >= 0)
            visible[5 - j] = covers.get(a->lib, mid - j);
        if (mid + j < a->lib.album_count())
            visible[5 + j] = covers.get(a->lib, mid + j);
    }
    for (int j = 5; j >= 0; j--) {
        if (j && mid + j < a->lib.album_count())
            card(visible[5 + j], mid + j - p);
        if (mid - j >= 0)
            card(visible[5 - j], mid - j - p);
    }
    int i = a->flow_target;
    int count = (i + 1 < a->lib.album_count() ? a->lib.albums[i + 1] : a->lib.count()) - a->lib.albums[i];
    auto info = artist_name(a, i) + "   ·   " + quantity(count, "track");
    label(album_name(a, i).c_str(), 512, 573, 36, WHITE, 920, true);
    label(info.c_str(), 512, 624, 25, GRAY, 918, true);
    std::string playing = a->music && a->index >= 0
                              ? std::string(a->paused ? "Paused   ·   " : "Playing   ·   ") + a->title
                              : "Preview   ·   Select a track to play";
    label(playing.c_str(), 512, 707, 24, ICE, 936, true);
}
using std::string;
static void text(string s, int x, int y, int size, int c, int width, bool mid = false) {
    label(s.c_str(), x, y, size, c, width, mid);
}
static int videos(const App *a) { return a->lib.albums.empty() ? a->lib.count() : a->lib.albums.front(); }
static void equalizer(int x, int y, int radius) {
    for (int k = 0; k < 5; ++k) {
        int h = radius * (k == 2 ? 10 : k % 2 ? 7 : 4) / 10, w = radius / 5;
        box(x + (k - 2) * radius / 3 - w / 2, y - h, w, h * 2, w / 2, k < 3 ? BLUE : ICE);
    }
}
void draw_library(App *a, SDL_Renderer *renderer, Covers &covers) {
    r = renderer;
    color(0);
    SDL_RenderClear(r);
    if (a->page == SONGS && !a->rows.empty()) {
        flow(a, covers);
        return;
    }
    if ((a->page == ALBUMS || a->page == ARTISTS) && !a->rows.empty()) {
        int n = a->rows[a->cursor].id;
        auto art = covers.get(a->lib, n);
        box(288, 55, 448, 448, 28, PANEL);
        if (art) {
            SDL_Rect dst{288, 55, 448, 448};
            SDL_RenderCopy(r, art, nullptr, &dst);
        } else
            covers.draw_brand(512, 280, 220);
        text(album_name(a, n), 512, 565, 40, WHITE, 940, true);
        text(artist_name(a, n), 512, 623, 28, GRAY, 940, true);
        if (a->music && a->index >= 0)
            text(string(a->paused ? "Paused" : "Playing") + "   ·   " + a->title, 512, 708, 24, ICE, 940,
                 true);
        return;
    }
    if (a->page == BROWSER && !a->rows.empty()) {
        auto &selected = a->rows[a->cursor];
        text("VIDEOS", 62, 70, 26, ICE, 800);
        circle(512, 276, 90, FOCUS);
        triangle(525, 276, 36, 1, ICE);
        text(selected.text, 512, 457, 40, WHITE, 936, true);
        text(selected.kind == Kind::Folder ? "Folder" : folder_name(a->lib.item[selected.id]), 512, 522, 27,
             GRAY, 940, true);
        if (selected.kind == Kind::File) {
            auto f = progress(a->lib, selected.id);
            if (f > 0) {
                box(242, 605, 540, 8, 4, DARK);
                box(242, 605, int(540 * std::min(f, 1.)), 8, 0, BLUE);
                text(f >= .95 ? "Watched" : "Resume   ·   " + std::to_string(int(f * 100)) + "%", 512, 667,
                     25, ICE, 740, true);
            }
        }
        return;
    }
    // Home uses the same mark as the Apps tile.
    time_t now = time(nullptr);
    char clock[24];
    strftime(clock, sizeof clock, "%H:%M", localtime(&now));
    text(clock, 52, 54, 26, GRAY, 250);
    int percent = -1;
    SDL_GetPowerInfo(nullptr, &percent);
    if (percent >= 0)
        text(std::to_string(percent) + "%", 920, 54, 25, GRAY, 95, true);
    for (int i = -23; i <= 23; ++i) {
        if (abs(i) < 8)
            continue;
        int amp = int(8 + 70 * (1 - abs(i) / 25.) * (1 + cos(i * 1.31)));
        box(508 + 19 * i, 269 - amp, 8, amp * 2, 4, FOCUS);
    }
    covers.draw_brand(512, 269, 240);
    covers.draw_brand(512, 455, 174, true);
    text(quantity(videos(a), "video") + "     ·     " + quantity(a->lib.album_count(), "album") +
             "     ·     " + quantity(a->lib.count() - videos(a), "track"),
         512, 533, 28, GRAY, 960, true);
    if (a->index >= 0 && a->music) {
        text(string(a->paused ? "Paused" : "Playing") + "   ·   " + a->title, 512, 680, 26, ICE, 908, true);
    } else {
        bool intro = a->page == HOME && a->initial_home;
        text("A   Select       B   Back       Select   Settings", 512, intro ? 647 : 680, 24, GRAY, 908, true);
        if (intro)
            text("github.com/cobanov/cmp", 512, 727, 17, 0x777b83, 908, true);
    }
}

// The same layout pass emits both the painted controls and their touch targets.
struct Panel {
    App *a;
    std::vector<Hit> hits;
    void target(SDL_Rect rect, Cmd cmd, int arg = 0) { hits.push_back({rect, cmd, arg}); }
    void button(SDL_Rect b, Cmd cmd, string name, bool focus = false, int arg = 0, int px = 25) {
        target(b, cmd, arg);
        box(b.x, b.y, b.w, b.h, 16, focus ? BLUE : DARK);
        if (focus)
            box(b.x + 3, b.y + 3, b.w - 6, b.h - 6, 13, FOCUS);
        text(name, b.x + b.w / 2, b.y + b.h / 2, px, WHITE, b.w - 16, true);
    }
    void header(string title) {
        button({32, 18, 148, 66}, Cmd::Back, "‹  Back");
        text(title, 202, 50, 32, WHITE, 756);
    }
    void hint(string s) { text(s, 512, 732, 23, GRAY, 986, true); }
    void mark(int y, int h, bool selected) {
        if (selected) {
            box(34, y, 956, h, 14, FOCUS);
            box(34, y + 12, 6, h - 24, 3, BLUE);
        } else
            box(46, y + h - 1, 932, 1, 0, PANEL);
    }
    void home() {
        text("Continue", 44, 51, 37, WHITE, 680);
        button({804, 18, 178, 66}, Cmd::Rescan, "Refresh", a->cursor == 6);
        for (int i = 0; i < 2; i++) {
            int y = 104 + 128 * i, k = a->recent[i];
            bool has = k >= 0;
            Cmd c = has ? (i ? Cmd::LastMusic : Cmd::LastVideo) : (i ? Cmd::Albums : Cmd::Library);
            target({36, y, 952, 114}, c);
            box(36, y, 952, 114, 19, a->cursor == i ? FOCUS : PANEL);
            if (a->cursor == i)
                box(36, y + 22, 6, 70, 3, BLUE);
            circle(103, y + 57, 33, a->cursor == i ? BLUE : DARK);
            if (i) {
                circle(103, y + 57, 29, PANEL);
                equalizer(103, y + 57, 19);
            } else
                triangle(108, y + 57, 13, 1, WHITE);
            string title = has ? caption(a->lib.item[k]) : i ? "Choose an album" : "Choose a video";
            string detail = has ? folder_name(a->lib.item[k]) : i ? "Music library" : "Video library";
            if (has && k == a->index && i)
                title = a->title;
            text(title, 162, y + 38, 29, WHITE, 623);

            double f = has ? progress(a->lib, k) : 0;
            if (k == a->index && a->duration > 0)
                f = a->pos / a->duration;
            if (has && f > 0 && f < .95) {
                double at = k == a->index ? a->pos : a->lib.item[k].saved_seconds;
                detail = clock_text(at) + "   ·   " + detail;
            }
            text(detail, 162, y + 78, 23, GRAY, 630);
            if (f > 0 && f < .95) {
                box(808, y + 74, 139, 6, 3, DARK);
                box(808, y + 74, int(139 * f), 6, 0, BLUE);
            }
            text(!has                          ? "Open"
                 : f >= .95                    ? "Restart"
                 : k == a->index && !a->paused ? "Playing"
                                               : "Resume",
                 879, y + 44, 24, ICE, 160, true);
        }
        text("Library", 44, 406, 32, WHITE, 800);
        for (int i = 0; i < 2; ++i) {
            int x = 36 + i * 484;
            bool focus = a->cursor == i + 2;
            target({x, 450, 468, 134}, i ? Cmd::Albums : Cmd::Library);
            box(x, 450, 468, 134, 22, focus ? FOCUS : PANEL);
            if (focus)
                box(x, 477, 6, 80, 3, BLUE);
            if (i)
                equalizer(x + 64, 517, 29);
            else {
                circle(x + 64, 517, 29, BLUE);
                triangle(x + 68, 517, 12, 1, WHITE);
            }
            text(i ? "Music" : "Videos", x + 122, 495, 32, WHITE, 320);
            text(i ? quantity(a->lib.album_count(), "album") : quantity(videos(a), "video"), x + 122, 540, 25,
                 GRAY, 324);
        }
        button({36, 612, 468, 78}, Cmd::Settings, "Settings", a->cursor == 4);
        button({520, 612, 468, 78}, Cmd::Quit, "Exit", a->cursor == 5);
        hint("A   Select       X   Refresh       Select   Settings       B   Exit");
    }
    void transport(int cy, bool music) {
        int sz = music ? 61 : 81;
        for (int d : {-1, 1}) {
            int x = 512 + d * (music ? 195 : 312);
            int c = adjacent(a, d) < 0 ? 0x65656b : WHITE;
            target({x - 55, cy - 53, 110, 106}, d < 0 ? Cmd::Prev : Cmd::Next);
            triangle(x, cy, 16, d, c);
            box(x + 16 * d - 3, cy - 18, 6, 36, 2, c);
            if (!music) {
                x = 512 + d * 174;
                target({x - 58, cy - 58, 116, 116}, d < 0 ? Cmd::Minus : Cmd::Plus);
                circle(x, cy, 55, WHITE);
                circle(x, cy, 51, 0);
                text(d < 0 ? "−10" : "+10", x, cy, 27, WHITE, 98, true);
            }
        }
        target({512 - sz, cy - sz, 2 * sz, 2 * sz}, Cmd::Play);
        circle(512, cy, sz, WHITE);
        if (a->paused)
            triangle(519, cy, sz / 3, 1, PANEL);
        else
            for (int d : {-1, 1})
                box(512 + d * sz / 5 - sz / 10, cy - sz / 3, sz / 5, 2 * sz / 3, 3, PANEL);
    }
    void bar(int y) {
        int w = a->duration > 0 ? int(880 * LIMIT(a->pos / a->duration, 0, 1)) : 0;
        box(72, y - 4, 880, 8, 4, 0x44444a);
        if (w)
            box(72, y - 4, w, 8, 0, BLUE);
        circle(72 + w, y, 13, WHITE);
        target({57, y - 27, 910, 54}, Cmd::Seek);
        text(clock_text(a->pos), 72, y + 38, 23, GRAY, 178);
        text(clock_text(a->duration), 900, y + 38, 23, GRAY, 146, true);
    }
    void remote() {
        button({28, 18, 141, 64}, Cmd::Back, "‹  Back");
        button({182, 18, 192, 64}, Cmd::Volume, "Volume  " + std::to_string(int(a->volume)) + "%", false, 0,
               23);
        button({387, 18, 166, 64}, Cmd::Lock, a->locked ? "Unlock" : "Lock", a->locked, 0, 23);
        button({566, 18, 243, 64}, Cmd::Stay, a->stay ? "Always on" : "Auto off  ·  10s", a->stay, 0, 23);
        button({822, 18, 174, 64}, Cmd::Hide, "Screen off", false, 0, 23);
        if (a->music) {
            transport(161, true);
            bar(258);
            int n = a->album_index, first = a->lib.albums[n];
            int end = n + 1 < a->lib.album_count() ? a->lib.albums[n + 1] : a->lib.count();
            text("Queue     " + std::to_string(a->index - first + 1) + " / " + std::to_string(end - first),
                 512, 297, 24, GRAY, 400, true);
            for (int j = 0; j < 4; ++j) {
                int i = first + a->first + j, y = 320 + j * 72;
                if (i >= end)
                    break;
                mark(y, 70, i == a->index);
                target({34, y, 956, 70}, Cmd::SelectRow, i - first);
                if (i == a->index)
                    triangle(80, y + 35, 10, 1, ICE);
                else
                    text(std::to_string(i - first + 1), 80, y + 35, 24, GRAY, 63, true);
                text(i == a->index ? a->title : caption(a->lib.item[i]), 128, y + 35, 27, WHITE, 827);
            }
            button({34, 624, 308, 76}, Cmd::Albums, "Albums");
            button({358, 624, 308, 76}, Cmd::Lyrics, a->show_lyrics ? "Artwork" : "Lyrics");
            button({682, 624, 308, 76}, Cmd::Settings, "Settings");
            hint("D-pad   Move     A   Select     Start   Play / pause     X   Lyrics     Y   Albums");
            return;
        }
        text(folder_name(a->lib.item[a->index]), 48, 122, 24, GRAY, 534);
        text("Right stick   ‹  Subtitles    Audio  ›", 750, 122, 22, GRAY, 495, true);
        text(caption(a->lib.item[a->index]), 48, 168, 35, WHITE, 934);
        transport(309, false);
        bool undo = NOW < a->undo_until;
        int intro = intro_end(a);
        button({212, 407, 304, 65}, undo ? Cmd::Undo : Cmd::Skip,
               undo         ? "Undo"
               : intro >= 0 ? "Skip intro   " + clock_text(a->chapters[intro].time)
                            : "+85s",
               undo, 0, 23);
        if (!a->chapters.empty())
            button({532, 407, 280, 65}, Cmd::Chapters, "Chapters", false, 0, 23);
        else
            button({532, 407, 280, 65}, Cmd::RewindIntro, "−85s", false, 0, 23);
        bar(519);
        for (int j = 0; j < 4; ++j) {
            int x = 34 + 242 * j;
            Cmd c[] = {Cmd::Library, Cmd::Subtitle, Cmd::Sound, Cmd::Settings};
            button({x, 600, 230, 100}, c[j], j == 0 ? "Videos" : j == 3 ? "Settings" : "");
            if (j == 1 || j == 2) {
                text(j == 1 ? "Subtitles" : "Audio", x + 115, 628, 23, GRAY, 214, true);
                text(language(j == 1 ? a->sub : a->audio), x + 115, 668, 26, WHITE, 214, true);
            }
        }
        hint("D-pad   Move     A   Select     Start   Play / pause     X   Subs     Y   Audio");
    }
    void settings() {
        header("Settings");
        bool music = a->path == "music";
        button({34, 106, music ? 956 : 470, 66}, Cmd::Playback, music ? "Music" : "Playback", a->tab);
        if (!music)
            button({520, 106, 470, 66}, Cmd::Style, "Subtitle style", !a->tab);
        for (int j = 0; j < setting_count(a); ++j) {
            int y = 192 + 84 * j;
            mark(y, 80, a->row == j);
            text(setting_name(a, j), 59, y + 40, 27, WHITE, 476);
            if (!a->tab && j == 5 && (!a->loaded || a->music)) {
                text("During video", 755, y + 40, 24, GRAY, 360, true);
                continue;
            }
            button({554, y + 8, 80, 64}, Cmd::Decrease, "−", false, j, 32);
            text(setting_value(a, j), 758, y + 40, 26, ICE, 237, true);
            button({881, y + 8, 80, 64}, Cmd::Increase, "+", false, j, 32);
        }
        hint(music ? "D-pad   Move       A   Adjust       B   Back"
                   : "L1 / R1   Tab       D-pad   Move       A   Select       B   Back");
    }
    void library() {
        string title;
        switch (a->page) {
        case ARTISTS:
            title = "Artists";
            break;
        case ALBUMS:
            title = a->path.empty() ? "Albums" : a->path;
            break;
        case SONGS:
            title = album_name(a, a->preview);
            break;
        case AUDIO:
            title = "Audio";
            break;
        case SUBS:
            title = "Subtitles";
            break;
        case CHAPTERS:
            title = "Chapters";
            break;
        default:
            title = a->path == a->video_root ? "Videos" : std::filesystem::path(a->path).filename().string();
        }
        int n = int(a->rows.size()), k = page_size(a), start = a->first;
        button({32, 18, 148, 66}, Cmd::Back, "‹  Back");
        text(title, 204, 52, 31, WHITE, 502);
        if (a->page == ALBUMS && a->path.empty())
            button({755, 18, 235, 66}, Cmd::Artists, "Artists");
        else if (a->page == SONGS) {
            button({795, 18, 90, 66}, Cmd::AlbumLeft, "‹", false, 0, 36);
            button({900, 18, 90, 66}, Cmd::AlbumRight, "›", false, 0, 36);
        } else if (a->page == BROWSER)
            button({800, 18, 190, 66}, Cmd::Rescan, "Refresh");
        if (!n) {
            bool empty = a->page == BROWSER || a->page == ALBUMS || a->page == ARTISTS;
            text(empty ? "No media yet" : "No tracks found", 512, 295, 36, WHITE, 940, true);
            if (empty) {
                text(a->page == BROWSER ? a->video_root : a->music_root, 512, 364, 26, GRAY, 946, true);
                button({339, 436, 346, 80}, Cmd::Rescan, "Rescan", true);
            }
            hint("B   Back");
            return;
        }
        bool songs = a->page == SONGS;
        if (songs) {
            button({34, 103, 465, 72}, Cmd::PlayAlbum, "Play album");
            if (a->music)
                button({520, 103, 470, 72}, Cmd::Now, "Now playing");
            else
                text(quantity(n, "track"), 753, 140, 26, GRAY, 420, true);
        }
        for (int j = 0; j < k && j + start < n; ++j) {
            int i = j + start, y = songs ? 194 + 91 * j : 104 + 80 * j, h = songs ? 87 : 77;
            auto &row = a->rows[i];
            bool dir = row.kind == Kind::Folder || row.kind == Kind::Artist || row.kind == Kind::Album;
            bool playing = row.kind == Kind::File && row.id == a->index;
            mark(y, h, a->focus.x < 0 && i == a->cursor);
            target({34, y, 956, h}, Cmd::SelectRow, i);
            if (playing)
                triangle(79, y + h / 2, 10, 1, ICE);
            else if (dir)
                text("›", 78, y + h / 2, 36, ICE, 50, true);
            else if ((row.kind == Kind::Track || row.kind == Kind::Chapter) && i == a->preview)
                text("✓", 78, y + h / 2, 29, ICE, 62, true);
            else
                text(std::to_string(i + 1), 80, y + h / 2, 22, GRAY, 74, true);
            text(row.text, 129, y + h / 2, 27, WHITE, row.kind == Kind::Album ? 510 : 803);
            if (row.kind == Kind::Album)
                text(row.hint, 649, y + h / 2, 23, GRAY, 310);
            if (row.kind == Kind::File && a->page == BROWSER) {
                double f = playing && a->duration > 0 ? a->pos / a->duration : progress(a->lib, row.id);
                if (f >= .95)
                    text("✓", 941, y + h / 2, 27, ICE, 55, true);
                else if (f > 0) {
                    box(129, y + h - 9, 180, 5, 0, DARK);
                    box(129, y + h - 9, int(180 * f), 5, 0, BLUE);
                }
            }
        }
        if (n > k) {
            int h = std::max(26, 495 * k / n);
            box(1003, (songs ? 194 : 104) + (495 - h) * start / (n - k), 6, h, 3, BLUE);
        }
        text(std::to_string(start + 1) + " – " + std::to_string(std::min(start + k, n)) + "  /  " +
                 std::to_string(n),
             512, 680, 22, GRAY, 600, true);
        hint(songs               ? "A   Select       L1 / R1   Album       X   Play album       B   Back"
             : a->page == ALBUMS ? "A   Select       X   Artists       B   Back"
                                 : "A   Select       L2 / R2   Page       B   Back");
    }
    void confirm() {
        bool quit = a->page == EXIT;
        text(quit ? "Exit CMP?" : "Switch episodes?", 512, 266, 41, WHITE, 960, true);
        text(quit ? "Your progress will be saved." : caption(a->lib.item[a->preview]), 512, 351, 28, GRAY,
             918, true);
        button({106, 452, 391, 92}, Cmd::Back, "Cancel", !a->cursor);
        button({527, 452, 391, 92}, Cmd::Accept, quit ? "Exit" : "Play episode", a->cursor);
        hint("Left / Right   Move       A   Confirm       B   Cancel");
    }
};
static void focus_ring(const Hit &h) {
    auto b = h.rect;
    bool round = h.cmd == Cmd::Play || h.cmd == Cmd::Plus || h.cmd == Cmd::Minus;
    int radius = round ? b.h / 2 : 16;
    color(ICE);
    // Draw an outline outside each target without painting over its contents.
    constexpr int width = 6;
    for (int y = -width; y < b.h + width; ++y) {
        double dy = std::max(0., radius - std::min(y + .5, b.h - y - .5));
        auto inset = [&](int r) {
            return radius - int(std::round(std::sqrt(std::max(0., r * r - dy * dy))));
        };
        int x = inset(radius + width);
        if (y < 0 || y >= b.h)
            SDL_RenderDrawLine(r, b.x + x, b.y + y, b.x + b.w - 1 - x, b.y + y);
        else {
            int end = inset(radius);
            SDL_RenderDrawLine(r, b.x + x, b.y + y, b.x + end - 1, b.y + y);
            SDL_RenderDrawLine(r, b.x + b.w - end, b.y + y, b.x + b.w - 1 - x, b.y + y);
        }
    }
}
std::vector<Hit> layout(App *a, SDL_Renderer *renderer) {
    r = renderer;
    Panel view{a, {}};
    if (r) {
        color(0);
        SDL_RenderClear(r);
    }
    if (!a->hidden) {
        switch (a->page) {
        case HOME:
            view.home();
            break;
        case REMOTE:
            if (a->index >= 0)
                view.remote();
            break;
        case SETTINGS:
            view.settings();
            break;
        case EXIT:
        case CONFIRM:
            view.confirm();
            break;
        default:
            view.library();
        }
    }
    if (r && !a->hidden && !a->locked) {
        int i = focused(a, view.hits);
        if (i >= 0 && i < int(view.hits.size())) {
            auto &h = view.hits[i];
            if (a->page != HOME && a->page != CONFIRM && a->page != EXIT &&
                (a->page == REMOTE || h.cmd != Cmd::SelectRow)) {
                focus_ring(h);
            }
        }
    }
    if (a->save_failed || NOW < a->notice_until) {
        box(0, 705, 1024, 63, 0, 0);
        text(a->save_failed ? "Could not save. Check your SD card." : a->notice, 512, 734, 24,
             a->save_failed ? 0xff675c : ICE, 972, true);
    }
    return view.hits;
}
void draw_controls(App *a, SDL_Renderer *renderer) { layout(a, renderer); }
