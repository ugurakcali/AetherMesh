CXX      := clang++
TARGET   := AetherMesh.exe
BUILD    := build/make

SRCS := \
	src/core/theme.cpp \
	src/core/diag.cpp \
	src/audio/audio.cpp \
	src/platform/desktop.cpp \
	src/platform/config.cpp \
	src/platform/tray.cpp \
	src/render/renderer.cpp \
	src/render/hud.cpp \
	src/scenes/sky_helpers.cpp \
	src/scenes/neon_mesh.cpp \
	src/scenes/fireflies.cpp \
	src/scenes/synthwave.cpp \
	src/scenes/aurora.cpp \
	src/scenes/rainy_city.cpp \
	src/scenes/scene_engine.cpp \
	src/app/app.cpp \
	src/app/main.cpp

OBJS := $(patsubst src/%.cpp,$(BUILD)/%.o,$(SRCS))
DEPS := $(OBJS:.o=.d)

CXXFLAGS := -std=c++17 -O2 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -finput-charset=UTF-8 -ffunction-sections -fdata-sections -Isrc -MMD -MP
LDFLAGS  := -mwindows -municode -static -Wl,--gc-sections -s
LDLIBS   := -ld2d1 -ldwrite -ldwmapi -lole32 -lwindowscodecs -lpsapi -lshell32 -lgdi32 -luser32 -ladvapi32 -luuid

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $^ $(LDFLAGS) $(LDLIBS) -o $@

$(BUILD)/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

-include $(DEPS)

clean:
	rm -rf $(BUILD) $(TARGET)
