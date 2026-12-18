#pragma once
#include "cmp.hpp"
#include <future>

// Renderer and textures belong to the main thread. The worker only handles surfaces.
class Covers {
    using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)>;
    struct Slot {
        int album = -1;
        std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> texture{nullptr, SDL_DestroyTexture};
    };
    Slot slots[13];
    Slot pulse, wordmark;
    SDL_Renderer *renderer;
    int loading = -1;
    std::future<Surface> worker;
    static Surface decode(std::filesystem::path track, std::filesystem::path state);

  public:
    explicit Covers(SDL_Renderer *);
    void draw_brand(int x, int y, int size, bool lettering = false);
    void clear() {
        for (auto &s : slots)
            s = Slot{};
        loading = -1;
    }
    bool poll();
    bool busy() const { return worker.valid(); }
    SDL_Texture *get(const Library &, int);
};
