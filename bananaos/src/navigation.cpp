#include "cmp.hpp"
using std::string;
static bool list(Page p) {
    return p == BROWSER || p == ARTISTS || p == ALBUMS || p == SONGS || p == SUBS || p == AUDIO ||
           p == CHAPTERS;
}
int page_size(const App *a) { return a->page == SONGS ? 5 : a->page == REMOTE ? 4 : 7; }
static int queue_size(App *a) {
    if (!a->music || a->index < 0)
        return 0;
    int n = a->album_index;
    return (n + 1 < a->lib.album_count() ? a->lib.albums[n + 1] : a->lib.count()) - a->lib.albums[n];
}
void scroll(App *a, int d) {
    int n = a->page == REMOTE ? queue_size(a) : int(a->rows.size());
    if (n == 0)
        return;
    int k = page_size(a);
    if (a->page == REMOTE)
        a->first = std::clamp(a->first + d, 0, std::max(0, n - k));
    else {
        a->cursor = std::clamp(a->cursor + d, 0, n - 1);
        a->first = std::clamp(a->first, std::max(0, a->cursor - k + 1), a->cursor);
    }
    a->dirty = true;
}
static void pause(App *a, bool stop) {
    if (!a->mp || a->index < 0)
        return;
    a->pause_on_load = stop;
    a->paused = stop;
    mpv_set_property_string(a->mp, "pause", stop ? "yes" : "no");
}
void back(App *a) {
    a->dirty = true;
    a->notice_until = 0;
    a->pending = 0;
    a->hidden = false;
    if (a->page == HOME) {
        open_page(a, EXIT);
        return;
    }
    if (a->page == REMOTE) {
        if (!a->music) {
            pause(a, true);
            save_state(a, false);
        }
        a->locked = false;
    }
    if (a->page == SETTINGS)
        preference(a, true);
    if (a->history.empty())
        static_cast<View &>(*a) = View{};
    else {
        static_cast<View &>(*a) = std::move(a->history.back());
        a->history.pop_back();
    }
    a->flow = a->page == SONGS;
    if (a->flow)
        a->flow_from = a->flow_pos = a->flow_target = a->preview;
    if (a->page == REMOTE && a->music)
        scroll(a, 0);
}
void play_item(App *a, int i) {
    if (i < 0 || i >= a->lib.count())
        return;
    if (a->page != REMOTE) {
        // A library opened from a player can itself launch a new player.
        // Collapse the old player so Back never loops between the two.
        auto old =
            std::find_if(a->history.begin(), a->history.end(), [](auto &v) { return v.page == REMOTE; });
        if (old != a->history.end())
            a->history.erase(a->history.begin(), old + 1);
    }
    if (a->page != REMOTE)
        a->history.push_back(std::move(static_cast<View &>(*a)));
    if (a->index == i && a->loaded) {
        static_cast<View &>(*a) = View{};
        a->page = REMOTE;
        a->flow = false;
        if (a->music)
            a->first = queue_start(a) - a->lib.albums[a->album_index];
        if (a->duration > 0 && position(a) >= a->duration * .95)
            jump_to(a, 0);
        pause(a, false);
    } else
        load(a, i);
    a->activity = NOW;
    a->dirty = true;
}
static void choose(App *a, int i) {
    if (a->page == REMOTE && a->music) {
        if (i >= 0 && i < queue_size(a))
            play_item(a, a->lib.albums[a->album_index] + i);
        return;
    }
    if (i < 0 || i >= int(a->rows.size()))
        return;
    a->cursor = i;
    auto r = a->rows[i];
    switch (r.kind) {
    case Kind::Folder:
        open_page(a, BROWSER, r.hint);
        break;
    case Kind::Artist:
        open_page(a, ALBUMS, r.text);
        break;
    case Kind::Album:
        open_page(a, SONGS, {}, r.id);
        break;
    case Kind::File:
        play_item(a, r.id);
        break;
    case Kind::Chapter:
        jump_to(a, r.time);
        back(a);
        break;
    case Kind::Track: {
        bool sub = a->page == SUBS;
        if (mpv_set_property_string(a->mp, sub ? "sid" : "aid", r.id ? std::to_string(r.id).c_str() : "no") <
            0) {
            message(a, "Could not select track");
            return;
        }
        if (sub)
            mpv_set_property_string(a->mp, "sub-visibility", "yes");
        back(a);
        message(a, r.text.c_str());
        break;
    }
    }
}
static void next_file(App *a, int dir, bool physical) {
    int i = adjacent(a, dir);
    if (i < 0) {
        a->pending = 0;
        message(a, dir > 0 ? "Last file" : "First file");
        return;
    }
    if (a->music) {
        load(a, i);
        return;
    }
    if (!physical) {
        open_page(a, CONFIRM);
        a->preview = i;
        return;
    }
    if (a->pending == dir && NOW < a->confirm)
        load(a, i);
    else {
        a->pending = dir;
        a->confirm = NOW + 2500;
        message(a,
                dir > 0 ? "Press R1 again for the next episode" : "Press L1 again for the previous episode");
    }
}
static bool is_music(const App *a) {
    return a->page == ALBUMS || a->page == ARTISTS || a->page == SONGS || (a->page == REMOTE && a->music);
}
static void skip(App *a) {
    if (!a->loaded)
        return;
    double pos = position(a);
    if (pos < 0)
        return;
    a->undo_pos = pos;
    a->undo_until = NOW + 5500;
    int n = intro_end(a);
    double dest = n >= 0 ? a->chapters[n].time : pos + 85;
    if (dest >= a->duration) {
        a->undo_until = 0;
        message(a, "Less than 85 seconds left");
        return;
    }
    jump_to(a, dest);
}
void dispatch(App *a, Cmd c, int value) {
    a->activity = NOW;
    a->dirty = true;
    a->notice_until = 0;
    if (c != Cmd::Prev && c != Cmd::Next)
        a->pending = 0;
    switch (c) {
    case Cmd::Back:
        back(a);
        break;
    case Cmd::LastVideo:
    case Cmd::LastMusic:
        play_item(a, a->recent[c == Cmd::LastMusic]);
        break;
    case Cmd::Library:
        if (a->page == REMOTE && !a->music) {
            pause(a, true);
            save_state(a, false);
        }
        open_page(a, BROWSER);
        break;
    case Cmd::Albums:
        open_page(a, ALBUMS);
        break;
    case Cmd::Artists:
        open_page(a, ARTISTS);
        break;
    case Cmd::Rescan: {
        auto prev = a->page;
        save_state(a, false);
        refresh(a);
        if (prev == BROWSER || prev == ALBUMS || prev == ARTISTS)
            open_page(a, prev);
        message(a, "Library refreshed");
        break;
    }
    case Cmd::Settings:
    case Cmd::Volume:
        if (a->page == SETTINGS)
            back(a);
        else if (a->page != EXIT && a->page != CONFIRM)
            open_page(a, SETTINGS, is_music(a) ? "music" : "");
        break;
    case Cmd::Style:
    case Cmd::Playback:
        a->tab = c == Cmd::Playback;
        a->row = 0;
        break;
    case Cmd::Increase:
    case Cmd::Decrease:
        a->row = value;
        adjust(a, c == Cmd::Increase ? 1 : -1);
        break;
    case Cmd::Quit:
        open_page(a, EXIT);
        break;
    case Cmd::Accept:
        if (a->page == EXIT)
            a->quit = true;
        else if (a->page == CONFIRM) {
            int i = a->preview;
            back(a);
            load(a, i);
        }
        break;
    case Cmd::SelectRow:
        choose(a, value);
        break;
    case Cmd::PlayAlbum:
        if (!a->rows.empty())
            choose(a, 0);
        break;
    case Cmd::AlbumLeft:
    case Cmd::AlbumRight:
        swipe_album(a, c == Cmd::AlbumLeft ? -1 : 1);
        break;
    case Cmd::Sound:
    case Cmd::Subtitle:
    case Cmd::Chapters:
        if (a->loaded)
            open_page(a, c == Cmd::Sound ? AUDIO : c == Cmd::Subtitle ? SUBS : CHAPTERS);
        break;
    case Cmd::Now:
        if (a->index >= 0)
            play_item(a, a->index);
        break;
    case Cmd::Play:
        if (a->index < 0) {
            message(a, "Choose a video or track first");
            break;
        }
        if (!a->music && a->page != REMOTE && a->page != SUBS && a->page != AUDIO && a->page != CHAPTERS &&
            (a->page != SETTINGS || a->history.empty() || a->history.back().page == HOME)) {
            play_item(a, a->index);
            break;
        }
        if (a->duration > 0 && position(a) >= a->duration - .3) {
            jump_to(a, 0);
            pause(a, false);
        } else
            pause(a, !a->paused);
        break;
    case Cmd::Minus:
    case Cmd::Plus:
        seek(a, c == Cmd::Minus ? -10 : 10);
        break;
    case Cmd::Next:
    case Cmd::Prev:
        next_file(a, c == Cmd::Next ? 1 : -1, false);
        break;
    case Cmd::Skip:
        skip(a);
        break;
    case Cmd::RewindIntro:
        seek(a, -85);
        break;
    case Cmd::Undo:
        if (NOW < a->undo_until)
            jump_to(a, a->undo_pos);
        a->undo_until = 0;
        break;
    case Cmd::Lyrics:
        if (!a->lines.empty())
            a->show_lyrics = !a->show_lyrics;
        else
            message(a, "No LRC lyrics for this track");
        break;
    case Cmd::Lock:
        a->locked = !a->locked;
        message(a, a->locked ? "Controls locked · Tap Unlock" : "Controls unlocked");
        break;
    case Cmd::Stay:
        a->stay = !a->stay;
        message(a, a->stay ? "Bottom screen will stay on" : "Screen off after 10s · Tap to wake");
        break;
    case Cmd::Hide:
        a->focus = {-1, -1};
        a->hidden = true;
        break;
    case Cmd::Seek:
        jump_to(a, LIMIT((value - 72) / 880., 0, 1) * a->duration);
        break;
    }
}
// Focus uses the same rectangles as touch. The centre stays stable when
// "Skip intro" becomes "Undo", or when playback changes the queue.
static SDL_Point centre(const Hit &hit) {
    auto r = hit.rect;
    return {r.x + r.w / 2, r.y + r.h / 2};
}
int focused(const App *a, const std::vector<Hit> &hits) {
    if (hits.empty())
        return -1;
    if (a->page == HOME)
        return (a->cursor + 1) % 7; // Refresh is drawn first.
    if (a->page == EXIT || a->page == CONFIRM)
        return a->cursor;
    for (int i = 0; i < int(hits.size()); ++i) {
        auto &h = hits[i];
        if (a->focus.x >= 0 && SDL_PointInRect(&a->focus, &h.rect))
            return i;
    }
    for (int i = 0; i < int(hits.size()); ++i) {
        auto &h = hits[i];
        if (a->page == REMOTE && h.cmd == Cmd::Play)
            return i;
        if (a->page == SETTINGS && h.cmd == Cmd::Increase && h.arg == a->row)
            return i;
        if (list(a->page) && (a->rows.empty() ? h.cmd == Cmd::Rescan && h.rect.y > 100
                                              : h.cmd == Cmd::SelectRow && h.arg == a->cursor))
            return i;
    }
    return 0;
}
static void navigate(App *a, bool vertical, int d, bool activate) {
    auto hits = layout(a, nullptr);
    int index = focused(a, hits);
    if (index < 0 || index >= int(hits.size()))
        return;
    auto &from = hits[index];
    if (activate) {
        dispatch(a, from.cmd, from.arg);
        return;
    }
    if (vertical && from.cmd == Cmd::SelectRow) {
        int next = from.arg + d;
        if (list(a->page) && next >= 0 && next < int(a->rows.size())) {
            scroll(a, d);
            return;
        }
        if (a->page == REMOTE && next >= 0 && next < queue_size(a) &&
            (next < a->first || next >= a->first + page_size(a))) {
            scroll(a, d);
            return;
        }
    }
    auto pos = centre(from);
    int best = INT_MAX, dest = -1;
    for (int i = 0; i < int(hits.size()); ++i) {
        auto &hit = hits[i];
        // Timeline dragging remains a touch gesture. The +/- buttons seek.
        if (hit.cmd == Cmd::Seek)
            continue;
        if (hit.cmd == Cmd::Prev && adjacent(a, -1) < 0)
            continue;
        if (hit.cmd == Cmd::Next && adjacent(a, 1) < 0)
            continue;
        auto q = centre(hit);
        int dx = q.x - pos.x, dy = q.y - pos.y;
        if (vertical ? dy * d <= 0 : dy != 0 || dx * d <= 0)
            continue;
        int score = abs(dy) * 1024 + abs(dx);
        if (score < best) {
            best = score;
            dest = i;
        }
    }
    if (dest < 0)
        return;
    auto &to = hits[dest];
    a->focus = centre(to);
    if (a->page == HOME)
        a->cursor = (dest + 6) % 7;
    else if (a->page == EXIT || a->page == CONFIRM)
        a->cursor = dest;
    else if (list(a->page) && to.cmd == Cmd::SelectRow) {
        a->cursor = to.arg;
        a->focus = {-1, -1};
    } else if (to.cmd == Cmd::Increase || to.cmd == Cmd::Decrease)
        a->row = to.arg;
}
void action(App *a, SDL_Keycode key, bool repeat) {
    if (key == SDLK_ESCAPE) {
        a->quit = true;
        return;
    }
    if (a->locked)
        return;
    if (repeat && key != SDLK_UP && key != SDLK_DOWN && key != SDLK_LEFT && key != SDLK_RIGHT)
        return;
    a->dirty = true;
    a->activity = NOW;
    if (a->hidden) {
        a->hidden = false;
        a->focus = {-1, -1};
        if (key != SDLK_SPACE)
            return;
    }
    int d = key == SDLK_UP || key == SDLK_LEFT || key == SDLK_q || key == SDLK_1 ? -1 : 1;
    bool vertical = key == SDLK_UP || key == SDLK_DOWN, horizontal = key == SDLK_LEFT || key == SDLK_RIGHT;
    bool shoulder = key == SDLK_q || key == SDLK_e, trigger = key == SDLK_1 || key == SDLK_2;
    bool ok = key == SDLK_RETURN;
    if (key == SDLK_b) {
        back(a);
        return;
    }
    if (vertical || horizontal || ok) {
        a->pending = 0;
        navigate(a, vertical, d, ok);
        return;
    }
    if (a->page == EXIT || a->page == CONFIRM)
        return;
    if (key == SDLK_TAB) {
        dispatch(a, Cmd::Settings);
        return;
    }
    if (key == SDLK_SPACE) {
        dispatch(a, Cmd::Play);
        return;
    }
    if (a->page == HOME) {
        if (key == SDLK_x)
            dispatch(a, Cmd::Rescan);
        return;
    }
    if (a->page == SETTINGS) {
        if (shoulder && a->path != "music") {
            a->focus = {-1, -1};
            dispatch(a, a->tab ? Cmd::Style : Cmd::Playback);
        }
        return;
    }
    if (list(a->page)) {
        if (trigger) {
            a->focus = {-1, -1};
            scroll(a, d * page_size(a));
        }
        if (a->page == SONGS && shoulder) {
            a->focus = {-1, -1};
            swipe_album(a, d);
        }
        if (key == SDLK_x && a->page == ALBUMS)
            dispatch(a, Cmd::Artists);
        else if (key == SDLK_x && a->page == SONGS)
            dispatch(a, Cmd::PlayAlbum);
        else if (key == SDLK_y && a->music && a->page == SONGS)
            dispatch(a, Cmd::Now);
        return;
    }
    if (!shoulder)
        a->pending = 0;
    if (shoulder)
        next_file(a, d, true);
    else if (trigger) {
        if (a->music || a->chapters.empty())
            seek(a, d * (a->music ? 10 : 60));
        else
            chapter(a, d, int(a->chapters.size()));
    } else if (key == SDLK_x) {
        if (a->music)
            dispatch(a, Cmd::Lyrics);
        else {
            mpv_command_string(a->mp, "cycle sub");
            mpv_set_property_string(a->mp, "sub-visibility", "yes");
        }
    } else if (key == SDLK_y) {
        if (a->music)
            dispatch(a, Cmd::Albums);
        else
            mpv_command_string(a->mp, "cycle audio");
    } else if (key == SDLK_F1)
        dispatch(a, Cmd::Subtitle);
    else if (key == SDLK_F2)
        dispatch(a, Cmd::Sound);
    else if (key == SDLK_F3 && !a->music)
        dispatch(a, Cmd::Chapters);
    else if (key == SDLK_F4)
        dispatch(a, a->music ? Cmd::Albums : Cmd::Library);
    else if (key == SDLK_j || key == SDLK_l)
        seek(a, key == SDLK_j ? -30 : 30);
    else if (key == SDLK_i || key == SDLK_k)
        seek(a, key == SDLK_i ? 300 : -300);
    else if (key == SDLK_v && !a->music)
        mpv_command_string(a->mp, "cycle sub-visibility");
    else if (key == SDLK_s) {
        a->speed = a->speed == 1 ? 1.25 : a->speed == 1.25 ? 1.5 : 1;
        apply_settings(a);
    }
}
void tap(App *a, int x, int y) {
    a->dirty = true;
    a->activity = NOW;
    if (a->hidden) {
        a->hidden = false;
        return;
    }
    a->focus = {-1, -1};
    SDL_Point pt{x, y};
    for (auto &hit : layout(a, nullptr)) {
        if (SDL_PointInRect(&pt, &hit.rect)) {
            dispatch(a, hit.cmd, hit.cmd == Cmd::Seek ? x : hit.arg);
            return;
        }
    }
}
