CXX      := clang++
WINDRES  := llvm-windres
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
	src/plugins/ini_config.cpp \
	src/plugins/plugin_manager.cpp \
	src/scenes/scene_engine.cpp \
	src/ui/settings_gui.cpp \
	src/app/app.cpp \
	src/app/main.cpp

OBJS := $(patsubst src/%.cpp,$(BUILD)/%.o,$(SRCS)) $(BUILD)/app_res.o
DEPS := $(patsubst src/%.cpp,$(BUILD)/%.d,$(SRCS))

CXXFLAGS := -std=c++17 -O2 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -finput-charset=UTF-8 -ffunction-sections -fdata-sections -Isrc -MMD -MP
LDFLAGS  := -mwindows -municode -static -Wl,--gc-sections -s
LDLIBS   := -ld2d1 -ld3d11 -ldxgi -ldwrite -ldwmapi -lole32 -lwindowscodecs -lpsapi -lshell32 -lgdi32 -luser32 -ladvapi32 -lcomdlg32 -luuid

.PHONY: all clean

all: $(TARGET) plugins

plugins:
	powershell -ExecutionPolicy Bypass -File build-plugin.ps1 all

$(TARGET): $(OBJS)
	$(CXX) $^ $(LDFLAGS) $(LDLIBS) -o $@

$(BUILD)/app_res.o: src/app/app.rc src/app/app.manifest src/app/aethermesh.ico
	@mkdir -p $(dir $@)
	$(WINDRES) src/app/app.rc -O coff -o $@

$(BUILD)/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

-include $(DEPS)

clean:
	rm -rf $(BUILD) $(TARGET)
