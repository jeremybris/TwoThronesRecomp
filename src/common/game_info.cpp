#include <string>

#include <toml++/toml.hpp>

#include "app/app.h"
#include "core/log.h"
#include "mods.h"
#include "wide.h"

// menu.cpp: the recomp settings menu
void GamePad(int port, input::Pad& pad);
void MenuInit();
bool MenuMessage(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result);
void MenuUi(double fps);
void MenuWindow(void* hwnd);
extern uint32_t g_hud_opacity;  // hooks.cpp
extern bool g_skip_logos, g_skip_story_intro, g_show_fps;

// GameInfo::init. The version is version.txt's, which release.bat sets.
static void Init() {
    LOGR("Port: v" GAME_VERSION);
    MenuInit();
    mods::Init();
}

constinit const char* const mods::kOnAtFirst = "The Two Thrones Essential Fixes.jtmod";

// [mods] enabled in the settings file
static void LoadMods(const void* table) {
    mods::g_enabled = (*static_cast<const toml::table*>(table))["mods"]["enabled"].value_or(std::string(mods::kOnAtFirst));
}
static void SaveMods(void* table) {
    static_cast<toml::table*>(table)->insert_or_assign("mods", toml::table{{"enabled", mods::g_enabled}});
}

// the mods whose changes to scripts src/game/hooks.cpp makes too: what weapons take, and enemies cut apart
bool g_weapons_last = false;
bool g_dismember = false;
const mods::Game mods::kGame = {
    .name = "T2T",
    .archive = "pop3.bf",
    .natives = {{0x3207CBB5, 0xC93269E9B191E955, &g_weapons_last},   // unbreakable_weapons_T2T
                {0xB40000E5, 0xEDB7F88AC5D5C9A1, &g_weapons_last},
                {0x0900186A, 0x07474F611DCC7D6B, &g_dismember},   // RestoreEnemyDismemberment
                {0x09002507, 0x551F84DA9D4F662D, &g_dismember},
                {0x6603A3A5, 0xC5B93966878D7B9A, &g_dismember},
                {0x6603A833, 0xA182D5A9BDCB1AB6, &g_dismember},
                {0x820004D4, 0xC6A9A81026CC2810, &g_dismember},
                {0xA2000398, 0x83058CF0802CC066, &g_dismember},
                {0xA2000A48, 0xB6ACE23DFA74CDB6, &g_dismember}},
    .collections = {"The Two Thrones Essential Fixes"},
};

// what the runtime asks of the game; strings must be set, hooks may stay null
const app::GameInfo app::kGame = {
    .title = L"Prince of Persia: The Two Thrones",               // window and splash
    .short_title = L"Two Thrones",               // message boxes
    .name = L"TwoThrones",                      // window classes, crash dumps, handover event
    .log = "twothrones",                        // log file prefix
    .settings = "settings.toml",          // settings file beside the exe
    .splash = L"splash",                  // optional splash.png or splash.bmp beside the exe
    .missing = L"Put the game in the assets folder: its disc image (.iso), or default.xbe with its folders beside it.",
    .images = {{"default.xbe", "TwoThrones"}},  // each recompiled xbe and its exe, for title launches
    .options = {{"hold_to_skip", &extras::g_hold_to_skip, nullptr},
                {"fast_loading", &extras::g_fast_loading, nullptr},
                {"field_of_view", nullptr, &extras::g_fov},
                {"camera_speed_x", nullptr, &extras::g_speed_x},
                {"camera_speed_y", nullptr, &extras::g_speed_y},
                {"camera_invert_x", &extras::g_invert_x, nullptr},
                {"camera_invert_y", &extras::g_invert_y, nullptr},
                {"hud_layout", nullptr, &extras::g_hud_place},
                {"hud_size", nullptr, &extras::g_hud_size},
                {"hud_opacity", nullptr, &g_hud_opacity},
                {"skip_logos", &g_skip_logos, nullptr},
                {"skip_story_intro", &g_skip_story_intro, nullptr},
                {"show_fps", &g_show_fps, nullptr}},                        // game settings kept in the settings file
    .load = LoadMods,                     // reads more from the settings file's toml::table
    .save = SaveMods,                     // writes more into it
    .init = Init,                      // after the settings load, before the window and boot
    .loaded = nullptr,                    // image in memory, before its entry point runs
    .window = MenuWindow,                    // the game window is up
    .message = MenuMessage,                   // window messages first; true takes one
    .ui = MenuUi,                        // ImGui drawing each frame
    .pad = GamePad,                   // keyboard and the test input script on port 0
    .rumble = nullptr,                    // changes a rumble before it is set
};

