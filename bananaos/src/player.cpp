#include "cmp.hpp"
App::~App() {
    if (mp)
        mpv_set_wakeup_callback(mp, nullptr, nullptr);
    if (render) {
        mpv_render_context_set_update_callback(render, nullptr, nullptr);
        mpv_render_context_free(render);
    }
    if (mp)
        mpv_terminate_destroy(mp);
}
static void wake(void *unused) {
    (void)unused;
    SDL_Event e{};
    e.type = SDL_USEREVENT;
    SDL_PushEvent(&e);
}
void message(App *a, const char *s) {
    snprintf(a->notice, sizeof a->notice, "%s", s);
    a->notice_until = NOW + 2500;
    a->dirty = true;
}
static void read_text(App *a, const char *key, char *dst, size_t size, const char *fallback) {
    char *v = mpv_get_property_string(a->mp, key);
    snprintf(dst, size, "%s", v && *v ? v : fallback);
    mpv_free(v);
}
static void tracks(App *a) {
    read_text(a, "current-tracks/sub/lang", a->sub, sizeof a->sub, "");
    if (!*a->sub)
        read_text(a, "sid", a->sub, sizeof a->sub, "Off");
    read_text(a, "current-tracks/audio/lang", a->audio, sizeof a->audio, "");
    if (!*a->audio)
        read_text(a, "aid", a->audio, sizeof a->audio, "Off");
    int visible = 1;
    if (mpv_get_property(a->mp, "sub-visibility", MPV_FORMAT_FLAG, &visible) >= 0 && !visible)
        strcpy(a->sub, "Off");
    a->dirty = true;
}
static void number(App *a, const char *key, double v) { mpv_set_property(a->mp, key, MPV_FORMAT_DOUBLE, &v); }
bool preference(App *a, bool write) {
    char path[PATH_MAX + 32];
    snprintf(path, sizeof path, "%s/preferences", a->lib.state);
    if (write)
        return write_record(a, path, "%g %g %g %g %d %d %g %d %d %d %d %d\n", a->scale, a->outline, a->shadow,
                            a->subpos, a->box, a->autoplay, a->volume, a->stay, a->preferred_audio,
                            a->preferred_sub, a->show_lyrics, a->hint_seen);
    FILE *f = fopen(path, "r");
    if (!f)
        return false;
    double s, o, h, p, v;
    int b, t, k;
    if (fscanf(f, "%lf%lf%lf%lf%d%d%lf%d", &s, &o, &h, &p, &b, &t, &v, &k) == 8) {
        a->scale = LIMIT(s, .5, 2.5);
        a->outline = LIMIT(o, 0, 6);
        a->shadow = LIMIT(h, 0, 4);
        a->subpos = LIMIT(p, 50, 100);
        a->box = b;
        a->autoplay = t;
        a->volume = LIMIT(v, 0, 100);
        a->stay = k;
        int audio, sub, lyrics, hide;
        if (fscanf(f, "%d%d%d%d", &audio, &sub, &lyrics, &hide) == 4) {
            a->preferred_audio = std::clamp(audio, 0, 3);
            a->preferred_sub = std::clamp(sub, 0, 4);
            a->show_lyrics = lyrics;
            a->hint_seen = hide;
        }
    }
    fclose(f);
    return true;
}
void apply_settings(App *a) {
    number(a, "sub-scale", a->scale);
    number(a, "sub-outline-size", a->outline);
    number(a, "sub-shadow-offset", a->shadow);
    number(a, "sub-pos", a->subpos);
    number(a, "volume", a->volume);
    number(a, "speed", a->speed);
    mpv_set_property_string(a->mp, "sub-border-style", a->box ? "background-box" : "outline-and-shadow");
    mpv_set_property_string(a->mp, "sub-back-color", a->box ? "#99000000" : "#00000000");
}
int open_player(App *a) {
    a->scale = a->speed = 1;
    a->subpos = 100;
    a->outline = 2;
    a->volume = 80;
    a->autoplay = true;
    a->preferred_audio = 1;
    a->preferred_sub = 1;
    preference(a, false);
    mpv_handle *m = a->mp = mpv_create();
    if (!m)
        return -1;
    const char *opts[][2] = {{"config", "no"},
                             {"load-scripts", "no"},
                             {"vo", "libmpv"},
                             {"idle", "yes"},
                             {"keep-open", "yes"},
                             {"osc", "no"},
                             {"input-default-bindings", "no"},
                             {"sub-auto", "fuzzy"},
                             {"sub-ass-override", "strip"},
                             {"audio-display", "embedded-first"},
                             {"osd-level", "1"},
                             {"sub-font", "Inter"},
                             {"sub-fonts-dir", "assets"},
                             {"osd-fonts-dir", "assets"},
                             {"osd-font", "Inter"},
                             {"osd-font-size", "26"},
                             {"resume-playback", "no"},
                             {"audio-file-auto", "no"},
                             {nullptr, nullptr}};
    for (int i = 0; opts[i][0]; i++)
        if (mpv_set_option_string(m, opts[i][0], opts[i][1]) < 0)
            fprintf(stderr, "mpv option unavailable: %s\n", opts[i][0]);
    if (getenv("CMP_AO"))
        mpv_set_option_string(m, "ao", getenv("CMP_AO"));
    if (mpv_initialize(m) < 0)
        return -1;
    mpv_render_param rp[] = {{MPV_RENDER_PARAM_API_TYPE, (void *)MPV_RENDER_API_TYPE_SW}, {}};
    if (mpv_render_context_create(&a->render, m, rp) < 0)
        return -1;
    mpv_set_wakeup_callback(m, wake, nullptr);
    mpv_render_context_set_update_callback(a->render, wake, nullptr);
    const char *names[] = {"pause", "sid", "aid", "eof-reached", "duration", "metadata", "sub-visibility"};
    for (int i = 0; i < 7; i++)
        mpv_observe_property(m, i + 1, names[i], MPV_FORMAT_NONE);
    apply_settings(a);
    return 0;
}
void load(App *a, int i) {
    if (i < 0 || i >= a->lib.count())
        return;
    save_state(a, false);
    a->loaded = false;
    a->paused = false;
    a->load_id++;
    a->undo_until = 0;
    a->pause_on_load = false;
    a->chapters.clear();
    a->index = i;
    a->pending = 0;
    *static_cast<View *>(a) = View{};
    a->initial_home = false;
    a->page = REMOTE;
    a->music = a->lib.item[i].music;
    if (a->music)
        a->locked = false;
    a->duration = a->pos = 0;
    a->seek_target = -1;
    a->hidden = false;
    a->activity = NOW;
    a->notice_until = 0;
    a->dirty = true;
    a->flow = false;
    if (!a->stay && !a->hint_seen) {
        message(a, "Bottom screen turns off after 10s. Tap to wake.");
        a->notice_until = NOW + 4500;
        a->hint_seen = true;
    }
    if (a->music) {
        for (int n = 0; n < a->lib.album_count() && a->lib.albums[n] <= i; n++)
            a->album_index = n;
        a->first = queue_start(a) - a->lib.albums[a->album_index];
        a->flow_target = a->album_index;
        a->flow_from = a->flow_pos = a->album_index;
    }
    read_lyrics(a);
    a->album[0] = a->artist[0] = 0;
    snprintf(a->title, sizeof a->title, "%s", strrchr(a->lib.item[i].name.c_str(), '/') + 1);
    char *ext = strrchr(a->title, '.');
    if (ext)
        *ext = 0;
    const char *cmd[] = {"loadfile", a->lib.item[i].name.c_str(), "replace", nullptr};
    if (mpv_command(a->mp, cmd) < 0)
        message(a, "Cannot open file");
    mpv_set_property_string(a->mp, "pause", "no");
}
static void metadata(App *a) {
    if (a->music) {
        read_text(a, "metadata/by-key/artist", a->artist, sizeof a->artist, "");
        read_text(a, "metadata/by-key/album", a->album, sizeof a->album, "");
        char song[512];
        read_text(a, "metadata/by-key/title", song, sizeof song, "");
        if (*song)
            strcpy(a->title, song);
    }
    tracks(a);
}
void handle_events(App *a) {
    mpv_event *e;
    while ((e = mpv_wait_event(a->mp, 0))->event_id != MPV_EVENT_NONE) {
        if (e->event_id == MPV_EVENT_SHUTDOWN)
            a->quit = true;
        if (e->event_id == MPV_EVENT_END_FILE) {
            auto *end = static_cast<mpv_event_end_file *>(e->data);
            if (end->reason == MPV_END_FILE_REASON_ERROR) {
                a->loaded = false;
                a->locked = false;
                if (a->page == REMOTE)
                    back(a);
                message(a, mpv_error_string(end->error));
            }
        }
        if (e->event_id == MPV_EVENT_FILE_LOADED) {
            char *s = mpv_get_property_string(a->mp, "path");
            bool match = a->index >= 0 && a->index < a->lib.count() && s &&
                         !strcmp(s, a->lib.item[a->index].name.c_str());
            mpv_free(s);
            if (!match)
                continue;
            a->loaded = true;
            if (a->pause_on_load)
                mpv_set_property_string(a->mp, "pause", "yes");
            a->recent[a->music] = a->index;
            last_file(a);
            read_chapters(a);
            apply_languages(a);
            mpv_get_property(a->mp, "duration", MPV_FORMAT_DOUBLE, &a->duration);
            restore_state(a);
            metadata(a);
        }
        if (e->event_id == MPV_EVENT_PLAYBACK_RESTART && a->seek_target >= 0) {
            int seeking = 1;
            mpv_get_property(a->mp, "seeking", MPV_FORMAT_FLAG, &seeking);
            if (!seeking)
                a->seek_target = -1;
        }
        if (e->event_id != MPV_EVENT_PROPERTY_CHANGE)
            continue;
        int flag = 0;
        switch (e->reply_userdata) {
        case 1:
            mpv_get_property(a->mp, "pause", MPV_FORMAT_FLAG, &flag);
            a->paused = flag;
            a->dirty = true;
            break;
        case 2:
        case 3:
        case 7:
            tracks(a);
            break;
        case 4:
            mpv_get_property(a->mp, "eof-reached", MPV_FORMAT_FLAG, &flag);
            if (flag && a->loaded) {
                save_state(a, true);
                int i = adjacent(a, 1);
                if (i >= 0 && a->autoplay) {
                    a->loaded = false;
                    bool browsing = a->music && a->page != REMOTE;
                    if (!browsing)
                        while (!a->history.empty() && a->page != REMOTE)
                            back(a);
                    View view = std::move(static_cast<View &>(*a));
                    int preview = a->flow_target;
                    bool hidden = a->hidden;
                    load(a, i);
                    a->hidden = hidden;
                    if (browsing) {
                        static_cast<View &>(*a) = std::move(view);
                        a->flow = a->page == SONGS;
                        a->flow_target = preview;
                        a->flow_from = a->flow_pos = preview;
                    }
                }
            }
            break;
        case 5:
            mpv_get_property(a->mp, "duration", MPV_FORMAT_DOUBLE, &a->duration);
            break;
        case 6:
            metadata(a);
            break;
        }
    }
}
double position(App *a) {
    if (a->seek_target >= 0)
        return a->seek_target;
    double pos;
    if (mpv_get_property(a->mp, "time-pos", MPV_FORMAT_DOUBLE, &pos) < 0 || !isfinite(pos))
        return -1;
    return std::max(0., pos);
}

void jump_to(App *a, double target) {
    if (!a->loaded || a->duration <= 0)
        return;
    target = LIMIT(target, 0, a->duration);
    char s[48];
    snprintf(s, sizeof s, "%.6f", target);
    const char *cmd[]{"seek", s, "absolute+exact", nullptr};
    // Wait for command acceptance only. Decoding finishes on PLAYBACK_RESTART.
    if (mpv_command(a->mp, cmd) >= 0)
        a->pos = a->seek_target = target;
}

void seek(App *a, int seconds) {
    double pos = position(a);
    if (pos >= 0)
        jump_to(a, pos + seconds);
}
void chapter(App *a, int direction, int count) {
    double pos = position(a);
    if (pos < 0)
        return;
    double previous = 0;
    for (int i = 0; i < count; ++i) {
        char key[64];
        snprintf(key, sizeof key, "chapter-list/%d/time", i);
        double start;
        if (mpv_get_property(a->mp, key, MPV_FORMAT_DOUBLE, &start) < 0)
            return;
        if (direction > 0 && start > pos + .01) {
            jump_to(a, start);
            return;
        }
        if (start >= pos - 5 && direction < 0)
            break;
        previous = start;
    }
    if (direction < 0)
        jump_to(a, previous);
}
using std::string;
static string prop(App *a, const string &key) {
    char *p = mpv_get_property_string(a->mp, key.c_str());
    string s = p ? p : "";
    mpv_free(p);
    return s;
}
string language(string s) {
    if (s == "tur" || s == "tr")
        return "Turkish";
    if (s == "jpn" || s == "ja")
        return "Japanese";
    if (s == "eng" || s == "en")
        return "English";
    if (s == "kor" || s == "ko")
        return "Korean";
    if (s == "deu" || s == "ger" || s == "de")
        return "German";
    if (s == "fra" || s == "fre" || s == "fr")
        return "French";
    if (s == "spa" || s == "es")
        return "Spanish";
    if (s == "chi" || s == "zho" || s == "zh")
        return "Chinese";
    if (s == "no" || s == "Off")
        return "Off";
    return s;
}
static std::vector<Row> choices(App *a, bool sub) {
    std::vector<Row> rows;
    int64_t n = 0;
    mpv_get_property(a->mp, "track-list/count", MPV_FORMAT_INT64, &n);
    for (int i = 0; i < n; ++i) {
        string base = "track-list/" + std::to_string(i) + "/";
        if (prop(a, base + "type") != (sub ? "sub" : "audio"))
            continue;
        auto title = prop(a, base + "title"), lang = prop(a, base + "lang"), id = prop(a, base + "id");
        string name = lang.empty() || lang == "und" ? "Track " + id : language(lang);
        if (!title.empty())
            name += "   ·   " + title;
        name += "    #" + id;
        rows.push_back({name, lang, atoi(id.c_str()), Kind::Track});
    }
    if (sub)
        rows.push_back({"Off", "no", 0, Kind::Track});
    return rows;
}
static const char *audio_lang[] = {"", "jpn", "tur", "eng"};
static const char *sub_lang[] = {"", "tur", "eng", "jpn", "no"};
void apply_languages(App *a) {
    if (a->music)
        return;
    for (bool sub : {false, true}) {
        string pref = sub ? sub_lang[a->preferred_sub] : audio_lang[a->preferred_audio];
        if (pref.empty())
            continue;
        for (auto &r : choices(a, sub))
            if (language(r.hint) == language(pref)) {
                mpv_set_property_string(a->mp, sub ? "sid" : "aid",
                                        r.id ? std::to_string(r.id).c_str() : "no");
                break;
            }
    }
}
void read_chapters(App *a) {
    a->chapters.clear();
    int64_t n = 0;
    mpv_get_property(a->mp, "chapters", MPV_FORMAT_INT64, &n);
    for (int i = 0; i < n; ++i) {
        string base = "chapter-list/" + std::to_string(i) + "/";
        double t;
        if (mpv_get_property(a->mp, (base + "time").c_str(), MPV_FORMAT_DOUBLE, &t) >= 0)
            a->chapters.push_back({prop(a, base + "title"), t});
    }
}
int intro_end(const App *a) {
    for (size_t i = 0; i + 1 < a->chapters.size(); ++i) {
        auto title = a->chapters[i].title;
        std::transform(title.begin(), title.end(), title.begin(),
                       [](unsigned char c) { return std::tolower(c); });
        if ((title.find("opening") != string::npos || title.find("intro") != string::npos || title == "op" ||
             title.starts_with("op ") || title.starts_with("açılış")) &&
            a->pos < a->chapters[i + 1].time)
            return int(i + 1);
    }
    return -1;
}
void track_rows(App *a) {
    if (a->page == CHAPTERS) {
        for (auto &c : a->chapters) {
            if (c.time <= a->pos)
                a->cursor = int(a->rows.size());
            a->rows.push_back(
                {clock_text(c.time) + "    " +
                     (c.title.empty() ? "Chapter " + std::to_string(a->rows.size() + 1) : c.title),
                 {},
                 0,
                 Kind::Chapter,
                 c.time});
        }
    } else {
        bool sub = a->page == SUBS;
        a->rows = choices(a, sub);
        int id = sub && prop(a, "sub-visibility") == "no" ? 0 : atoi(prop(a, sub ? "sid" : "aid").c_str());
        for (int i = 0; i < int(a->rows.size()); ++i)
            if (a->rows[i].id == id)
                a->cursor = i;
    }
    a->preview = a->cursor;
    scroll(a, 0);
}
int setting_count(App *a) { return a->path == "music" ? 5 : 6; }
string setting_name(App *a, int i) {
    static const char *style[] = {"Size", "Background", "Outline", "Shadow", "Vertical position", "Delay"};
    static const char *general[] = {"Volume",        "Speed",           "Autoplay",
                                    "Bottom screen", "Preferred audio", "Preferred subtitles"};
    if (!a->tab)
        return style[i];
    if (a->path == "music" && i == 4)
        return "Lyrics";
    return general[i];
}
string setting_value(App *a, int i) {
    auto fmt = [](const char *f, double x) {
        char b[40];
        snprintf(b, sizeof b, f, x);
        return string(b);
    };
    if (!a->tab) {
        switch (i) {
        case 0:
            return fmt("%.0f%%", 100 * a->scale);
        case 1:
            return a->box ? "Dark" : "Transparent";
        case 2:
            return fmt("%.1f", a->outline);
        case 3:
            return fmt("%.1f", a->shadow);
        case 4:
            return fmt("%.0f%%", a->subpos);
        default:
            return fmt("%+.1f s", a->delay);
        }
    }
    switch (i) {
    case 0:
        return fmt("%.0f%%", a->volume);
    case 1:
        return fmt("%.2fx", a->speed);
    case 2:
        return a->autoplay ? "On" : "Off";
    case 3:
        return a->stay ? "Always on" : "10s";
    case 4:
        if (a->path == "music")
            return a->show_lyrics ? "On" : "Off";
        return a->preferred_audio ? language(audio_lang[a->preferred_audio]) : "Auto";
    default:
        return a->preferred_sub ? language(sub_lang[a->preferred_sub]) : "Auto";
    }
}
void adjust(App *a, int d) {
    if (a->tab) {
        switch (a->row) {
        case 0:
            a->volume = LIMIT(a->volume + 5 * d, 0, 100);
            break;
        case 1:
            a->speed = LIMIT(a->speed + d * .05, .25, 3);
            break;
        case 2:
            a->autoplay = !a->autoplay;
            break;
        case 3:
            a->stay = !a->stay;
            break;
        case 4:
            if (a->path == "music")
                a->show_lyrics = !a->show_lyrics;
            else
                a->preferred_audio = (a->preferred_audio + d + 4) % 4;
            break;
        case 5:
            a->preferred_sub = (a->preferred_sub + d + 5) % 5;
            break;
        }
    } else
        switch (a->row) {
        case 0:
            a->scale = LIMIT(a->scale + .1 * d, .5, 2.5);
            break;
        case 1:
            a->box = !a->box;
            break;
        case 2:
            a->outline = LIMIT(a->outline + .5 * d, 0, 6);
            break;
        case 3:
            a->shadow = LIMIT(a->shadow + d, 0, 4);
            break;
        case 4:
            a->subpos = LIMIT(a->subpos + 2 * d, 50, 100);
            break;
        case 5:
            if (a->loaded) {
                a->delay = LIMIT(a->delay + .1 * d, -30, 30);
                number(a, "sub-delay", a->delay);
            }
            break;
        }
    apply_settings(a);
}
