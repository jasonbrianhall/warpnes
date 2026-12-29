# Makefile for warpnes with SDL, Allegro, and GTK4 Support for Linux and Windows
# Supports triple builds: SDL (modern), Allegro (retro), and GTK4 (desktop) versions
# Added NSF Player CLI support
#
# WarpSNES (the SNES emulator, same SDL front end):
#   make linux-snes     -> build/linux-snes/warpsnes-sdl
#   make windows-snes   -> build/windows-snes/warpsnes-sdl.exe (MinGW)
#   make dos-snes       -> msdos/warpsnes.exe (DJGPP or Docker)
# "make help" lists every target.
# Last modification: $(shell date +%m/%d/%Y)

# Compiler settings
CXX_LINUX = g++
CXX_WIN = x86_64-w64-mingw32-g++
CXXFLAGS_COMMON = -s -fpermissive $(TITLE_FLAG)

# Window title (default WarpNES): make linux-sdl TITLE="My NES"
TITLE ?=
TITLE_C := $(subst ",\",$(subst \,\\,$(TITLE)))
TITLE_FLAG := $(if $(TITLE),'-DAPP_TITLE="$(subst ','\'',$(TITLE_C))"')

# Debug flags
DEBUG_FLAGS = -g -DDEBUG

# SDL flags for Linux and Windows
SDL_CFLAGS_LINUX = $(shell pkg-config --cflags sdl2 2>/dev/null || echo "-I/usr/include/SDL2")
SDL_LIBS_LINUX = $(shell pkg-config --libs sdl2 2>/dev/null || echo "-lSDL2")

SDL_CFLAGS_WIN = $(shell mingw64-pkg-config --cflags sdl2 2>/dev/null || echo "-I/usr/x86_64-w64-mingw32/include/SDL2")
SDL_LIBS_WIN = $(shell mingw64-pkg-config --libs sdl2 2>/dev/null || echo "-lmingw32 -lSDL2main -lSDL2") -static-libgcc -static-libstdc++

# Allegro flags for Linux and Windows
ALLEGRO_CFLAGS_LINUX = -I/usr/include
ALLEGRO_LIBS_LINUX = -lalleg

ALLEGRO_CFLAGS_WIN = -I/usr/x86_64-w64-mingw32/include
ALLEGRO_LIBS_WIN = -lalleg -lwinmm -static-libgcc -static-libstdc++

# GTK4 flags for Linux and Windows
GTK4_CFLAGS_LINUX = $(shell pkg-config --cflags gtk4 2>/dev/null || echo "-I/usr/include/gtk-4.0") $(shell pkg-config --cflags sdl2 2>/dev/null || echo "-I/usr/include/SDL2")
GTK4_LIBS_LINUX = $(shell pkg-config --libs gtk4 sdl2 2>/dev/null || echo "-lgtk-4 -lSDL2")

GTK4_CFLAGS_WIN = $(shell mingw64-pkg-config --cflags gtk4 2>/dev/null || echo "-I/usr/x86_64-w64-mingw32/include/gtk-4.0") $(shell mingw64-pkg-config --cflags sdl2 2>/dev/null || echo "-I/usr/x86_64-w64-mingw32/include/SDL2")
GTK4_LIBS_WIN = $(shell mingw64-pkg-config --libs gtk4 sdl2 2>/dev/null || echo "-lgtk-4 -lSDL2") -static-libgcc -static-libstdc++

# SDL Platform-specific settings
CXXFLAGS_LINUX_SDL = $(CXXFLAGS_COMMON) $(SDL_CFLAGS_LINUX) -DLINUX -DSDL_BUILD -std=c++17
CXXFLAGS_WIN_SDL = $(CXXFLAGS_COMMON) $(SDL_CFLAGS_WIN)     -DWIN32 -DSDL_BUILD -std=c++17

# Allegro Platform-specific settings  
CXXFLAGS_LINUX_ALLEGRO = $(CXXFLAGS_COMMON) $(ALLEGRO_CFLAGS_LINUX) -DLINUX -DALLEGRO_BUILD
CXXFLAGS_WIN_ALLEGRO = $(CXXFLAGS_COMMON) $(ALLEGRO_CFLAGS_WIN)     -DWIN32 -DALLEGRO_BUILD

# GTK4 Platform-specific settings
CXXFLAGS_LINUX_GTK4 = $(CXXFLAGS_COMMON) $(GTK4_CFLAGS_LINUX) -DLINUX -DGTK4_BUILD -std=c++17
CXXFLAGS_WIN_GTK4 = $(CXXFLAGS_COMMON) $(GTK4_CFLAGS_WIN) -DWIN32 -DGTK4_BUILD -std=c++17

# Debug-specific flags
CXXFLAGS_LINUX_SDL_DEBUG = $(CXXFLAGS_LINUX_SDL) $(DEBUG_FLAGS)
CXXFLAGS_WIN_SDL_DEBUG = $(CXXFLAGS_WIN_SDL) $(DEBUG_FLAGS)
CXXFLAGS_LINUX_ALLEGRO_DEBUG = $(CXXFLAGS_LINUX_ALLEGRO) $(DEBUG_FLAGS)
CXXFLAGS_WIN_ALLEGRO_DEBUG = $(CXXFLAGS_WIN_ALLEGRO) $(DEBUG_FLAGS)
CXXFLAGS_LINUX_GTK4_DEBUG = $(CXXFLAGS_LINUX_GTK4) $(DEBUG_FLAGS)
CXXFLAGS_WIN_GTK4_DEBUG = $(CXXFLAGS_WIN_GTK4) $(DEBUG_FLAGS)

# Linker flags
LDFLAGS_LINUX_SDL = $(SDL_LIBS_LINUX)
LDFLAGS_WIN_SDL = $(SDL_LIBS_WIN)
LDFLAGS_LINUX_ALLEGRO = $(ALLEGRO_LIBS_LINUX)
LDFLAGS_WIN_ALLEGRO = $(ALLEGRO_LIBS_WIN)
LDFLAGS_LINUX_GTK4 = $(GTK4_LIBS_LINUX)
LDFLAGS_WIN_GTK4 = $(GTK4_LIBS_WIN)

# Windows DLL settings
DLL_SOURCE_DIR = /usr/x86_64-w64-mingw32/sys-root/mingw/bin

# Common source files (used by all platforms)
COMMON_SOURCE_FILES = \
    source/Configuration.cpp \
    source/Emulation/APU.cpp \
    source/Emulation/PPU.cpp \
    source/Zapper.cpp \
    source/helper.cpp \
    source/Emulation/WarpNES.cpp \
    source/Emulation/GameGenie.cpp \
    source/Emulation/AllegroMidi.cpp \
    source/Emulation/Battery.cpp \
    source/Emulation/Instructions.cpp \
    source/Emulation/GxROM.cpp \
    source/Emulation/UxROM.cpp \
    source/Emulation/MMC1.cpp \
    source/Emulation/MMC2.cpp \
    source/Emulation/MMC3.cpp \
    source/Emulation/MMC5.cpp \
    source/Emulation/Mappers.cpp \
    source/Emulation/Mapper40.cpp

# Platform-specific source files
SDL_SOURCE_FILES = $(COMMON_SOURCE_FILES) \
    source/SDLMainWindow.cpp \
    source/SDLGui.cpp \
    source/SDLInput.cpp \
    source/Rewind.cpp \
    source/SDLCacheScaling.cpp \
    source/XBRZScaler.cpp \
    source/Emulation/ControllerSDL.cpp

ALLEGRO_SOURCE_FILES = $(COMMON_SOURCE_FILES) \
    source/dos_main.cpp \
    source/Emulation/Controller.cpp

GTK4_SOURCE_FILES = $(COMMON_SOURCE_FILES) \
    source/GTKMainWindow.cpp \
    source/XBRZScaler.cpp \
    source/Emulation/ControllerSDL.cpp

# NSF Player source files (uses SDL for audio only)
NSF_SOURCE_FILES = $(COMMON_SOURCE_FILES) \
    source/NSF.cpp \
    source/Emulation/ControllerSDL.cpp

# Object files for SDL versions
OBJS_LINUX_SDL = $(patsubst %.cpp,%.sdl.o,$(SDL_SOURCE_FILES))
OBJS_WIN_SDL = $(patsubst %.cpp,%.win.sdl.o,$(SDL_SOURCE_FILES))
OBJS_LINUX_SDL_DEBUG = $(patsubst %.cpp,%.sdl.debug.o,$(SDL_SOURCE_FILES))
OBJS_WIN_SDL_DEBUG = $(patsubst %.cpp,%.win.sdl.debug.o,$(SDL_SOURCE_FILES))

# Object files for Allegro versions
OBJS_LINUX_ALLEGRO = $(patsubst %.cpp,%.allegro.o,$(ALLEGRO_SOURCE_FILES))
OBJS_WIN_ALLEGRO = $(patsubst %.cpp,%.win.allegro.o,$(ALLEGRO_SOURCE_FILES))
OBJS_LINUX_ALLEGRO_DEBUG = $(patsubst %.cpp,%.allegro.debug.o,$(ALLEGRO_SOURCE_FILES))
OBJS_WIN_ALLEGRO_DEBUG = $(patsubst %.cpp,%.win.allegro.debug.o,$(ALLEGRO_SOURCE_FILES))

# Object files for GTK4 versions
OBJS_LINUX_GTK4 = $(patsubst %.cpp,%.gtk4.o,$(GTK4_SOURCE_FILES))
OBJS_WIN_GTK4 = $(patsubst %.cpp,%.win.gtk4.o,$(GTK4_SOURCE_FILES))
OBJS_LINUX_GTK4_DEBUG = $(patsubst %.cpp,%.gtk4.debug.o,$(GTK4_SOURCE_FILES))
OBJS_WIN_GTK4_DEBUG = $(patsubst %.cpp,%.win.gtk4.debug.o,$(GTK4_SOURCE_FILES))

# Object files for NSF Player versions
OBJS_LINUX_NSF = $(patsubst %.cpp,%.nsf.o,$(NSF_SOURCE_FILES))
OBJS_WIN_NSF = $(patsubst %.cpp,%.win.nsf.o,$(NSF_SOURCE_FILES))
OBJS_LINUX_NSF_DEBUG = $(patsubst %.cpp,%.nsf.debug.o,$(NSF_SOURCE_FILES))
OBJS_WIN_NSF_DEBUG = $(patsubst %.cpp,%.win.nsf.debug.o,$(NSF_SOURCE_FILES))

# Target executables - SDL versions
TARGET_LINUX_SDL = warpnes-sdl
TARGET_WIN_SDL = warpnes-sdl.exe
TARGET_LINUX_SDL_DEBUG = warpnes-sdl_debug
TARGET_WIN_SDL_DEBUG = warpnes-sdl_debug.exe

# Target executables - Allegro versions
TARGET_LINUX_ALLEGRO = warpnes-allegro
TARGET_WIN_ALLEGRO = warpnes-allegro.exe
TARGET_LINUX_ALLEGRO_DEBUG = warpnes-allegro_debug
TARGET_WIN_ALLEGRO_DEBUG = warpnes-allegro_debug.exe

# Target executables - GTK4 versions
TARGET_LINUX_GTK4 = warpnes-gtk4
TARGET_WIN_GTK4 = warpnes-gtk4.exe
TARGET_LINUX_GTK4_DEBUG = warpnes-gtk4_debug
TARGET_WIN_GTK4_DEBUG = warpnes-gtk4_debug.exe

# Target executables - NSF Player versions
TARGET_LINUX_NSF = warpnes-nsf
TARGET_WIN_NSF = warpnes-nsf.exe
TARGET_LINUX_NSF_DEBUG = warpnes-nsf_debug
TARGET_WIN_NSF_DEBUG = warpnes-nsf_debug.exe

# Build directories
BUILD_DIR = build

# The title is compiled into the front ends: a different TITLE rebuilds them.
# The stamp is only rewritten (and so only newer) when the title changes.
TITLE_STAMP := $(BUILD_DIR)/.title
.PHONY: FORCE
TITLE_USERS = $(foreach d,$(BUILD_DIR_LINUX_SDL) $(BUILD_DIR_WIN_SDL) $(BUILD_DIR_LINUX_SDL_DEBUG) $(BUILD_DIR_WIN_SDL_DEBUG),\
                 $(foreach v,sdl win.sdl sdl.debug win.sdl.debug,$(d)/source/SDLMainWindow.$(v).o)) \
               $(foreach d,$(BUILD_DIR_LINUX_GTK4) $(BUILD_DIR_WIN_GTK4) $(BUILD_DIR_LINUX_GTK4_DEBUG) $(BUILD_DIR_WIN_GTK4_DEBUG),\
                 $(foreach v,gtk4 win.gtk4 gtk4.debug win.gtk4.debug,$(d)/source/GTKMainWindow.$(v).o))
BUILD_DIR_LINUX_SDL = $(BUILD_DIR)/linux-sdl
BUILD_DIR_WIN_SDL = $(BUILD_DIR)/windows-sdl
BUILD_DIR_LINUX_ALLEGRO = $(BUILD_DIR)/linux-allegro
BUILD_DIR_WIN_ALLEGRO = $(BUILD_DIR)/windows-allegro
BUILD_DIR_LINUX_SDL_DEBUG = $(BUILD_DIR)/linux-sdl-debug
BUILD_DIR_WIN_SDL_DEBUG = $(BUILD_DIR)/windows-sdl-debug
BUILD_DIR_LINUX_ALLEGRO_DEBUG = $(BUILD_DIR)/linux-allegro-debug
BUILD_DIR_WIN_ALLEGRO_DEBUG = $(BUILD_DIR)/windows-allegro-debug
BUILD_DIR_LINUX_GTK4 = $(BUILD_DIR)/linux-gtk4
BUILD_DIR_WIN_GTK4 = $(BUILD_DIR)/windows-gtk4
BUILD_DIR_LINUX_GTK4_DEBUG = $(BUILD_DIR)/linux-gtk4-debug
BUILD_DIR_WIN_GTK4_DEBUG = $(BUILD_DIR)/windows-gtk4-debug
BUILD_DIR_LINUX_NSF = $(BUILD_DIR)/linux-nsf
BUILD_DIR_WIN_NSF = $(BUILD_DIR)/windows-nsf
BUILD_DIR_LINUX_NSF_DEBUG = $(BUILD_DIR)/linux-nsf-debug
BUILD_DIR_WIN_NSF_DEBUG = $(BUILD_DIR)/windows-nsf-debug

# Create necessary directories
$(shell mkdir -p $(BUILD_DIR_LINUX_SDL)/source/Emulation $(BUILD_DIR_LINUX_SDL)/source/SMB \
	$(BUILD_DIR_WIN_SDL)/source/Emulation $(BUILD_DIR_WIN_SDL)/source/SMB \
	$(BUILD_DIR_LINUX_ALLEGRO)/source/Emulation $(BUILD_DIR_LINUX_ALLEGRO)/source/SMB \
	$(BUILD_DIR_WIN_ALLEGRO)/source/Emulation $(BUILD_DIR_WIN_ALLEGRO)/source/SMB \
	$(BUILD_DIR_LINUX_SDL_DEBUG)/source/Emulation $(BUILD_DIR_LINUX_SDL_DEBUG)/source/SMB \
	$(BUILD_DIR_WIN_SDL_DEBUG)/source/Emulation $(BUILD_DIR_WIN_SDL_DEBUG)/source/SMB \
	$(BUILD_DIR_LINUX_ALLEGRO_DEBUG)/source/Emulation $(BUILD_DIR_LINUX_ALLEGRO_DEBUG)/source/SMB \
	$(BUILD_DIR_WIN_ALLEGRO_DEBUG)/source/Emulation $(BUILD_DIR_WIN_ALLEGRO_DEBUG)/source/SMB \
	$(BUILD_DIR_LINUX_GTK4)/source/Emulation $(BUILD_DIR_LINUX_GTK4)/source/SMB \
	$(BUILD_DIR_WIN_GTK4)/source/Emulation $(BUILD_DIR_WIN_GTK4)/source/SMB \
	$(BUILD_DIR_LINUX_GTK4_DEBUG)/source/Emulation $(BUILD_DIR_LINUX_GTK4_DEBUG)/source/SMB \
	$(BUILD_DIR_WIN_GTK4_DEBUG)/source/Emulation $(BUILD_DIR_WIN_GTK4_DEBUG)/source/SMB \
	$(BUILD_DIR_LINUX_NSF)/source/Emulation $(BUILD_DIR_LINUX_NSF)/source/SMB \
	$(BUILD_DIR_WIN_NSF)/source/Emulation $(BUILD_DIR_WIN_NSF)/source/SMB \
	$(BUILD_DIR_LINUX_NSF_DEBUG)/source/Emulation $(BUILD_DIR_LINUX_NSF_DEBUG)/source/SMB \
	$(BUILD_DIR_WIN_NSF_DEBUG)/source/Emulation $(BUILD_DIR_WIN_NSF_DEBUG)/source/SMB)

# Default target - build Allegro versions for Linux (unchanged for compatibility)
.PHONY: all
all: linux-sdl linux-allegro linux-gtk4 linux-nsf

FORCE:
$(TITLE_STAMP): FORCE
	@mkdir -p $(BUILD_DIR)
	@printf '%s' '$(subst ','\'',$(TITLE))' | cmp -s - $@ 2>/dev/null || printf '%s' '$(subst ','\'',$(TITLE))' > $@
$(TITLE_USERS): $(TITLE_STAMP)

# Main build targets
.PHONY: linux
linux: linux-sdl linux-allegro linux-gtk4 linux-nsf

.PHONY: windows  
windows: windows-sdl windows-gtk4 windows-nsf

# SDL-specific targets
.PHONY: linux-sdl
linux-sdl: $(BUILD_DIR_LINUX_SDL)/$(TARGET_LINUX_SDL)

.PHONY: windows-sdl
windows-sdl: $(BUILD_DIR_WIN_SDL)/$(TARGET_WIN_SDL) collect-dlls-win-sdl

# Allegro-specific targets
.PHONY: linux-allegro
linux-allegro: $(BUILD_DIR_LINUX_ALLEGRO)/$(TARGET_LINUX_ALLEGRO)

.PHONY: windows-allegro
windows-allegro: $(BUILD_DIR_WIN_ALLEGRO)/$(TARGET_WIN_ALLEGRO) collect-dlls-win-allegro

# GTK4-specific targets
.PHONY: linux-gtk4
linux-gtk4: $(BUILD_DIR_LINUX_GTK4)/$(TARGET_LINUX_GTK4)

.PHONY: windows-gtk4
windows-gtk4: $(BUILD_DIR_WIN_GTK4)/$(TARGET_WIN_GTK4) collect-dlls-win-gtk4

# NSF Player targets
.PHONY: linux-nsf
linux-nsf: $(BUILD_DIR_LINUX_NSF)/$(TARGET_LINUX_NSF)

.PHONY: windows-nsf
windows-nsf: $(BUILD_DIR_WIN_NSF)/$(TARGET_WIN_NSF) collect-dlls-win-nsf

# Debug targets
.PHONY: debug
debug: linux-sdl-debug windows-sdl-debug linux-allegro-debug windows-allegro-debug linux-gtk4-debug windows-gtk4-debug linux-nsf-debug windows-nsf-debug

.PHONY: linux-sdl-debug
linux-sdl-debug: $(BUILD_DIR_LINUX_SDL_DEBUG)/$(TARGET_LINUX_SDL_DEBUG)

.PHONY: windows-sdl-debug
windows-sdl-debug: $(BUILD_DIR_WIN_SDL_DEBUG)/$(TARGET_WIN_SDL_DEBUG) collect-dlls-win-sdl-debug

.PHONY: linux-allegro-debug
linux-allegro-debug: $(BUILD_DIR_LINUX_ALLEGRO_DEBUG)/$(TARGET_LINUX_ALLEGRO_DEBUG)

.PHONY: windows-allegro-debug
windows-allegro-debug: $(BUILD_DIR_WIN_ALLEGRO_DEBUG)/$(TARGET_WIN_ALLEGRO_DEBUG) collect-dlls-win-allegro-debug

.PHONY: linux-gtk4-debug
linux-gtk4-debug: $(BUILD_DIR_LINUX_GTK4_DEBUG)/$(TARGET_LINUX_GTK4_DEBUG)

.PHONY: windows-gtk4-debug
windows-gtk4-debug: $(BUILD_DIR_WIN_GTK4_DEBUG)/$(TARGET_WIN_GTK4_DEBUG) collect-dlls-win-gtk4-debug

.PHONY: linux-nsf-debug
linux-nsf-debug: $(BUILD_DIR_LINUX_NSF_DEBUG)/$(TARGET_LINUX_NSF_DEBUG)

.PHONY: windows-nsf-debug
windows-nsf-debug: $(BUILD_DIR_WIN_NSF_DEBUG)/$(TARGET_WIN_NSF_DEBUG) collect-dlls-win-nsf-debug

#
# DLL collection targets for Windows builds
#
.PHONY: collect-dlls-win-sdl
collect-dlls-win-sdl: $(BUILD_DIR_WIN_SDL)/$(TARGET_WIN_SDL)
	@echo "Collecting DLLs for Windows SDL build..."
	@if [ -f build/windows-sdl/collect_dlls.sh ]; then \
		build/windows-sdl/collect_dlls.sh $(BUILD_DIR_WIN_SDL)/$(TARGET_WIN_SDL) $(DLL_SOURCE_DIR) $(BUILD_DIR_WIN_SDL); \
	else \
		echo "Warning: collect_dlls.sh not found. Please ensure it exists in build/windows-sdl/"; \
	fi

.PHONY: collect-dlls-win-sdl-debug
collect-dlls-win-sdl-debug: $(BUILD_DIR_WIN_SDL_DEBUG)/$(TARGET_WIN_SDL_DEBUG)
	@echo "Collecting DLLs for Windows SDL debug build..."
	@if [ -f build/windows-sdl/collect_dlls.sh ]; then \
		build/windows-sdl/collect_dlls.sh $(BUILD_DIR_WIN_SDL_DEBUG)/$(TARGET_WIN_SDL_DEBUG) $(DLL_SOURCE_DIR) $(BUILD_DIR_WIN_SDL_DEBUG); \
	else \
		echo "Warning: collect_dlls.sh not found. Please ensure it exists in build/windows-sdl/"; \
	fi

.PHONY: collect-dlls-win-allegro
collect-dlls-win-allegro: $(BUILD_DIR_WIN_ALLEGRO)/$(TARGET_WIN_ALLEGRO)
	@echo "Collecting DLLs for Windows Allegro build..."
	@if [ -f build/windows-allegro/collect_dlls.sh ]; then \
		build/windows-allegro/collect_dlls.sh $(BUILD_DIR_WIN_ALLEGRO)/$(TARGET_WIN_ALLEGRO) $(DLL_SOURCE_DIR) $(BUILD_DIR_WIN_ALLEGRO); \
	else \
		echo "Warning: collect_dlls.sh not found. Please ensure it exists in build/windows-allegro/"; \
	fi

.PHONY: collect-dlls-win-allegro-debug
collect-dlls-win-allegro-debug: $(BUILD_DIR_WIN_ALLEGRO_DEBUG)/$(TARGET_WIN_ALLEGRO_DEBUG)
	@echo "Collecting DLLs for Windows Allegro debug build..."
	@if [ -f build/windows-allegro/collect_dlls.sh ]; then \
		build/windows-allegro/collect_dlls.sh $(BUILD_DIR_WIN_ALLEGRO_DEBUG)/$(TARGET_WIN_ALLEGRO_DEBUG) $(DLL_SOURCE_DIR) $(BUILD_DIR_WIN_ALLEGRO_DEBUG); \
	else \
		echo "Warning: collect_dlls.sh not found. Please ensure it exists in build/windows-allegro/"; \
	fi

.PHONY: collect-dlls-win-gtk4
collect-dlls-win-gtk4: $(BUILD_DIR_WIN_GTK4)/$(TARGET_WIN_GTK4)
	@echo "Collecting DLLs for Windows GTK4 build..."
	@if [ -f build/windows-sdl/collect_dlls.sh ]; then \
		build/windows-sdl/collect_dlls.sh $(BUILD_DIR_WIN_GTK4)/$(TARGET_WIN_GTK4) $(DLL_SOURCE_DIR) $(BUILD_DIR_WIN_GTK4); \
	else \
		echo "Warning: collect_dlls.sh not found. Please ensure it exists in build/windows-sdl/"; \
	fi

.PHONY: collect-dlls-win-gtk4-debug
collect-dlls-win-gtk4-debug: $(BUILD_DIR_WIN_GTK4_DEBUG)/$(TARGET_WIN_GTK4_DEBUG)
	@echo "Collecting DLLs for Windows GTK4 debug build..."
	@if [ -f build/windows-sdl/collect_dlls.sh ]; then \
		build/windows-sdl/collect_dlls.sh $(BUILD_DIR_WIN_GTK4_DEBUG)/$(TARGET_WIN_GTK4_DEBUG) $(DLL_SOURCE_DIR) $(BUILD_DIR_WIN_GTK4_DEBUG); \
	else \
		echo "Warning: collect_dlls.sh not found. Please ensure it exists in build/windows-sdl/"; \
	fi

.PHONY: collect-dlls-win-nsf
collect-dlls-win-nsf: $(BUILD_DIR_WIN_NSF)/$(TARGET_WIN_NSF)
	@echo "Collecting DLLs for Windows NSF build..."
	@if [ -f build/windows-sdl/collect_dlls.sh ]; then \
		build/windows-sdl/collect_dlls.sh $(BUILD_DIR_WIN_NSF)/$(TARGET_WIN_NSF) $(DLL_SOURCE_DIR) $(BUILD_DIR_WIN_NSF); \
	else \
		echo "Warning: collect_dlls.sh not found. Please ensure it exists in build/windows-sdl/"; \
	fi

.PHONY: collect-dlls-win-nsf-debug
collect-dlls-win-nsf-debug: $(BUILD_DIR_WIN_NSF_DEBUG)/$(TARGET_WIN_NSF_DEBUG)
	@echo "Collecting DLLs for Windows NSF debug build..."
	@if [ -f build/windows-sdl/collect_dlls.sh ]; then \
		build/windows-sdl/collect_dlls.sh $(BUILD_DIR_WIN_NSF_DEBUG)/$(TARGET_WIN_NSF_DEBUG) $(DLL_SOURCE_DIR) $(BUILD_DIR_WIN_NSF_DEBUG); \
	else \
		echo "Warning: collect_dlls.sh not found. Please ensure it exists in build/windows-sdl/"; \
	fi

# Convenience target to collect all DLLs
.PHONY: collect-dlls-all
collect-dlls-all: collect-dlls-win-sdl collect-dlls-win-allegro collect-dlls-win-gtk4 collect-dlls-win-nsf collect-dlls-win-sdl-debug collect-dlls-win-allegro-debug collect-dlls-win-gtk4-debug collect-dlls-win-nsf-debug

#
# Linux SDL build targets
#
$(BUILD_DIR_LINUX_SDL)/$(TARGET_LINUX_SDL): $(addprefix $(BUILD_DIR_LINUX_SDL)/,$(OBJS_LINUX_SDL))
	@echo "Linking Linux SDL executable..."
	$(CXX_LINUX) $^ -o $@ $(LDFLAGS_LINUX_SDL)
	@echo "Linux SDL build complete: $@"

$(BUILD_DIR_LINUX_SDL)/%.sdl.o: %.cpp
	@echo "Compiling $< for Linux SDL..."
	$(CXX_LINUX) $(CXXFLAGS_LINUX_SDL) -c $< -o $@

#
# Linux SDL debug build targets  
#
$(BUILD_DIR_LINUX_SDL_DEBUG)/$(TARGET_LINUX_SDL_DEBUG): $(addprefix $(BUILD_DIR_LINUX_SDL_DEBUG)/,$(OBJS_LINUX_SDL_DEBUG))
	@echo "Linking Linux SDL debug executable..."
	$(CXX_LINUX) $^ -o $@ $(LDFLAGS_LINUX_SDL)
	@echo "Linux SDL debug build complete: $@"

$(BUILD_DIR_LINUX_SDL_DEBUG)/%.sdl.debug.o: %.cpp
	@echo "Compiling $< for Linux SDL debug..."
	$(CXX_LINUX) $(CXXFLAGS_LINUX_SDL_DEBUG) -c $< -o $@

#
# Windows SDL build targets
#
$(BUILD_DIR_WIN_SDL)/$(TARGET_WIN_SDL): $(addprefix $(BUILD_DIR_WIN_SDL)/,$(OBJS_WIN_SDL))
	@echo "Linking Windows SDL executable..."
	$(CXX_WIN) $^ -o $@ $(LDFLAGS_WIN_SDL)
	@echo "Windows SDL build complete: $@"

$(BUILD_DIR_WIN_SDL)/%.win.sdl.o: %.cpp
	@echo "Compiling $< for Windows SDL..."
	$(CXX_WIN) $(CXXFLAGS_WIN_SDL) -c $< -o $@

#
# Windows SDL debug build targets
#
$(BUILD_DIR_WIN_SDL_DEBUG)/$(TARGET_WIN_SDL_DEBUG): $(addprefix $(BUILD_DIR_WIN_SDL_DEBUG)/,$(OBJS_WIN_SDL_DEBUG))
	@echo "Linking Windows SDL debug executable..."
	$(CXX_WIN) $(CXXFLAGS_WIN_SDL_DEBUG) $^ -o $@ $(LDFLAGS_WIN_SDL)
	@echo "Windows SDL debug build complete: $@"

$(BUILD_DIR_WIN_SDL_DEBUG)/%.win.sdl.debug.o: %.cpp
	@echo "Compiling $< for Windows SDL debug..."
	$(CXX_WIN) $(CXXFLAGS_WIN_SDL_DEBUG) -c $< -o $@

#
# Linux Allegro build targets
#
$(BUILD_DIR_LINUX_ALLEGRO)/$(TARGET_LINUX_ALLEGRO): $(addprefix $(BUILD_DIR_LINUX_ALLEGRO)/,$(OBJS_LINUX_ALLEGRO))
	@echo "Linking Linux Allegro executable..."
	$(CXX_LINUX) $^ -o $@ $(LDFLAGS_LINUX_ALLEGRO)
	@echo "Linux Allegro build complete: $@"

$(BUILD_DIR_LINUX_ALLEGRO)/%.allegro.o: %.cpp
	@echo "Compiling $< for Linux Allegro..."
	$(CXX_LINUX) $(CXXFLAGS_LINUX_ALLEGRO) -c $< -o $@

#
# Linux Allegro debug build targets
#
$(BUILD_DIR_LINUX_ALLEGRO_DEBUG)/$(TARGET_LINUX_ALLEGRO_DEBUG): $(addprefix $(BUILD_DIR_LINUX_ALLEGRO_DEBUG)/,$(OBJS_LINUX_ALLEGRO_DEBUG))
	@echo "Linking Linux Allegro debug executable..."
	$(CXX_LINUX) $^ -o $@ $(LDFLAGS_LINUX_ALLEGRO)
	@echo "Linux Allegro debug build complete: $@"

$(BUILD_DIR_LINUX_ALLEGRO_DEBUG)/%.allegro.debug.o: %.cpp
	@echo "Compiling $< for Linux Allegro debug..."
	$(CXX_LINUX) $(CXXFLAGS_LINUX_ALLEGRO_DEBUG) -c $< -o $@

#
# Windows Allegro build targets
#
$(BUILD_DIR_WIN_ALLEGRO)/$(TARGET_WIN_ALLEGRO): $(addprefix $(BUILD_DIR_WIN_ALLEGRO)/,$(OBJS_WIN_ALLEGRO))
	@echo "Linking Windows Allegro executable..."
	$(CXX_WIN) $^ -o $@ $(LDFLAGS_WIN_ALLEGRO)
	@echo "Windows Allegro build complete: $@"

$(BUILD_DIR_WIN_ALLEGRO)/%.win.allegro.o: %.cpp
	@echo "Compiling $< for Windows Allegro..."
	$(CXX_WIN) $(CXXFLAGS_WIN_ALLEGRO) -c $< -o $@

#
# Windows Allegro debug build targets
#
$(BUILD_DIR_WIN_ALLEGRO_DEBUG)/$(TARGET_WIN_ALLEGRO_DEBUG): $(addprefix $(BUILD_DIR_WIN_ALLEGRO_DEBUG)/,$(OBJS_WIN_ALLEGRO_DEBUG))
	@echo "Linking Windows Allegro debug executable..."
	$(CXX_WIN) $(CXXFLAGS_WIN_ALLEGRO_DEBUG) $^ -o $@ $(LDFLAGS_WIN_ALLEGRO)
	@echo "Windows Allegro debug build complete: $@"

$(BUILD_DIR_WIN_ALLEGRO_DEBUG)/%.win.allegro.debug.o: %.cpp
	@echo "Compiling $< for Windows Allegro debug..."
	$(CXX_WIN) $(CXXFLAGS_WIN_ALLEGRO_DEBUG) -c $< -o $@

#
# Linux GTK4 build targets
#
$(BUILD_DIR_LINUX_GTK4)/$(TARGET_LINUX_GTK4): $(addprefix $(BUILD_DIR_LINUX_GTK4)/,$(OBJS_LINUX_GTK4))
	@echo "Linking Linux GTK4 executable..."
	$(CXX_LINUX) $^ -o $@ $(LDFLAGS_LINUX_GTK4)
	@echo "Linux GTK4 build complete: $@"

$(BUILD_DIR_LINUX_GTK4)/%.gtk4.o: %.cpp
	@echo "Compiling $< for Linux GTK4..."
	$(CXX_LINUX) $(CXXFLAGS_LINUX_GTK4) -c $< -o $@

#
# Linux GTK4 debug build targets
#
$(BUILD_DIR_LINUX_GTK4_DEBUG)/$(TARGET_LINUX_GTK4_DEBUG): $(addprefix $(BUILD_DIR_LINUX_GTK4_DEBUG)/,$(OBJS_LINUX_GTK4_DEBUG))
	@echo "Linking Linux GTK4 debug executable..."
	$(CXX_LINUX) $^ -o $@ $(LDFLAGS_LINUX_GTK4)
	@echo "Linux GTK4 debug build complete: $@"

$(BUILD_DIR_LINUX_GTK4_DEBUG)/%.gtk4.debug.o: %.cpp
	@echo "Compiling $< for Linux GTK4 debug..."
	$(CXX_LINUX) $(CXXFLAGS_LINUX_GTK4_DEBUG) -c $< -o $@

#
# Windows GTK4 build targets
#
$(BUILD_DIR_WIN_GTK4)/$(TARGET_WIN_GTK4): $(addprefix $(BUILD_DIR_WIN_GTK4)/,$(OBJS_WIN_GTK4))
	@echo "Linking Windows GTK4 executable..."
	$(CXX_WIN) $^ -o $@ $(LDFLAGS_WIN_GTK4)
	@echo "Windows GTK4 build complete: $@"

$(BUILD_DIR_WIN_GTK4)/%.win.gtk4.o: %.cpp
	@echo "Compiling $< for Windows GTK4..."
	$(CXX_WIN) $(CXXFLAGS_WIN_GTK4) -c $< -o $@

#
# Windows GTK4 debug build targets
#
$(BUILD_DIR_WIN_GTK4_DEBUG)/$(TARGET_WIN_GTK4_DEBUG): $(addprefix $(BUILD_DIR_WIN_GTK4_DEBUG)/,$(OBJS_WIN_GTK4_DEBUG))
	@echo "Linking Windows GTK4 debug executable..."
	$(CXX_WIN) $^ -o $@ $(LDFLAGS_WIN_GTK4)
	@echo "Windows GTK4 debug build complete: $@"

$(BUILD_DIR_WIN_GTK4_DEBUG)/%.win.gtk4.debug.o: %.cpp
	@echo "Compiling $< for Windows GTK4 debug..."
	$(CXX_WIN) $(CXXFLAGS_WIN_GTK4_DEBUG) -c $< -o $@

#
# Linux NSF Player build targets
#
$(BUILD_DIR_LINUX_NSF)/$(TARGET_LINUX_NSF): $(addprefix $(BUILD_DIR_LINUX_NSF)/,$(OBJS_LINUX_NSF))
	@echo "Linking Linux NSF Player executable..."
	$(CXX_LINUX) $^ -o $@ $(LDFLAGS_LINUX_SDL)
	@echo "Linux NSF Player build complete: $@"

$(BUILD_DIR_LINUX_NSF)/%.nsf.o: %.cpp
	@echo "Compiling $< for Linux NSF Player..."
	$(CXX_LINUX) $(CXXFLAGS_LINUX_SDL) -c $< -o $@

#
# Linux NSF Player debug build targets
#
$(BUILD_DIR_LINUX_NSF_DEBUG)/$(TARGET_LINUX_NSF_DEBUG): $(addprefix $(BUILD_DIR_LINUX_NSF_DEBUG)/,$(OBJS_LINUX_NSF_DEBUG))
	@echo "Linking Linux NSF Player debug executable..."
	$(CXX_LINUX) $^ -o $@ $(LDFLAGS_LINUX_SDL)
	@echo "Linux NSF Player debug build complete: $@"

$(BUILD_DIR_LINUX_NSF_DEBUG)/%.nsf.debug.o: %.cpp
	@echo "Compiling $< for Linux NSF Player debug..."
	$(CXX_LINUX) $(CXXFLAGS_LINUX_SDL_DEBUG) -c $< -o $@

#
# Windows NSF Player build targets
#
$(BUILD_DIR_WIN_NSF)/$(TARGET_WIN_NSF): $(addprefix $(BUILD_DIR_WIN_NSF)/,$(OBJS_WIN_NSF))
	@echo "Linking Windows NSF Player executable..."
	$(CXX_WIN) $^ -o $@ $(LDFLAGS_WIN_SDL)
	@echo "Windows NSF Player build complete: $@"

$(BUILD_DIR_WIN_NSF)/%.win.nsf.o: %.cpp
	@echo "Compiling $< for Windows NSF Player..."
	$(CXX_WIN) $(CXXFLAGS_WIN_SDL) -c $< -o $@

#
# Windows NSF Player debug build targets
#
$(BUILD_DIR_WIN_NSF_DEBUG)/$(TARGET_WIN_NSF_DEBUG): $(addprefix $(BUILD_DIR_WIN_NSF_DEBUG)/,$(OBJS_WIN_NSF_DEBUG))
	@echo "Linking Windows NSF Player debug executable..."
	$(CXX_WIN) $^ -o $@ $(LDFLAGS_WIN_SDL)
	@echo "Windows NSF Player debug build complete: $@"

$(BUILD_DIR_WIN_NSF_DEBUG)/%.win.nsf.debug.o: %.cpp
	@echo "Compiling $< for Windows NSF Player debug..."
	$(CXX_WIN) $(CXXFLAGS_WIN_SDL_DEBUG) -c $< -o $@

# Check dependencies target
.PHONY: check-deps
check-deps:
	@echo "Checking dependencies..."
	@echo "Linux SDL2:"; pkg-config --exists sdl2 && echo "  ✓ SDL2 found" || echo "  ✗ SDL2 not found - install libsdl2-dev"
	@echo "Linux Allegro:"; test -f /usr/lib/liballeg.so && echo "  ✓ Allegro 4 found" || echo "  ✗ Allegro 4 not found - install liballegro4-dev"
	@echo "Linux GTK4:"; pkg-config --exists gtk4 && echo "  ✓ GTK4 found" || echo "  ✗ GTK4 not found - install libgtk-4-dev"
	@echo "Windows SDL2:"; test -f /usr/x86_64-w64-mingw32/include/SDL2/SDL.h && echo "  ✓ MinGW SDL2 found" || echo "  ✗ MinGW SDL2 not found - install mingw64-SDL2-devel"
	@echo "Windows Allegro:"; test -f /usr/x86_64-w64-mingw32/lib/liballeg.a && echo "  ✓ MinGW Allegro 4 found" || echo "  ✗ MinGW Allegro 4 not found - install mingw64-allegro4"
	@echo "Windows GTK4:"; test -f /usr/x86_64-w64-mingw32/include/gtk-4.0/gtk/gtk.h && echo "  ✓ MinGW GTK4 found" || echo "  ✗ MinGW GTK4 not found - install mingw64-gtk4-devel mingw64-glib2-devel"
	@echo "DLL collect scripts:"; \
	test -f build/windows-sdl/collect_dlls.sh && echo "  ✓ SDL collect_dlls.sh found" || echo "  ✗ SDL collect_dlls.sh not found - create in build/windows-sdl/"; \
	test -f build/windows-allegro/collect_dlls.sh && echo "  ✓ Allegro collect_dlls.sh found" || echo "  ✗ Allegro collect_dlls.sh not found - create in build/windows-allegro/"

# Install dependencies (detect package manager)
.PHONY: install-deps
install-deps:
	@echo "Detecting package manager and installing dependencies..."
	@if command -v apt-get >/dev/null 2>&1; then \
		echo "Detected APT package manager (Debian/Ubuntu)"; \
		sudo apt-get update; \
		sudo apt-get install -y libsdl2-dev liballegro4-dev libgtk-4-dev pkg-config; \
		sudo apt-get install -y mingw-w64 || echo "MinGW may need manual installation"; \
	elif command -v yum >/dev/null 2>&1; then \
		echo "Detected YUM package manager (RHEL/CentOS/Fedora)"; \
		sudo yum update -y; \
		sudo yum install -y SDL2-devel allegro-devel gtk4-devel pkgconfig; \
		sudo yum install -y mingw64-gcc-c++ mingw64-SDL2-devel mingw64-allegro4-devel mingw64-gtk4-devel || echo "MinGW packages may need manual installation"; \
	elif command -v dnf >/dev/null 2>&1; then \
		echo "Detected DNF package manager (Fedora)"; \
		sudo dnf update -y; \
		sudo dnf install -y SDL2-devel allegro-devel gtk4-devel pkgconfig; \
		sudo dnf install -y mingw64-gcc-c++ mingw64-SDL2-devel mingw64-allegro4-devel mingw64-gtk4-devel || echo "MinGW packages may need manual installation"; \
	else \
		echo "Unknown package manager. Please install dependencies manually:"; \
		echo "  SDL2 development libraries"; \
		echo "  Allegro 4 development libraries"; \
		echo "  GTK4 development libraries"; \
		echo "  pkg-config"; \
		echo "  MinGW cross-compilation tools (optional, for Windows builds)"; \
	fi
	@echo "Note: MinGW SDL2, Allegro, and GTK4 libraries may need manual installation"

# Clean target
#
# WarpSNES: the same SDL front end with the SNES core (source/SNES), picked
# by -DWARPSNES (see source/Core.hpp). make linux-snes / windows-snes;
# for MS-DOS: make -C msdos snes
#
SNES_CORE_FILES = \
    source/SNES/WarpSNES.cpp \
    source/SNES/Cartridge.cpp \
    source/SNES/Bus.cpp \
    source/SNES/CPU65816.cpp \
    source/SNES/PPU.cpp \
    source/SNES/APU.cpp \
    source/SNES/SPCBus.cpp \
    source/SNES/SPC700.cpp \
    source/SNES/DSP.cpp \
    source/SNES/DSP1.cpp \
    source/SNES/SDD1.cpp \
    source/SNES/Cx4.cpp \
    source/SNES/SuperFX.cpp \
    source/SNES/SA1.cpp \
    source/SNES/NECDSP.cpp \
    source/SNES/SPC7110.cpp \
    source/SNES/OBC1.cpp \
    source/SNES/SRTC.cpp \
    source/SNES/SnesStats.cpp

SNES_SOURCE_FILES = $(SNES_CORE_FILES) \
    source/Configuration.cpp \
    source/helper.cpp \
    source/SDLMainWindow.cpp \
    source/SDLGui.cpp \
    source/SDLInput.cpp \
    source/Rewind.cpp \
    source/SDLCacheScaling.cpp \
    source/XBRZScaler.cpp \
    source/Emulation/ControllerSDL.cpp

BUILD_DIR_LINUX_SNES = $(BUILD_DIR)/linux-snes
BUILD_DIR_WIN_SNES = $(BUILD_DIR)/windows-snes
TARGET_LINUX_SNES = warpsnes-sdl
TARGET_WIN_SNES = warpsnes-sdl.exe
OBJS_LINUX_SNES = $(addprefix $(BUILD_DIR_LINUX_SNES)/,$(patsubst %.cpp,%.snes.o,$(SNES_SOURCE_FILES)))
OBJS_WIN_SNES = $(addprefix $(BUILD_DIR_WIN_SNES)/,$(patsubst %.cpp,%.win.snes.o,$(SNES_SOURCE_FILES)))
CXXFLAGS_LINUX_SNES = $(CXXFLAGS_LINUX_SDL) -O2 -DWARPSNES
CXXFLAGS_WIN_SNES = $(CXXFLAGS_WIN_SDL) -O2 -DWARPSNES

.PHONY: linux-snes windows-snes snes
linux-snes: $(BUILD_DIR_LINUX_SNES)/$(TARGET_LINUX_SNES)
snes: linux-snes
windows-snes: $(BUILD_DIR_WIN_SNES)/$(TARGET_WIN_SNES)
	@if [ -f build/windows-sdl/collect_dlls.sh ]; then \
		build/windows-sdl/collect_dlls.sh $< $(DLL_SOURCE_DIR) $(BUILD_DIR_WIN_SNES); fi

$(BUILD_DIR_LINUX_SNES)/$(TARGET_LINUX_SNES): $(OBJS_LINUX_SNES)
	$(CXX_LINUX) $^ -o $@ $(LDFLAGS_LINUX_SDL)
	@echo "Linux SNES build complete: $@"

$(BUILD_DIR_LINUX_SNES)/%.snes.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX_LINUX) $(CXXFLAGS_LINUX_SNES) -c $< -o $@

$(BUILD_DIR_WIN_SNES)/$(TARGET_WIN_SNES): $(OBJS_WIN_SNES)
	$(CXX_WIN) $^ -o $@ $(LDFLAGS_WIN_SDL)
	@echo "Windows SNES build complete: $@"

$(BUILD_DIR_WIN_SNES)/%.win.snes.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX_WIN) $(CXXFLAGS_WIN_SNES) -c $< -o $@

$(BUILD_DIR_LINUX_SNES)/source/SDLMainWindow.snes.o $(BUILD_DIR_WIN_SNES)/source/SDLMainWindow.win.snes.o: $(TITLE_STAMP)

.PHONY: clean
clean:
	@echo "Cleaning build files..."
	find $(BUILD_DIR) -type f -name "*.o" -delete 2>/dev/null || true
	find $(BUILD_DIR) -type f -name "*.exe" -delete 2>/dev/null || true
	find $(BUILD_DIR) -type f -name "*.dll" -delete 2>/dev/null || true
	rm -f $(BUILD_DIR_LINUX_SDL)/$(TARGET_LINUX_SDL) 2>/dev/null || true
	rm -f $(BUILD_DIR_LINUX_SDL_DEBUG)/$(TARGET_LINUX_SDL_DEBUG) 2>/dev/null || true
	rm -f $(BUILD_DIR_WIN_SDL)/$(TARGET_WIN_SDL) 2>/dev/null || true
	rm -f $(BUILD_DIR_WIN_SDL_DEBUG)/$(TARGET_WIN_SDL_DEBUG) 2>/dev/null || true
	rm -f $(BUILD_DIR_LINUX_ALLEGRO)/$(TARGET_LINUX_ALLEGRO) 2>/dev/null || true
	rm -f $(BUILD_DIR_LINUX_ALLEGRO_DEBUG)/$(TARGET_LINUX_ALLEGRO_DEBUG) 2>/dev/null || true
	rm -f $(BUILD_DIR_WIN_ALLEGRO)/$(TARGET_WIN_ALLEGRO) 2>/dev/null || true
	rm -f $(BUILD_DIR_WIN_ALLEGRO_DEBUG)/$(TARGET_WIN_ALLEGRO_DEBUG) 2>/dev/null || true
	rm -f $(BUILD_DIR_LINUX_GTK4)/$(TARGET_LINUX_GTK4) 2>/dev/null || true
	rm -f $(BUILD_DIR_WIN_GTK4)/$(TARGET_WIN_GTK4) 2>/dev/null || true
	rm -f $(BUILD_DIR_LINUX_GTK4_DEBUG)/$(TARGET_LINUX_GTK4_DEBUG) 2>/dev/null || true
	rm -f $(BUILD_DIR_WIN_GTK4_DEBUG)/$(TARGET_WIN_GTK4_DEBUG) 2>/dev/null || true
	rm -f $(BUILD_DIR_LINUX_NSF)/$(TARGET_LINUX_NSF) 2>/dev/null || true
	rm -f $(BUILD_DIR_WIN_NSF)/$(TARGET_WIN_NSF) 2>/dev/null || true
	rm -f $(BUILD_DIR_LINUX_NSF_DEBUG)/$(TARGET_LINUX_NSF_DEBUG) 2>/dev/null || true
	rm -f $(BUILD_DIR_WIN_NSF_DEBUG)/$(TARGET_WIN_NSF_DEBUG) 2>/dev/null || true
	rm -f $(BUILD_DIR_LINUX_SNES)/$(TARGET_LINUX_SNES) $(BUILD_DIR_WIN_SNES)/$(TARGET_WIN_SNES) 2>/dev/null || true

# MS-DOS SDL builds (msdos/Makefile: a DJGPP cross compiler on the PATH,
# otherwise Docker): warpnes.exe and warpsnes.exe in msdos/
.PHONY: dos dos-snes dos-dist dos-snes-dist
dos:
	$(MAKE) -C msdos
dos-snes:
	$(MAKE) -C msdos snes
dos-dist:
	$(MAKE) -C msdos dist
dos-snes-dist:
	$(MAKE) -C msdos snes-dist

# Test builds (quick compilation test)
.PHONY: test-builds
test-builds:
	@echo "Testing compilation for all platforms..."
	@echo "Testing Linux SDL build..."
	@$(MAKE) linux-sdl >/dev/null 2>&1 && echo "  ✓ Linux SDL builds successfully" || echo "  ✗ Linux SDL build failed"
	@echo "Testing Linux Allegro build..."
	@$(MAKE) linux-allegro >/dev/null 2>&1 && echo "  ✓ Linux Allegro builds successfully" || echo "  ✗ Linux Allegro build failed"
	@echo "Testing Linux GTK4 build..."
	@$(MAKE) linux-gtk4 >/dev/null 2>&1 && echo "  ✓ Linux GTK4 builds successfully" || echo "  ✗ Linux GTK4 build failed"
	@echo "Testing Linux NSF Player build..."
	@$(MAKE) linux-nsf >/dev/null 2>&1 && echo "  ✓ Linux NSF Player builds successfully" || echo "  ✗ Linux NSF Player build failed"
	@echo "Testing Windows SDL build..."
	@$(MAKE) windows-sdl >/dev/null 2>&1 && echo "  ✓ Windows SDL builds successfully" || echo "  ✗ Windows SDL build failed"
	@echo "Testing Windows Allegro build..."
	@$(MAKE) windows-allegro >/dev/null 2>&1 && echo "  ✓ Windows Allegro builds successfully" || echo "  ✗ Windows Allegro build failed"
	@echo "Testing Windows GTK4 build..."
	@$(MAKE) windows-gtk4 >/dev/null 2>&1 && echo "  ✓ Windows GTK4 builds successfully" || echo "  ✗ Windows GTK4 build failed"
	@echo "Testing Windows NSF Player build..."
	@$(MAKE) windows-nsf >/dev/null 2>&1 && echo "  ✓ Windows NSF Player builds successfully" || echo "  ✗ Windows NSF Player build failed"

# Debug what files the makefile thinks it should build
.PHONY: debug-files
debug-files:
	@echo "SDL Source Files:"
	@for file in $(SDL_SOURCE_FILES); do echo "  $file"; done
	@echo ""
	@echo "SDL Object Files (Linux):"
	@for file in $(OBJS_LINUX_SDL); do echo "  $file"; done
	@echo ""
	@echo "Allegro Source Files:"
	@for file in $(ALLEGRO_SOURCE_FILES); do echo "  $file"; done
	@echo ""
	@echo "Allegro Object Files (Linux):"
	@for file in $(OBJS_LINUX_ALLEGRO); do echo "  $file"; done
	@echo ""
	@echo "GTK4 Source Files:"
	@for file in $(GTK4_SOURCE_FILES); do echo "  $file"; done
	@echo ""
	@echo "GTK4 Object Files (Linux):"
	@for file in $(OBJS_LINUX_GTK4); do echo "  $file"; done
	@echo ""
	@echo "NSF Player Source Files:"
	@for file in $(NSF_SOURCE_FILES); do echo "  $file"; done
	@echo ""
	@echo "NSF Player Object Files (Linux):"
	@for file in $(OBJS_LINUX_NSF); do echo "  $file"; done

# Help target
.PHONY: help
help:
	@echo "Available targets:"
	@echo "  make               - Build warpnes for Linux with SDL, Allegro, GTK4, and NSF Player (default)"
	@echo "  make linux         - Build SDL, Allegro, GTK4, and NSF Player versions for Linux"
	@echo "  make windows       - Build SDL, GTK4, and NSF Player versions for Windows"
	@echo ""
	@echo "  make linux-sdl     - Build warpnes for Linux with SDL"
	@echo "  make linux-allegro - Build warpnes for Linux with Allegro"
	@echo "  make linux-gtk4    - Build warpnes for Linux with GTK4"
	@echo "  make linux-nsf     - Build NSF Player for Linux"
	@echo "  make windows-sdl   - Build warpnes for Windows with SDL (requires MinGW + DLLs)"
	@echo "  make windows-allegro - Build warpnes for Windows with Allegro (requires MinGW + DLLs)"
	@echo "  make windows-gtk4  - Build warpnes for Windows with GTK4 (requires MinGW + DLLs)"
	@echo "  make windows-nsf   - Build NSF Player for Windows (requires MinGW + DLLs)"
	@echo ""
	@echo "  make debug         - Build debug versions for all platforms"
	@echo "  make linux-sdl-debug     - Build Linux SDL with debug symbols"
	@echo "  make linux-allegro-debug - Build Linux Allegro with debug symbols"
	@echo "  make linux-gtk4-debug    - Build Linux GTK4 with debug symbols"
	@echo "  make linux-nsf-debug     - Build Linux NSF Player with debug symbols"
	@echo "  make windows-sdl-debug   - Build Windows SDL with debug symbols"
	@echo "  make windows-allegro-debug - Build Windows Allegro with debug symbols"
	@echo "  make windows-gtk4-debug  - Build Windows GTK4 with debug symbols"
	@echo "  make windows-nsf-debug   - Build Windows NSF Player with debug symbols"
	@echo ""
	@echo "WarpSNES (SNES emulator, SDL front end):"
	@echo "  make linux-snes    - Build WarpSNES for Linux -> build/linux-snes/warpsnes-sdl"
	@echo "  make snes          - Same as make linux-snes"
	@echo "  make windows-snes  - Build WarpSNES for Windows (MinGW) -> build/windows-snes/warpsnes-sdl.exe"
	@echo "  make dos-snes      - Build WarpSNES for MS-DOS -> msdos/warpsnes.exe"
	@echo "  make dos-snes-dist - MS-DOS WarpSNES folder to copy to a DOS machine -> msdos/build/dist/WARPSNES"
	@echo "  (Windows with MSVC: cmake -DWARPSNES=ON, see README.md)"
	@echo ""
	@echo "MS-DOS WarpNES (SDL):"
	@echo "  make dos           - Build WarpNES for MS-DOS -> msdos/warpnes.exe"
	@echo "  make dos-dist      - MS-DOS WarpNES folder -> msdos/build/dist/WARPNES"
	@echo ""
	@echo "  make check-deps    - Check for required dependencies"
	@echo "  make install-deps  - Install dependencies (Ubuntu/Debian)"
	@echo "  make test-builds   - Test compilation for all platforms"
	@echo "  make clean         - Remove all build files"
	@echo "  make collect-dlls-all - Collect all Windows DLLs"
	@echo "  make debug-files   - Show source and object file lists"
	@echo ""
	@echo "Note: Windows builds require MinGW cross-compilation setup"
	@echo "  - NSF Player uses SDL audio subsystem only (no video)"
