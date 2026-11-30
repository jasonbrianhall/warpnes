#ifndef USER_DATA_HPP
#define USER_DATA_HPP

// Where settings, save states, battery saves and Game Genie codes live:
//   Linux/Unix: $XDG_CONFIG_HOME/warpnes, or ~/.config/warpnes
//   Windows:    %APPDATA%\WarpNES
//   MS-DOS:     the folder WARPNES was started from (call userDataDir()
//               first thing in main: the game browser changes folders)
// userDataPath("foo.ini") gives the full path of foo.ini there. Absolute
// paths are returned as they are. The first time a file is asked for, a
// copy left in the current folder by an older version is copied over.

#include <cstdio>
#include <cstdlib>
#include <string>

#if defined(__DJGPP__)
#include <unistd.h>
#elif defined(_WIN32)
#include <direct.h>
#elif !defined(__DJGPP__)
#include <sys/stat.h>
#include <sys/types.h>
#endif

inline const std::string& userDataDir()
{
    static std::string dir;
    static bool done = false;
    if (done) return dir;
    done = true;
#if defined(__DJGPP__)
    char cwd[260];
    if (getcwd(cwd, sizeof(cwd))) {
        dir = cwd;
        if (!dir.empty() && dir.back() != '/' && dir.back() != '\\') dir += "/";
    }
#elif defined(_WIN32)
    const char* appdata = getenv("APPDATA");
    if (appdata && *appdata) {
        dir = std::string(appdata) + "\\WarpNES";
        _mkdir(dir.c_str());
        dir += "\\";
    }
#else
    std::string base;
    const char* xdg = getenv("XDG_CONFIG_HOME");
    const char* home = getenv("HOME");
    if (xdg && *xdg) base = xdg;
    else if (home && *home) { base = std::string(home) + "/.config"; mkdir(base.c_str(), 0755); }
    if (!base.empty()) {
        dir = base + "/warpnes";
        mkdir(dir.c_str(), 0755);
        dir += "/";
    }
#endif
    if (!dir.empty()) printf("Settings and saves: %s\n", dir.c_str());
    return dir;
}

inline bool userDataIsAbsolute(const std::string& p)
{
    if (p.empty()) return false;
    if (p[0] == '/' || p[0] == '\\') return true;
    return p.size() > 1 && p[1] == ':';   // C:\...
}

inline std::string userDataPath(const std::string& name)
{
    const std::string& dir = userDataDir();
    if (dir.empty() || userDataIsAbsolute(name)) return name;
    std::string path = dir + name;

    // Move over a file an older version left in the current folder
    FILE* f = fopen(path.c_str(), "rb");
    if (f) { fclose(f); return path; }
    FILE* old = fopen(name.c_str(), "rb");
    if (old) {
        FILE* out = fopen(path.c_str(), "wb");
        if (out) {
            char buf[8192];
            size_t n;
            while ((n = fread(buf, 1, sizeof(buf), old)) > 0) fwrite(buf, 1, n, out);
            fclose(out);
        }
        fclose(old);
    }
    return path;
}

#endif // USER_DATA_HPP
