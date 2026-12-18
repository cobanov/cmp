#include "cmp.hpp"
#include <fstream>
#include <unordered_map>
#include <cstdarg>
#include <unistd.h>
#include <cctype>
#include <inttypes.h>
namespace fs = std::filesystem;

// Compare runs of digits by length first. No integer overflow on recording IDs.
static int natural(std::string_view a, std::string_view b) {
    auto x = a, y = b;
    auto number = [](std::string_view &text) {
        const auto end = std::min(text.find_first_not_of("0123456789"), text.size());
        auto digits = text.substr(0, end);
        text.remove_prefix(end);
        return digits.substr(std::min(digits.find_first_not_of('0'), digits.size()));
    };
    while (!x.empty() && !y.empty()) {
        unsigned char l = x.front(), r = y.front();
        if (std::isdigit(l) && std::isdigit(r)) {
            auto m = number(x), n = number(y);
            if (m.size() != n.size())
                return m.size() < n.size() ? -1 : 1;
            if (int q = m.compare(n))
                return q;
        } else {
            if (int q = std::tolower(l) - std::tolower(r))
                return q;
            x.remove_prefix(1);
            y.remove_prefix(1);
        }
    }
    return !x.empty() ? 1 : !y.empty() ? -1 : a.compare(b);
}
bool same_folder(const char *a, const char *b) {
    size_t len = strrchr(a, '/') - a;
    return (size_t)(strrchr(b, '/') - b) == len && !strncmp(a, b, len);
}
static bool before(const Entry &a, const Entry &b) {
    if (a.music != b.music)
        return !a.music;
    auto x = std::string_view(a.name), y = std::string_view(b.name);
    auto dx = x.substr(0, x.rfind('/')), dy = y.substr(0, y.rfind('/'));
    if (dx != dy)
        return natural(dx, dy) < 0;
    return natural(x.substr(dx.size()), y.substr(dy.size())) < 0;
}
static void state_name(Library *l, int i, char *buf, size_t size) {
    uint64_t h = 14695981039346656037ULL;
    for (unsigned char c : l->item[i].name)
        h = (h ^ c) * 1099511628211ULL;
    snprintf(buf, size, "%s/%016" PRIx64 ".state", l->state, h);
}
typedef struct {
    double pos, dur, delay;
    int aid, sid, visible;
} State;
static State read_state(Library *l, int i) {
    State r = {};
    char file[PATH_MAX + 32], path[PATH_MAX + 2];
    state_name(l, i, file, sizeof file);
    FILE *f = fopen(file, "r");
    if (!f)
        return r;
    bool ok = fgets(path, sizeof path, f) != nullptr;
    if (ok)
        path[strcspn(path, "\n")] = 0;
    ok = ok && l->item[i].name == path &&
         fscanf(f, "%lf%lf%lf%d%d%d", &r.pos, &r.dur, &r.delay, &r.aid, &r.sid, &r.visible) == 6;
    fclose(f);
    if (!ok || !isfinite(r.dur) || !isfinite(r.pos) || !isfinite(r.delay) || r.pos < 0 || r.dur <= 0)
        return State{};
    return r;
}
static Media media_type(const fs::path &path) {
    constexpr std::string_view video[] = {".mkv", ".mp4", ".webm", ".m4v", ".ts", ".mov", ".avi"};
    constexpr std::string_view audio[] = {".mp3", ".flac", ".m4a", ".ogg", ".opus", ".aac", ".wav"};
    auto ext = path.extension().string();
    for (auto &c : ext)
        c = std::tolower(static_cast<unsigned char>(c));
    if (std::ranges::find(audio, ext) != std::end(audio))
        return Media::Music;
    if (std::ranges::find(video, ext) != std::end(video))
        return Media::Video;
    return Media::All;
}
const char *browser_label(const Library &lib, int index) {
    auto &entry = lib.item[index];
    if (!entry.duplicate)
        return strrchr(entry.name.c_str(), '/') + 1;
    const char *relative = entry.name.c_str() + strlen(lib.dir);
    return relative + (*relative == '/');
}
int scan(Library *l, const char *arg, Media filter) {
    std::error_code ec;
    auto root = fs::canonical(arg, ec);
    if (ec)
        return -1;
    std::string selected;
    if (!fs::is_directory(root, ec)) {
        selected = root.string();
        filter = media_type(root);
        root = root.parent_path();
    }
    if (root.native().size() >= sizeof l->dir)
        return -1;
    strcpy(l->dir, root.c_str());
    l->item.clear();
    l->albums.clear();
    for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
         it != end && !ec; it.increment(ec)) {
        const auto &path = it->path();
        if (path.filename().native().starts_with('.') || path.native().find('\n') != std::string::npos ||
            path.native().size() >= PATH_MAX) {
            it.disable_recursion_pending();
            continue;
        }
        if (it.depth() >= 24)
            it.disable_recursion_pending();
        std::error_code entry_error;
        if (!fs::is_regular_file(it->symlink_status(entry_error)))
            continue;
        auto type = media_type(path);
        if (type != Media::All && (filter == Media::All || filter == type))
            l->item.push_back({path.string(), type == Media::Music});
    }
    if (ec || l->item.empty())
        return -1;
    std::ranges::sort(l->item, before);
    int index = selected.empty() ? 0 : -1;
    if (selected.empty()) {
        std::ifstream last(fs::path(l->state) / (l->item.front().music ? "last-music" : "last-video"));
        std::getline(last, selected);
    }
    std::unordered_map<std::string_view, int> first;
    for (int i = 0; i < l->count(); i++) {
        auto &entry = l->item[i];
        if (!entry.music) {
            auto [it, inserted] = first.emplace(strrchr(entry.name.c_str(), '/') + 1, i);
            if (!inserted)
                l->item[it->second].duplicate = entry.duplicate = true;
        }
        if (entry.name == selected)
            index = i;
        if (entry.music &&
            (!i || !l->item[i - 1].music || !same_folder(entry.name.c_str(), l->item[i - 1].name.c_str())))
            l->albums.push_back(i);
    }
    return index;
}
double progress(Library &lib, int index) {
    double &fraction = lib.item[index].fraction;
    if (fraction < 0) {
        State state = read_state(&lib, index);
        lib.item[index].saved_seconds = state.pos;
        fraction = state.dur > 0 ? state.pos / state.dur : 0;
    }
    return fraction;
}
int adjacent(App *a, int step) {
    int i = a->index + step;
    if (i >= 0 && i < a->lib.count() && a->lib.item[i].music == a->music &&
        same_folder(a->lib.item[i].name.c_str(), a->lib.item[a->index].name.c_str()))
        return i;
    return -1;
}
static int track(mpv_handle *m, const char *name) {
    int64_t id = 0;
    return mpv_get_property(m, name, MPV_FORMAT_INT64, &id) >= 0 ? (int)id : 0;
}
static bool save_error(App *a, const char *path, const char *reason) {
    fprintf(stderr, "Cannot save %s: %s\n", path, reason);
    a->save_failed = a->dirty = true;
    return false;
}
bool write_record(App *a, const char *path, const char *fmt, ...) {
    std::string tmp = std::string(path) + ".XXXXXX";
    int fd = mkstemp(tmp.data());
    if (fd >= 0) {
        va_list args;
        va_start(args, fmt);
        bool ok = vdprintf(fd, fmt, args) >= 0;
        va_end(args);
        if (ok)
            ok = fsync(fd) == 0;
        if (close(fd))
            ok = false;
        if (ok && !rename(tmp.c_str(), path))
            return true;
        int error = errno;
        unlink(tmp.c_str());
        errno = error;
    }
    return save_error(a, path, strerror(errno));
}

bool save_state(App *a, bool finished) {
    if (!a->loaded || a->duration <= 0)
        return true;
    double pos = finished ? a->duration : position(a);
    char file[PATH_MAX + 32];
    state_name(&a->lib, a->index, file, sizeof file);
    if (pos < 0)
        return save_error(a, file, "Playback position unavailable");
    int visible = 1;
    mpv_get_property(a->mp, "sub-visibility", MPV_FORMAT_FLAG, &visible);
    if (!write_record(a, file, "%s\n%.4f %.4f %.3f %d %d %d\n", a->lib.item[a->index].name.c_str(), pos,
                      a->duration, a->delay, track(a->mp, "aid"), track(a->mp, "sid"), visible))
        return false;
    a->lib.item[a->index].saved_seconds = pos;
    a->lib.item[a->index].fraction = pos / a->duration;
    return true;
}
void restore_state(App *a) {
    State r = read_state(&a->lib, a->index);
    a->lib.item[a->index].saved_seconds = r.pos;
    a->lib.item[a->index].fraction = r.dur > 0 ? r.pos / r.dur : 0;
    a->delay = r.delay;
    mpv_set_property(a->mp, "sub-delay", MPV_FORMAT_DOUBLE, &r.delay);
    int vis = !r.dur || r.visible;
    mpv_set_property(a->mp, "sub-visibility", MPV_FORMAT_FLAG, &vis);
    if (!r.dur)
        return;
    int64_t aid = r.aid, sid = r.sid;
    if (aid)
        mpv_set_property(a->mp, "aid", MPV_FORMAT_INT64, &aid);
    if (sid)
        mpv_set_property(a->mp, "sid", MPV_FORMAT_INT64, &sid);
    else
        mpv_set_property_string(a->mp, "sid", "no");
    if (r.pos >= 2 && r.pos / r.dur < 0.95)
        jump_to(a, r.pos);
}

bool last_file(App *a) {
    char file[PATH_MAX + 32];
    snprintf(file, sizeof file, "%s/last-%s", a->lib.state, a->music ? "music" : "video");
    return write_record(a, file, "%s", a->lib.item[a->index].name.c_str());
}
