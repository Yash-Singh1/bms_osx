#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>
#include "include/bms_host.h"

extern "C" int LauncherMain(int argc, char** argv);

int main(int argc, char** argv) {
    if(chdir("/data")) {
        std::fprintf(stderr, "Mount the game tree at /data before starting Black Mesa.\n");
        return 1;
    }
    bms_host_event(BMS_BOOT, 0);
    const auto* language = std::getenv("BMS_LANGUAGE");
    const bool  russian  = language && !std::strcmp(language, "ru");
    const bool  blue     = (argc > 1 && !std::strcmp(argv[1], "bshift")) || !access("/data/bshift/gameinfo.txt", R_OK);

    char  program[]  = "/data/bms";
    char  game[]     = "-game";
    char  base[]     = "bms";
    char  mod[]      = "bshift";
    char  option[]   = "-language";
    char  ru[]       = "russian";
    char  en[]       = "english";
    char  menu[]     = "-oldgameui";
    char  window[]   = "-windowed";
    char  width[]    = "-w";
    char  height[]   = "-h";
    char  w[5]       = {};
    char  h[5]       = {};
    char  shaders[]  = "-shadersondemand";
    char  noTv[]     = "-nohltv";
    char  lan[]      = "+sv_lan";
    char  yes[]      = "1";
    char  console[]  = "-console";
    char  map[]      = "+map";
    char  backdrop[] = "-forcestartupmenu";
    char  threads[]  = "-threads";
    char  workers[3] = {};
    char* args[23]   = {program, game, blue ? mod : base, option, russian ? ru : en, menu, window, width, w, height, h, noTv, shaders, lan, yes};
    int   count      = 16;
    int   pixelsX    = {};
    int   pixelsY    = {};
    bms_video_size(&pixelsX, &pixelsY);
    std::snprintf(w, sizeof(w), "%d", pixelsX);
    std::snprintf(h, sizeof(h), "%d", pixelsY);
    if(const auto* text = std::getenv("BMS_WORKERS")) {
        const auto n = std::strtoul(text, nullptr, 10);
        if(n > 0 && n <= 10) {
            std::snprintf(workers, sizeof(workers), "%u", unsigned(n));
            args[count++] = threads;
            args[count++] = workers;
        }
    }

    // console mode avoids loading a background BSP while testing the UI.
    if(!access("/saves/bms_console", R_OK) || (argc > 1 && !std::strcmp(argv[argc - 1], console))) {
        args[count++] = console;
    }
    if(!access("/saves/bms_background", R_OK)) {
        args[count++] = backdrop;
    }
    auto* level = argc > 2 && !std::strcmp(argv[argc - 2], map) ? argv[argc - 1] : std::getenv("BMS_MAP");
    if(level) {
        if(!*level || std::strlen(level) > 96 || level[std::strspn(level, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")]) {
            std::fprintf(stderr, "Expected a map name without a path or extension.\n");
            return 1;
        }
        args[count++] = map;
        args[count++] = level;
    }
    return LauncherMain(count, args);
}
