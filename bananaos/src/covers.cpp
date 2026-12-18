#include "covers.hpp"
#include <SDL_image.h>
#include <cmath>
extern "C" {
#include <libavformat/avformat.h>
}
#include <sys/stat.h>
#include <unistd.h>
namespace fs = std::filesystem;

Covers::Covers(SDL_Renderer *r) : renderer(r) {
    pulse.texture.reset(IMG_LoadTexture(r, "assets/pulse.png"));
    wordmark.texture.reset(IMG_LoadTexture(r, "assets/wordmark.png"));
    if (!pulse.texture || !wordmark.texture)
        fprintf(stderr, "CMP artwork unavailable: %s\n", IMG_GetError());
}
void Covers::draw_brand(int x, int y, int size, bool lettering) {
    auto texture = (lettering ? wordmark : pulse).texture.get();
    int height = lettering ? size * 196 / 542 : size;
    SDL_Rect dest{x - size / 2, y - height / 2, size, height};
    if (texture)
        SDL_RenderCopy(renderer, texture, nullptr, &dest);
}

static fs::path thumbnail(const fs::path &state, const fs::path &path, const struct stat &info) {
    auto key = path.string() + "\n" + std::to_string(info.st_size) + "." +
               std::to_string(info.st_mtim.tv_sec) + "." + std::to_string(info.st_mtim.tv_nsec);
    uint64_t hash = 14695981039346656037ULL;
    for (unsigned char c : key)
        hash = (hash ^ c) * 1099511628211ULL;
    return state / "covers" / (std::to_string(hash) + ".png");
}

static void cache_image(SDL_Surface *surface, const fs::path &file) {
    std::error_code ec;
    fs::create_directory(file.parent_path(), ec);
    if (ec)
        return;
    auto tmp = file.string() + ".XXXXXX";
    int fd = mkstemp(tmp.data());
    if (fd < 0)
        return;
    close(fd);
    if (IMG_SavePNG(surface, tmp.c_str()) || rename(tmp.c_str(), file.c_str()))
        unlink(tmp.c_str());
}

// The album browser only reads headers from the first local track.
static SDL_Surface *embedded(const fs::path &track) {
    AVFormatContext *ctx = nullptr;
    AVDictionary *opts = nullptr;
    av_dict_set(&opts, "protocol_whitelist", "file", 0);
    av_dict_set(&opts, "format_whitelist", "mp3,flac,ogg,mov,mp4,m4a,3gp,3g2,mj2,aac,wav", 0);
    int result = avformat_open_input(&ctx, track.c_str(), nullptr, &opts);
    av_dict_free(&opts);
    if (result < 0)
        return nullptr;
    SDL_Surface *art = nullptr;
    for (unsigned i = 0; i < ctx->nb_streams && !art; ++i) {
        const auto &pic = ctx->streams[i]->attached_pic;
        if (pic.data && pic.size > 0 && pic.size <= 8 * 1024 * 1024) {
            auto buffer = SDL_RWFromConstMem(pic.data, pic.size);
            if (buffer)
                art = IMG_Load_RW(buffer, 1);
        }
    }
    avformat_close_input(&ctx);
    return art;
}

static SDL_Surface *record_art(const fs::path &folder) {
    auto image = SDL_CreateRGBSurfaceWithFormat(0, 400, 400, 32, SDL_PIXELFORMAT_RGB888);
    if (!image)
        return nullptr;
    constexpr Uint32 colors[] = {0x609fff, 0xff8567, 0x41d0b5, 0xe5b05a, 0xad8df9, 0xe285b4};
    Uint32 accent = colors[fs::hash_value(folder) % std::size(colors)];
    for (int y = 0; y < 400; ++y) {
        auto row = reinterpret_cast<Uint32 *>(static_cast<Uint8 *>(image->pixels) + y * image->pitch);
        for (int x = 0; x < 400; ++x) {
            int dx = x - 200, dy = y - 200;
            int radius = int(std::sqrt(dx * dx + dy * dy));
            int glint = std::max(0, 45 - std::abs(dx + dy) / 2);
            if (radius > 173)
                row[x] = accent;
            else if (radius > 59)
                row[x] = 0x010101 * (17 + glint + (radius % 5 == 0 ? 10 : 0));
            else
                row[x] = radius < 7 ? 0x13171f : radius == 52 ? 0xf4f6fe : accent;
        }
    }
    return image;
}

Covers::Surface Covers::decode(fs::path track, fs::path state) {
    auto folder = track.parent_path();
    for (auto name :
         {"cover.jpg", "cover.png", "folder.jpg", "Cover.jpg", "Folder.jpg", "front.jpg", "cover.jpeg", ""}) {
        auto path = *name ? folder / name : track;
        struct stat info{};
        if (stat(path.c_str(), &info) || !S_ISREG(info.st_mode))
            continue;
        auto cached = thumbnail(state, path, info);
        Surface thumb(IMG_Load(cached.c_str()), SDL_FreeSurface);
        if (thumb && thumb->w == 400 && thumb->h == 400)
            return thumb;
        Surface source(*name ? IMG_Load(path.c_str()) : embedded(track), SDL_FreeSurface);
        if (!source)
            continue;
        thumb.reset(SDL_CreateRGBSurfaceWithFormat(0, 400, 400, 32, SDL_PIXELFORMAT_RGB888));
        if (!thumb || SDL_BlitScaled(source.get(), nullptr, thumb.get(), nullptr))
            continue;
        source.reset();
        cache_image(thumb.get(), cached);
        return thumb;
    }
    return Surface(record_art(folder), SDL_FreeSurface);
}

SDL_Texture *Covers::get(const Library &lib, int album) {
    auto &slot = slots[album % std::size(slots)];
    if (slot.album == album)
        return slot.texture.get();
    if (!busy()) {
        auto track = fs::path(lib.item[lib.albums[album]].name);
        loading = album;
        worker = std::async(std::launch::async, decode, track, fs::path(lib.state));
    }
    return nullptr;
}

bool Covers::poll() {
    if (!busy() || worker.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return false;
    auto image = worker.get();
    if (loading < 0)
        return true;
    auto &slot = slots[loading % std::size(slots)];
    slot.album = loading;
    slot.texture.reset(image ? SDL_CreateTextureFromSurface(renderer, image.get()) : nullptr);
    return true;
}
