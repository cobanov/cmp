CXX ?= c++
CXXFLAGS ?= -O2 -g
CPPFLAGS += -D_DEFAULT_SOURCE -Isrc $(shell pkg-config --cflags sdl2 SDL2_ttf SDL2_image libavformat libavutil)
LDLIBS += -lmpv $(shell pkg-config --libs sdl2 SDL2_ttf SDL2_image libavformat libavutil) -lm
CORE = build/navigation.o build/catalog.o build/covers.o build/input.o build/library.o build/player.o build/ui.o build/music.o
build/cmp: build/main.o $(CORE)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS)
build/test: build/test.o $(CORE)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS)
vpath %.cpp src tests
build/%.o: %.cpp src/cmp.hpp src/input.hpp src/covers.hpp Makefile
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -std=c++20 -Wall -Wextra -Wpedantic -c $< -o $@
.PHONY: test
test: build/cmp build/test
	sh tests/run.sh
