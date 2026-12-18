#include "cmp.hpp"
#include <fstream>
#include <limits>
int queue_start(App *a) {
    int first = a->lib.albums[a->album_index];
    return first + 4 * ((a->index - first) / 4);
}
void flow_move(App *a, int d) {
    a->flow_from = a->flow_pos;
    a->flow_target = LIMIT(a->flow_target + d, 0, a->lib.album_count() - 1);
    a->slide = NOW;
}
void read_lyrics(App *a) {
    a->lines.clear();
    a->line = -1;
    if (!a->music)
        return;
    std::filesystem::path path(a->lib.item[a->index].name);
    std::ifstream file(path.replace_extension(".lrc"));
    if (!file)
        file.open(path.replace_extension(".LRC"));
    double offset = 0;
    char raw[4096];
    while (a->lines.size() < 10000 && file) {
        if (!file.getline(raw, sizeof raw)) {
            if (file.eof() || file.bad())
                break;
            file.clear();
            file.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
            continue;
        }
        const char *p = raw;
        if (!strncmp(p, "\xef\xbb\xbf", 3))
            p += 3;
        if (!strncmp(p, "[offset:", 8)) {
            double v = strtod(p + 8, nullptr);
            if (std::isfinite(v))
                offset = v / 1000;
            continue;
        }
        int m, n = 0, count = 0;
        double times[32], sec;
        while (count < 32 && sscanf(p, "[%d:%lf]%n", &m, &sec, &n) == 2 && n > 0 && std::isfinite(sec)) {
            times[count++] = m * 60.0 + sec;
            p += n;
            n = 0;
        }
        std::string text(p, strcspn(p, "\r"));
        for (int j = 0; j < count && a->lines.size() < 10000; j++)
            a->lines.push_back({times[j], text});
    }
    std::ranges::stable_sort(a->lines, {}, &Lyric::at);
    for (auto &l : a->lines)
        l.at -= offset;
}

bool sync_lyrics(App *a) {
    auto it = std::ranges::upper_bound(a->lines, a->pos, {}, &Lyric::at);
    int old = a->line;
    a->line = static_cast<int>(it - a->lines.begin()) - 1;
    return old != a->line;
}
