/**
 * @file
 * @brief defines program constants
 */
#ifndef CONSTANTS_HPP
#define CONSTANTS_HPP

/**
 * Application title (the window's); the Makefile's TITLE=... sets another.
 */
#ifndef APP_TITLE
#ifdef WARPSNES
#define APP_TITLE "WarpSNES"
#else
#define APP_TITLE "WarpNES"
#endif
#endif

/**
 * Settings file (in the user data folder); the SNES build keeps its own.
 */
#ifdef WARPSNES
#define SETTINGS_FILE "warpsnes.ini"
#else
#define SETTINGS_FILE "warpnes.ini"
#endif

/**
 * Configuration file name.
 */
#define CONFIG_FILE_NAME "smbc.conf"

/**
 * Width of the virtual screen.
 */
#define RENDER_WIDTH 256

/**
 * Height of the virtual screen.
 */
#define RENDER_HEIGHT 240

/**
 * MilliSeconds per second
 */
#define MS_PER_SEC 1000

#endif // CONSTANTS_HPP
