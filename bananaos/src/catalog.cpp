#include "cmp.hpp"
#include <fstream>
#include <map>
#include <set>
#include <cctype>

namespace fs = std::filesystem;
using std::string;

string clock_text(double t) {
    char b[40];
    int n = int(std::max(0., t));
    if (n >= 3600)
        snprintf(b, sizeof b, "%d:%02d:%02d", n / 3600, n / 60 % 60, n % 60);
    else
        snprintf(b, sizeof b, "%d:%02d", n / 60, n % 60);
    return b;
}
string folder_name(const Entry &e) { return fs::path(e.name).parent_path().filename().string(); }
string caption(const Entry &e) {
    auto name = fs::path(e.name).stem().string();
    std::replace(name.begin(), name.end(), '_', ' ');
    size_t first = name.find(" - ");
    if (first != string::npos) {
        size_t end = name.find(" - ", first + 3);
        if (end != string::npos && end > first + 3 && name.find_first_not_of("0123456789", first + 3) == end)
            return name.substr(first + 3, end - first - 3) + "   " + name.substr(end + 3);
    }
    return name;
}
string album_name(App *a, int n) {
    auto title = folder_name(a->lib.item[a->lib.albums[n]]);
    auto sep = title.find(" - ");
    return sep == string::npos ? title : title.substr(sep + 3);
}
string artist_name(App *a, int n) {
    auto dir = fs::path(a->lib.item[a->lib.albums[n]].name).parent_path();
    auto name = dir.filename().string();
    auto sep = name.find(" - ");
    if (sep != string::npos)
        return name.substr(0, sep);
    if (dir == a->music_root || dir.parent_path() == a->music_root || dir == a->extra_music ||
        dir.parent_path() == a->extra_music)
        return "Other albums";
    return dir.parent_path().filename().string();
}
static int history_index(Library &l, bool music) {
    std::ifstream file(fs::path(l.state) / (music ? "last-music" : "last-video"));
    string name;
    if (std::getline(file, name))
        for (int i = 0; i < l.count(); ++i)
            if (l.item[i].name == name && l.item[i].music == music)
                return i;
    return -1;
}
// Keep the media paths unchanged so the existing per-file hashes still resolve.
void refresh(App *a) {
    Library next;
    strcpy(next.state, a->lib.state);
    for (bool music : {false, true}) {
        auto &primary = music ? a->music_root : a->video_root;
        auto &extra = music ? a->extra_music : a->extra_video;
        auto append = [&](string &root) {
            std::error_code ec;
            if (root.empty() || !fs::is_directory(root, ec))
                return 0;
            Library part;
            strcpy(part.state, next.state);
            scan(&part, root.c_str(), music ? Media::Music : Media::Video);
            if (*part.dir)
                root = part.dir;
            if (!music && &root == &primary)
                strcpy(next.dir, part.dir);
            for (int start : part.albums)
                next.albums.push_back(next.count() + start);
            for (auto &e : part.item)
                next.item.push_back(std::move(e));
            return part.count();
        };
        int main_count = append(primary);
        std::error_code ec;
        int extra_count = extra.empty() || fs::equivalent(primary, extra, ec) ? 0 : append(extra);
        fprintf(stderr, "CMP %s primary %d extra %d\n", music ? "music" : "video", main_count, extra_count);
    }
    int playing = -1;
    if (a->index >= 0) {
        for (int i = 0; i < next.count(); ++i)
            if (next.item[i].name == a->lib.item[a->index].name)
                playing = i;
        if (playing < 0) {
            save_state(a, false);
            if (a->mp)
                mpv_command_string(a->mp, "stop");
            a->loaded = false;
            a->music = false;
            a->lines.clear();
            a->load_id++;
        }
    }
    a->lib = std::move(next);
    a->index = playing;
    ++a->generation;
    for (bool music : {false, true})
        a->recent[music] = history_index(a->lib, music);
    if (playing >= 0 && a->music)
        a->album_index = int(std::upper_bound(a->lib.albums.begin(), a->lib.albums.end(), playing) -
                             a->lib.albums.begin()) -
                         1;
    a->history.clear();
    static_cast<View &>(*a) = View{};
    a->flow = false;
    a->hidden = false;
    a->dirty = true;
    a->cursor = a->recent[0] >= 0 ? 0 : a->recent[1] >= 0 ? 1 : 2;
}
static void videos(App *a) {
    if (a->path.empty())
        a->path = a->video_root;
    std::set<string> seen;
    auto list = [&](string prefix, bool extra) {
        if (!prefix.ends_with('/'))
            prefix += '/';
        for (int i = 0; i < a->lib.count(); ++i) {
            auto &e = a->lib.item[i];
            if (e.music)
                break;
            if (!e.name.starts_with(prefix))
                continue;
            auto end = e.name.find('/', prefix.size());
            string part = e.name.substr(prefix.size(), end - prefix.size());
            string suffix = extra ? "  ·  roms" : "";
            if (end == string::npos)
                a->rows.push_back({caption(e) + suffix, {}, i});
            else if (seen.insert(prefix + part).second)
                a->rows.push_back({part + suffix, prefix + part, i, Kind::Folder});
        }
    };
    list(a->path, false);
    if (a->path == a->video_root && !a->extra_video.empty() && a->extra_video != a->video_root)
        list(a->extra_video, true);
}
static void albums(App *a) {
    std::set<string> seen;
    for (int n = 0; n < a->lib.album_count(); ++n) {
        string artist = artist_name(a, n);
        if (a->page == ARTISTS) {
            if (seen.insert(artist).second)
                a->rows.push_back({artist, {}, n, Kind::Artist});
        } else if (a->path.empty() || a->path == artist)
            a->rows.push_back({album_name(a, n), artist, n, Kind::Album});
    }
}
void swipe_album(App *a, int delta) {
    if (a->lib.album_count() == 0)
        return;
    if (delta)
        flow_move(a, delta);
    a->preview = a->flow_target;
    a->cursor = a->first = 0;
    a->rows.clear();
    int n = a->preview;
    int start = a->lib.albums[n], end = n + 1 < a->lib.album_count() ? a->lib.albums[n + 1] : a->lib.count();
    for (int i = start; i < end; ++i)
        a->rows.push_back({caption(a->lib.item[i]), {}, i});
    a->dirty = true;
}
void open_page(App *a, Page page, string path, int selected) {
    a->initial_home = false;
    a->history.push_back(std::move(static_cast<View &>(*a)));
    static_cast<View &>(*a) = View{};
    a->page = page;
    a->path = std::move(path);
    a->flow = page == SONGS;
    a->dirty = true;
    a->hidden = false;
    a->pending = 0;
    a->notice_until = 0;
    if (page == BROWSER)
        videos(a);
    if (page == ARTISTS || page == ALBUMS)
        albums(a);
    if (page == SONGS && a->lib.album_count()) {
        a->flow_target = std::clamp(selected, 0, a->lib.album_count() - 1);
        a->flow_from = a->flow_pos = a->flow_target;
        swipe_album(a, 0);
        if (a->music && a->flow_target == a->album_index)
            scroll(a, a->index - a->lib.albums[a->album_index]);
    }
    if (page == SUBS || page == AUDIO || page == CHAPTERS)
        track_rows(a);
    if (page == SETTINGS)
        a->tab = 1;
}
