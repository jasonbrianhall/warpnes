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
#define APP_TITLE "WarpNES"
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
