# Builds the SDL version of WarpNES. Used by GitHub Actions for the MSVC
# Windows build (SDL2 from vcpkg, see vcpkg.json); works on Linux too.
# -DWARPSNES=ON builds WarpSNES (the SNES emulator, WarpSNES.exe) instead.
# The Makefile remains the way to build everything else (Allegro, GTK4,
# MinGW, NSF player); msdos/ has the DOS build.
cmake_minimum_required(VERSION 3.16)
project(warpnes CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Static MSVC runtime: WarpNES.exe needs no Visual C++ redistributable
# (pairs with the x64-windows-static vcpkg triplet, which links SDL2 in)
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

option(WARPSNES "Build WarpSNES (the SNES emulator) instead of WarpNES" OFF)

find_package(SDL2 CONFIG REQUIRED)

set(WARPNES_SOURCES
    source/Configuration.cpp
    source/Emulation/APU.cpp
    source/Emulation/PPU.cpp
    source/Zapper.cpp
    source/helper.cpp
    source/Emulation/WarpNES.cpp
    source/Emulation/GameGenie.cpp
    source/Emulation/AllegroMidi.cpp
    source/Emulation/Battery.cpp
    source/Emulation/Instructions.cpp
    source/Emulation/GxROM.cpp
    source/Emulation/UxROM.cpp
    source/Emulation/MMC1.cpp
    source/Emulation/MMC2.cpp
    source/Emulation/MMC3.cpp
    source/Emulation/MMC5.cpp
    source/Emulation/Mappers.cpp
    source/Emulation/Mapper40.cpp
    source/SDLMainWindow.cpp
    source/SDLGui.cpp
    source/SDLInput.cpp
    source/Rewind.cpp
    source/SDLCacheScaling.cpp
    source/XBRZScaler.cpp
    source/Emulation/ControllerSDL.cpp
)
# WarpSNES: the same front end with the SNES core (source/SNES)
set(WARPSNES_SOURCES
    source/SNES/WarpSNES.cpp
    source/SNES/Cartridge.cpp
    source/SNES/Bus.cpp
    source/SNES/CPU65816.cpp
    source/SNES/PPU.cpp
    source/SNES/APU.cpp
    source/SNES/SPCBus.cpp
    source/SNES/SPC700.cpp
    source/SNES/DSP.cpp
    source/SNES/DSP1.cpp
    source/SNES/SDD1.cpp
    source/SNES/Cx4.cpp
    source/SNES/SuperFX.cpp
    source/SNES/SA1.cpp
    source/SNES/NECDSP.cpp
    source/SNES/SPC7110.cpp
    source/SNES/OBC1.cpp
    source/SNES/SRTC.cpp
    source/SNES/SnesStats.cpp
    source/Configuration.cpp
    source/helper.cpp
    source/SDLMainWindow.cpp
    source/SDLGui.cpp
    source/SDLInput.cpp
    source/Rewind.cpp
    source/SDLCacheScaling.cpp
    source/XBRZScaler.cpp
    source/Emulation/ControllerSDL.cpp
)

if(WARPSNES)
    set(APP WarpSNES)
    set(APP_SOURCES ${WARPSNES_SOURCES})
else()
    set(APP WarpNES)
    set(APP_SOURCES ${WARPNES_SOURCES})
endif()
if(WIN32)
    list(APPEND APP_SOURCES res/warpnes.rc)
endif()

add_executable(${APP} WIN32 ${APP_SOURCES})
if(WARPSNES)
    target_compile_definitions(${APP} PRIVATE WARPSNES)
endif()
target_include_directories(${APP} PRIVATE source)
target_compile_definitions(${APP} PRIVATE SDL_BUILD)

if(WIN32)
    target_compile_definitions(${APP} PRIVATE WIN32 _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_WARNINGS NOMINMAX)
endif()
if(MSVC)
    # /utf-8: the sources are UTF-8; /MP: parallel compile
    target_compile_options(${APP} PRIVATE /utf-8 /MP /W1)
else()
    target_compile_options(${APP} PRIVATE -fpermissive -w)
endif()

if(TARGET SDL2::SDL2main)
    target_link_libraries(${APP} PRIVATE SDL2::SDL2main)
endif()
if(TARGET SDL2::SDL2-static)
    target_link_libraries(${APP} PRIVATE SDL2::SDL2-static)
else()
    target_link_libraries(${APP} PRIVATE SDL2::SDL2)
endif()
