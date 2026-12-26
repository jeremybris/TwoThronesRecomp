// The recomp settings menu: an overlay over the game, opened with F1 or Back + Start on the controller.
//
// It changes the host's settings (app::Settings, kept in settings.toml beside the exe) and the game's own options
// below. While it is open the game gets no controller input.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/uio.h>
#include <unistd.h>

#include "core/linux_compat.h"
#endif

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cfloat>
#include <cstdlib>
#include <string>
#include <vector>

#include <imgui.h>

#include "app/app.h"
#include "mods.h"
#include "wide.h"
#include "core/input.h"
#include "core/log.h"
#include "gpu/backend.h"
#include "kernel/kernel.h"
#include "xdk/d3d8.h"

void KeyboardPad(int port, input::Pad& pad);  // keyboard.cpp

// kept in the settings file through GameInfo::options
bool g_skip_logos = true;         // the publisher logo reel at startup
bool g_skip_story_intro = false;  // the story movie after New Game
bool g_show_fps = false;
extern uint32_t g_hud_opacity;  // hooks.cpp


namespace {

std::atomic<bool> g_open{false};
std::atomic<bool> g_options_page{false};  // the game's Options page is the menu page on top

// guest memory the host can read, so a pointer the game has not set yet cannot fault
#ifndef _WIN32
// Linux: the kernel copies the bytes for us, and says so when it cannot
bool Readable(uint32_t va, uint32_t size) {
    uint8_t copy[64];
    if (va < 0x10000 || size > sizeof(copy)) return false;
    iovec to{copy, size};
    iovec from{kernel::g_base + va, size};
    return process_vm_readv(getpid(), &to, 1, &from, 1, 0) == ssize_t(size);
}
#else
bool Readable(uint32_t va, uint32_t size) {
    MEMORY_BASIC_INFORMATION mi;
    if (va < 0x10000 || !VirtualQuery(kernel::g_base + va, &mi, sizeof(mi))) return false;
    if (mi.State != MEM_COMMIT || (mi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
    return static_cast<uint8_t*>(mi.BaseAddress) + mi.RegionSize >= kernel::g_base + va + size;
}
#endif

// The game's menus ("Magma") keep a stack of open pages: 8 byte entries, begin and end at +0x14 and +0x18 of the
// menu object at 0x5AF540 (the game's own Back at 0x191A0 pops it). An entry's second word carries the top 16 bits
// of the page name's hash; "P_Options" hashes to 0x9AB9....
bool OptionsPageUp() {
    constexpr uint32_t kMenu = 0x5AF540, kOptionsHash = 0x9AB9;
    if (!kernel::g_base || !Readable(kMenu, 4)) return false;
    uint32_t menu = kernel::R32(kMenu);
    if (!Readable(menu + 0x14, 8)) return false;
    uint32_t begin = kernel::R32(menu + 0x14), end = kernel::R32(menu + 0x18);
    if (end <= begin || end - begin > 8 * 64 || !Readable(end - 8, 8)) return false;
    return kernel::R32(end - 4) >> 16 == kOptionsHash;
}
std::atomic<bool> g_appearing{false};
const auto g_started = GetTickCount64();

constexpr uint16_t kStart = 0x10, kBack = 0x20;
constexpr int kY = 3;  // input::Pad::analog

ImFont* g_prompt_font = nullptr;  // a serif face for the Options page prompt, null: ImGui's own
constexpr float kPromptFontPixels = 48;

// "Y  RECOMP SETTINGS" on the Options page's button line, between the game's Back and Select prompts
void DrawOptionsPrompt() {
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    ImFont* font = g_prompt_font ? g_prompt_font : ImGui::GetFont();
    float h = io.DisplaySize.y;
    float big = h * 0.050f, low = h * 0.039f;  // the game's low capitals: first letters taller
    struct Part {
        const char* text;
        bool tall;
    };
    const Part parts[] = {{"R", true}, {"ECOMP ", false}, {"S", true}, {"ETTINGS", false}};
    float text_w = 0;
    for (const Part& p : parts) text_w += font->CalcTextSizeA(p.tall ? big : low, FLT_MAX, 0, p.text).x;
    float r = h * 0.021f, gap = h * 0.014f;
    float x = (io.DisplaySize.x - (2 * r + gap + text_w)) * 0.5f, base = h * (429.0f / 480.0f);
    // the Y button as the console draws it: a dark disc with a yellow letter
    ImVec2 c{x + r, base - big * 0.36f};
    dl->AddCircleFilled(c, r, IM_COL32(40, 36, 20, 235), 32);
    dl->AddCircle(c, r, IM_COL32(236, 200, 40, 255), 32, h * 0.004f);
    ImVec2 ys = font->CalcTextSizeA(low, FLT_MAX, 0, "Y");
    dl->AddText(font, low, {c.x - ys.x * 0.5f, c.y - ys.y * 0.5f}, IM_COL32(244, 210, 50, 255), "Y");
    x += 2 * r + gap;
    for (const Part& p : parts) {
        float size = p.tall ? big : low;
        ImVec2 at{x, base - size * 0.80f};
        dl->AddText(font, size, {at.x + h * 0.003f, at.y + h * 0.003f}, IM_COL32(0, 0, 0, 200), p.text);
        dl->AddText(font, size, at, IM_COL32(214, 212, 204, 255), p.text);
        x += font->CalcTextSizeA(size, FLT_MAX, 0, p.text).x;
    }
}

struct Res {
    uint32_t w, h;
};

// the monitor's modes from 640x480 up, each size once, largest first
const std::vector<Res>& Resolutions() {
    static const std::vector<Res> list = [] {
        std::vector<Res> v;
#ifdef _WIN32
        MONITORINFOEXW mi{};
        mi.cbSize = sizeof(mi);
        GetMonitorInfoW(MonitorFromWindow(static_cast<HWND>(app::Window()), MONITOR_DEFAULTTOPRIMARY), &mi);
        DEVMODEW dm{};
        dm.dmSize = sizeof(dm);
        for (DWORD i = 0; EnumDisplaySettingsW(mi.szDevice, i, &dm); i++) {
            Res r{dm.dmPelsWidth, dm.dmPelsHeight};
#else
        // Linux: the display's modes as SDL lists them
        for (const app::Mode& m : app::DisplayModes()) {
            Res r{m.width, m.height};
#endif
            if (r.w < 640 || r.h < 480) continue;
            bool seen = false;
            for (const Res& o : v) seen |= o.w == r.w && o.h == r.h;
            if (!seen) v.push_back(r);
        }
        std::sort(v.begin(), v.end(), [](const Res& a, const Res& b) { return a.w != b.w ? a.w > b.w : a.h > b.h; });
        return v;
    }();
    return list;
}

bool quit_asked = false;  // Quit Game was pressed and waits for its answer
bool quit_focus = false;  // the answer's buttons have just appeared

void Toggle() {
    bool open = !g_open.load();
    quit_asked = false;
    g_open = open;
    if (open) g_appearing = true;
    else app::Save();
}

// a combo over fixed values; true when the value changed
bool ValueCombo(const char* label, uint32_t& value, const uint32_t* values, const char* const* names, int count) {
    int at = 0;
    for (int i = 0; i < count; i++)
        if (values[i] == value) at = i;
    if (!ImGui::Combo(label, &at, names, count)) return false;
    value = values[at];
    return true;
}

void DrawMenu(double fps) {
    app::Settings& s = app::Get();
    bool changed = false, display = false;
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos({io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f}, ImGuiCond_Appearing, {0.5f, 0.5f});
    ImGui::SetNextWindowSize({520, 0}, ImGuiCond_Appearing);
    if (g_appearing.exchange(false)) ImGui::SetNextWindowFocus();
    bool open = true;
    if (!ImGui::Begin("Recomp Settings", &open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::End();
        return;
    }

    // the default font is made for a 720 line screen
    ImGui::SetWindowFontScale(std::clamp(io.DisplaySize.y / 720.0f, 1.0f, 3.0f));

    static const char* const kTabs[] = {"Picture", "Graphics", "Camera, HUD", "Game", "Mods"};
    const uint32_t page = extras::PanelTabs(kTabs, 5, ImGui::GetFontSize() * 40);
    if (page == 0) {
        ImGui::SeparatorText("Display");
        {
            const char* modes[] = {"Fullscreen", "Borderless", "Windowed"};
            int mode = int(s.display_mode);
            if (ImGui::Combo("Display mode", &mode, modes, 3)) {
                s.display_mode = app::DisplayMode(mode);
                display = true;
            }
            const std::vector<Res>& list = Resolutions();
            char now[48];
            if (s.width && s.height) snprintf(now, sizeof(now), "%u x %u", s.width, s.height);
            else snprintf(now, sizeof(now), "Desktop (%u x %u)", app::Desktop().width, app::Desktop().height);
            if (ImGui::BeginCombo("Resolution", now)) {
                if (ImGui::Selectable("Desktop", !s.width)) {
                    s.width = s.height = 0;
                    display = true;
                }
                for (const Res& r : list) {
                    char name[32];
                    snprintf(name, sizeof(name), "%u x %u", r.w, r.h);
                    if (ImGui::Selectable(name, s.width == r.w && s.height == r.h)) {
                        s.width = r.w;
                        s.height = r.h;
                        display = true;
                    }
                }
                ImGui::EndCombo();
            }
            const uint32_t wide_values[] = {0, 1, 2};
            const char* wide_names[] = {"Auto (fills the screen)", "Widescreen 16:9", "Standard 4:3"};
            static const uint32_t wide_at_start = s.widescreen;
            changed |= ValueCombo("Aspect ratio", s.widescreen, wide_values, wide_names, 3);
            if (s.widescreen != wide_at_start) ImGui::TextDisabled("Aspect ratio changes apply the next time the game starts.");
        }
        ImGui::SeparatorText("HDR");
        {
            changed |= ImGui::Checkbox("HDR output", &s.hdr);
            int state = gpu::g_hdr_state.load();
            if (s.hdr && state == gpu::kHdrNoDisplay) {
                ImGui::TextDisabled("Waiting for HDR: turn on \"Use HDR\" for this display in Windows display settings.");
            } else if (s.hdr && state == gpu::kHdrOn) {
                if (int peak = gpu::g_hdr_display_peak.load()) ImGui::TextDisabled("HDR is on. This display reports a peak of %d nits.", peak);
                else ImGui::TextDisabled("HDR is on.");
            } else if (s.hdr) {
                ImGui::TextDisabled("HDR output needs the Direct3D 12 renderer.");
            }
            // sliders write the setting while dragged and the file once let go
            ImGui::BeginDisabled(!s.hdr);
            int paper = int(s.hdr_paper_white), peak = int(s.hdr_peak);
            if (ImGui::SliderInt("Paper white", &paper, 80, 500, "%d nits", ImGuiSliderFlags_AlwaysClamp)) s.hdr_paper_white = uint32_t(paper);
            changed |= ImGui::IsItemDeactivatedAfterEdit();
            if (ImGui::SliderInt("Peak brightness", &peak, 400, 4000, "%d nits", ImGuiSliderFlags_AlwaysClamp)) s.hdr_peak = uint32_t(peak);
            changed |= ImGui::IsItemDeactivatedAfterEdit();
            ImGui::EndDisabled();
        }
    } else if (page == 1) {
        ImGui::SeparatorText("Graphics");
        {
            changed |= extras::RendererRow();
            const uint32_t scale_values[] = {50, 75, 100, 150, 200};
            const char* scale_names[] = {"50%", "75%", "100% (output resolution)", "150%", "200%"};
            changed |= ValueCombo("Render resolution", s.render_percent, scale_values, scale_names, 5);
            const uint32_t aniso_values[] = {0, 2, 4, 8, 16};
            const char* aniso_names[] = {"As the game asks", "2x", "4x", "8x", "16x"};
            changed |= ValueCombo("Anisotropic filtering", s.aniso, aniso_values, aniso_names, 5);
            // the game's own bloom: its passes drawn at the console's 640x480, or at 2 or 4 times that
            const uint32_t bloom_values[] = {0, 1, 2, 3};
            const char* bloom_names[] = {"Off", "Original", "High", "Very High"};
            changed |= ValueCombo("Bloom", s.bloom, bloom_values, bloom_names, 4);
            // the game lays a blurred copy of the picture over itself; off leaves that draw out
            changed |= ImGui::Checkbox("Soft focus", &s.soft_focus);
            // the game's gamma ramp: the console darkened the shadows on the way to the television
            changed |= ImGui::Checkbox("Console contrast", &s.console_contrast);
            ImGui::TextDisabled(s.console_contrast ? "As the console showed it: deep shadows that can hide dark things."
                                                   : "The picture as the game drew it.");
            changed |= ImGui::Checkbox("VSync", &s.vsync);
            const uint32_t fps_values[] = {30, 60, 120, 144, app::kFpsCapRefresh, 0};
            const char* fps_names[] = {"30 (as the console)", "60", "120", "144", "Monitor refresh rate", "Unlimited"};
            changed |= ValueCombo("Frame rate limit", s.fps_cap, fps_values, fps_names, 6);
            // shown only with POP3_FIXED_STEP: the game's speed is then tied to the rate the game asks for
            if (uint32_t rate = app::TitleRate()) ImGui::TextDisabled("The game runs at %u; a higher limit changes nothing.", rate);
            // the checkbox keeps the rate on screen during play; the menu itself always shows the rate right now
            changed |= ImGui::Checkbox("Show frame rate", &g_show_fps);
            ImGui::SameLine();
            ImGui::TextDisabled("(now: %.0f fps)", fps);
        }
    } else if (page == 2) {
        ImGui::SeparatorText("Camera");
        changed |= extras::CameraRows();
        ImGui::SeparatorText("HUD");
        changed |= extras::HudRows();
        // in steps of 5%, so that a controller crosses it quickly
        int opacity = int(std::min(g_hud_opacity, 100u)) / 5;
        char text[16];
        snprintf(text, sizeof(text), "%d%%%%", opacity * 5);
        if (ImGui::SliderInt("HUD opacity", &opacity, 0, 20, text, ImGuiSliderFlags_NoInput)) {
            g_hud_opacity = uint32_t(std::clamp(opacity, 0, 20) * 5);
            changed = true;
        }
    } else if (page == 4) {
        ImGui::SeparatorText("Mods");
        changed |= mods::Page(ImGui::GetFontSize() * 40);
    } else {
        ImGui::SeparatorText("Language");
        {
            // the console's language, which the game reads at boot; one the game has no files for stays in the list as a
            // placeholder and plays in English
            static const uint32_t language_at_start = s.language;
            static std::string names[app::kLanguageCount];
            const char* shown[app::kLanguageCount];
            for (uint32_t i = 0; i < app::kLanguageCount; i++) {
                const app::Language& l = app::kLanguages[i];
                if (names[i].empty()) names[i] = l.in_game ? l.name : std::string(l.name) + " (not in this game)";
                shown[i] = names[i].c_str();
            }
            int at = int(s.language < app::kLanguageCount ? s.language : 0);
            if (ImGui::Combo("Game language", &at, shown, int(app::kLanguageCount), int(app::kLanguageCount))) {
                s.language = uint32_t(at);
                changed = true;
            }
            if (!app::kLanguages[s.language].in_game) ImGui::TextDisabled("The game has no files for this language: it plays in English.");
            else if (s.language != language_at_start) ImGui::TextDisabled("Language changes apply the next time the game starts.");
        }
        ImGui::SeparatorText("Movies");
        {
            changed |= extras::FilmRows();
            static const bool logos_at_start = g_skip_logos, intro_at_start = g_skip_story_intro;
            changed |= ImGui::Checkbox("Skip startup logos", &g_skip_logos);
            changed |= ImGui::Checkbox("Skip story intro after New Game", &g_skip_story_intro);
            if (g_skip_logos != logos_at_start || g_skip_story_intro != intro_at_start)
                ImGui::TextDisabled("Movie changes apply the next time the game starts.");
        }
    }

    ImGui::Separator();
    if (ImGui::Button("Close")) open = false;
    ImGui::SameLine();
    // every setting of this menu as a first install has it; the ones the menu does not show stay
    static bool test_default = std::getenv("POP3_MENU_DEFAULT") != nullptr;  // test aid: pressed once, a second in
    bool test_press = test_default && GetTickCount64() - g_started > 15000;
    if (test_press) test_default = false;
    if (ImGui::Button("Default") || test_press) {
        const app::Settings d;
        s.display_mode = d.display_mode;
        s.width = d.width;
        s.height = d.height;
        s.widescreen = d.widescreen;
        s.render_percent = d.render_percent;
        s.aniso = d.aniso;
        s.bloom = d.bloom;
        s.soft_focus = d.soft_focus;
        s.console_contrast = d.console_contrast;
        s.vsync = d.vsync;
        s.fps_cap = d.fps_cap;
        s.hdr = d.hdr;
        s.hdr_paper_white = d.hdr_paper_white;
        s.hdr_peak = d.hdr_peak;
        g_show_fps = false;
        g_hud_opacity = 100;
        extras::Defaults();
        mods::g_enabled = mods::kOnAtFirst;
        g_skip_logos = true;
        g_skip_story_intro = false;
        display = true;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Sets every setting here back to what a new install has.");
    ImGui::SameLine();
    // Quit Game asks once more; the window closes as it does from its own close button
    if (!quit_asked) {
        if (ImGui::Button("Quit Game")) quit_asked = quit_focus = true;
    } else {
        ImGui::TextUnformatted("Quit to the desktop? Unsaved progress is lost.");
        ImGui::SameLine();
        if (ImGui::Button("Yes, quit")) PostMessageW(static_cast<HWND>(app::Window()), WM_CLOSE, 0, 0);
        ImGui::SameLine();
        // the answer starts on No, so a second press of the same button does not quit
        if (quit_focus) ImGui::SetKeyboardFocusHere();
        quit_focus = false;
        if (ImGui::Button("No")) quit_asked = false;
    }
    ImGui::TextDisabled("LB / RB: page   B: close   F1, Back + Start or Y on the Options screen: open");
    ImGui::End();

    if (extras::PanelClosed()) open = false;
    if (display) app::ApplyDisplay();
    if (changed || display) app::Save();
    if (!open) Toggle();
}

}  // namespace

// GameInfo::init: after the settings load, before boot
void MenuInit() {
    if (std::getenv("POP3_MENU_OPEN")) Toggle();  // test aid: the menu is up from the first frame
    // bink.cpp reads the list when the first movie plays; a list set by hand wins
    if (std::getenv("XBE_SKIP_MOVIES")) return;
    std::string list;
    if (g_skip_logos) list = "LOGORP";
    if (g_skip_story_intro) list += list.empty() ? "P3C_010" : ",P3C_010";
#ifdef _WIN32
    _putenv_s("XBE_SKIP_MOVIES", list.empty() ? "none" : list.c_str());
#else
    setenv("XBE_SKIP_MOVIES", list.empty() ? "none" : list.c_str(), 1);
#endif
}

// GameInfo::window: the game window is up and ImGui has its context, before the renderer builds the font texture
#ifndef _WIN32
// Linux: a serif font where the common distributions keep one
void MenuWindow(void*) {
    for (const char* path : {"/usr/share/fonts/truetype/liberation/LiberationSerif-Regular.ttf",
                             "/usr/share/fonts/liberation-serif/LiberationSerif-Regular.ttf",
                             "/usr/share/fonts/liberation/LiberationSerif-Regular.ttf",
                             "/usr/share/fonts/truetype/dejavu/DejaVuSerif.ttf", "/usr/share/fonts/dejavu/DejaVuSerif.ttf",
                             "/usr/share/fonts/TTF/DejaVuSerif.ttf", "/usr/share/fonts/gnu-free/FreeSerif.ttf",
                             "/usr/share/fonts/truetype/freefont/FreeSerif.ttf"}) {
        if (FILE* f = std::fopen(path, "rb")) std::fclose(f);
        else continue;
        ImGuiIO& io = ImGui::GetIO();
        if (io.Fonts->Fonts.empty()) io.Fonts->AddFontDefault();  // stays the menu's font
        g_prompt_font = io.Fonts->AddFontFromFileTTF(path, kPromptFontPixels);
        if (g_prompt_font) return;
    }
}
#else
void MenuWindow(void*) {
    wchar_t dir[MAX_PATH];
    if (!GetWindowsDirectoryW(dir, MAX_PATH)) return;
    for (const wchar_t* name : {L"pala.ttf", L"georgia.ttf", L"times.ttf"}) {
        std::wstring wide = std::wstring(dir) + L"\\Fonts\\" + name;
        if (GetFileAttributesW(wide.c_str()) == INVALID_FILE_ATTRIBUTES) continue;
        std::string path(wide.begin(), wide.end());  // the Windows folder's path is ASCII
        ImGuiIO& io = ImGui::GetIO();
        if (io.Fonts->Fonts.empty()) io.Fonts->AddFontDefault();  // stays the menu's font
        g_prompt_font = io.Fonts->AddFontFromFileTTF(path.c_str(), kPromptFontPixels);
        if (g_prompt_font) return;
    }
}
#endif

// GameInfo::message, window thread
bool MenuMessage(void*, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result) {
    if (msg != WM_KEYDOWN || wp != VK_F1 || (lp & (1 << 30))) return false;  // bit 30: the key was already down
    Toggle();
    *result = 0;
    return true;
}

// GameInfo::ui: inside the ImGui frame
void MenuUi(double fps) {
    extras::WideFrame(app::Get().widescreen == 0);
    // the game lays its flat 2D out for 16:9 by itself: on another shape it is narrowed, or widened, from there
    d3d::State().squeeze_x = app::Widescreen() ? (4.0f / 3.0f) / extras::Wider() : 1.0f;
    extras::DrawPrompt();
    g_options_page = OptionsPageUp();
    ImGuiIO& io = ImGui::GetIO();
    bool open = g_open.load();
    io.MouseDrawCursor = open;
    if (open) DrawMenu(fps);
    else if (g_options_page.load()) DrawOptionsPrompt();
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    if (g_show_fps) {
        char text[32];
        snprintf(text, sizeof(text), "%.0f fps", fps);
        dl->AddText({io.DisplaySize.x - 80, 8}, IM_COL32(255, 255, 255, 220), text);
    }
    // a reminder of the key for the first seconds of a run
    if (!open && GetTickCount64() - g_started < 12000)
        dl->AddText({12, io.DisplaySize.y - 28}, IM_COL32(255, 255, 255, 200), "F1 or Back + Start: Recomp Settings");
}

// GameInfo::pad: the keyboard and test script, then the menu's own use of the controller
void GamePad(int port, input::Pad& pad) {
    KeyboardPad(port, pad);
    extras::ScriptPad(port, pad);
    if (port != 0) return;
    static bool held = false, y_held = false;
    bool both = (pad.buttons & (kStart | kBack)) == (kStart | kBack);
    if (both && !held) Toggle();
    held = both;
    // Y on the game's Options page opens the menu; the game has no use for Y there
    bool y = pad.analog[kY] > 0x40;
    bool y_opens = y && !y_held && g_options_page.load() && !g_open.load();
    if (y_opens) Toggle();
    y_held = y;
    if (g_open.load()) extras::PanelPad(pad);
    extras::Pad(port, pad);
    // and after the menu has closed until every button is let go: the press that closed it is not one for the game
    static bool settle = false;
    bool pressed = pad.buttons != 0;
    for (uint8_t v : pad.analog) pressed |= v > 0x40;
    if (g_open.load() || both || y_opens) settle = true;
    else if (!pressed) settle = false;
    if (settle) {
        bool connected = pad.connected;
        pad = input::Pad{};
        pad.connected = connected;
    }
}
