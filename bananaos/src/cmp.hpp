#pragma once
#include <stdint.h>
#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>
#include <memory>
#include <limits.h>
#include <mpv/client.h>
#include <mpv/render.h>
#include <SDL.h>
#include <SDL_ttf.h>
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>

enum class Media { All, Music, Video };
struct Entry {
    std::string name;
    bool music{};
    double fraction = -1;
    bool duplicate{};
    double saved_seconds{};
};
struct Library {
    std::vector<Entry> item;
    std::vector<int> albums;
    int count() const { return static_cast<int>(item.size()); }
    int album_count() const { return static_cast<int>(albums.size()); }
    char dir[PATH_MAX]{}, state[PATH_MAX]{};
};
enum Page { HOME, REMOTE, BROWSER, ARTISTS, ALBUMS, SONGS, SETTINGS, SUBS, AUDIO, CHAPTERS, CONFIRM, EXIT };
enum class Kind { File, Folder, Artist, Album, Track, Chapter };
struct Row {
    std::string text, hint;
    int id{};
    Kind kind = Kind::File;
    double time{};
};
struct View {
    Page page = HOME;
    SDL_Point focus{-1, -1};
    int cursor{}, first{}, row{}, tab{}, preview{};
    std::string path;
    std::vector<Row> rows;
};
enum class Cmd {
    Back,
    SelectRow,
    Settings,
    Library,
    Albums,
    Artists,
    LastVideo,
    LastMusic,
    Play,
    Minus,
    Plus,
    Prev,
    Next,
    Skip,
    RewindIntro,
    Undo,
    Sound,
    Subtitle,
    Chapters,
    Lyrics,
    Lock,
    Stay,
    Hide,
    Seek,
    Decrease,
    Increase,
    Playback,
    Style,
    PlayAlbum,
    AlbumLeft,
    AlbumRight,
    Rescan,
    Quit,
    Accept,
    Volume,
    Now
};
struct Hit {
    SDL_Rect rect;
    Cmd cmd;
    int arg;
};
struct Chapter {
    std::string title;
    double time;
};

struct Lyric {
    double at;
    std::string text;
};
struct App : View {
    App() = default;
    App(const App &) = delete;
    App &operator=(const App &) = delete;
    ~App();
    Library lib;
    mpv_handle *mp{};
    mpv_render_context *render{};
    std::vector<View> history;
    std::vector<Chapter> chapters;
    std::string video_root, music_root, extra_video, extra_music;
    int recent[2]{-1, -1};
    int generation{}, load_id{}, index = -1, pending{}, album_index{}, flow_target{};
    double undo_pos = -1;
    uint64_t undo_until{};
    bool initial_home = true;
    bool pause_on_load{}, hint_seen = false;
    int preferred_audio{}, preferred_sub{};
    double flow_from{}, flow_pos{};
    uint64_t slide{};
    bool flow{}, show_lyrics{};
    std::vector<Lyric> lines;
    int line = -1;
    bool loaded{}, quit{}, dirty{}, paused{}, autoplay{}, stay{}, hidden{}, music{}, locked{};
    double seek_target = -1;
    bool save_failed{};
    double pos{}, duration{}, speed{}, delay{}, scale{}, outline{}, shadow{}, subpos{}, volume{};
    bool box{};
    uint64_t confirm{}, activity{}, notice_until{};
    char notice[256]{}, title[512]{}, artist[256]{}, album[256]{}, sub[96]{}, audio[96]{};
};
#define NOW SDL_GetTicks64()
#define LIMIT(v, l, h) fmax((l), fmin((h), (v)))
int scan(Library *, const char *, Media = Media::All);
const char *browser_label(const Library &, int);
double progress(Library &, int);
int adjacent(App *, int);
double position(App *);
void jump_to(App *, double);
bool write_record(App *, const char *, const char *, ...) __attribute__((format(printf, 3, 4)));
bool save_state(App *, bool);
void restore_state(App *);
int open_player(App *);
void load(App *, int);
void handle_events(App *);
void action(App *, SDL_Keycode, bool);
void tap(App *, int, int);
void message(App *, const char *);
void draw_controls(App *, SDL_Renderer *);
class Covers;
void draw_music(App *, SDL_Renderer *, SDL_Texture *, Covers &);
void release_fonts(void);
void apply_settings(App *);
bool preference(App *, bool);

void read_lyrics(App *);
bool sync_lyrics(App *);
bool same_folder(const char *, const char *);
int queue_start(App *);
void flow_move(App *, int);
bool last_file(App *);

void refresh(App *);
void open_page(App *, Page, std::string path = {}, int selected = 0);
void back(App *);
void play_item(App *, int);
void scroll(App *, int);
void swipe_album(App *, int);
void dispatch(App *, Cmd, int arg = 0);
std::vector<Hit> layout(App *, SDL_Renderer *);
void draw_library(App *, SDL_Renderer *, Covers &);
std::string caption(const Entry &);
std::string folder_name(const Entry &);
std::string album_name(App *, int);
std::string artist_name(App *, int);
std::string language(std::string);
std::string clock_text(double);
int page_size(const App *);
int intro_end(const App *);
int setting_count(App *);
std::string setting_name(App *, int);
std::string setting_value(App *, int);
void adjust(App *, int);
void seek(App *, int);
void chapter(App *, int, int);
void track_rows(App *);
void apply_languages(App *);
void read_chapters(App *);

int focused(const App *, const std::vector<Hit> &);
