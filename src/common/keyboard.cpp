// Keyboard as the controller on port 0, and a timed input script for unattended test runs.
//
// Keys (while the game window has focus):
//   W A S D        left stick            arrows      d-pad
//   I J K L        right stick (camera)  Enter       Start
//   Space          A                     Backspace   Back
//   E              B                     Left Shift  left trigger
//   Q              X                     Left Ctrl   right trigger
//   R              Y                     F / G       White / Black
//   Z / C          left / right stick click
//
// Script: set POP3_INPUT_SCRIPT to a text file of lines "<from seconds> <to seconds> <input>", where input is one of
// a b x y black white lt rt up down left right start back l3 r3 lx- lx+ ly- ly+ rx- rx+ ry- ry+. Times count from the
// first poll of the pad. Lines starting with # are skipped. The input "capture" saves the frame shown at <from> under
// XBE_CAPTURE_DIR (as F3 does), once.
#ifdef _WIN32
#include <windows.h>
#else
#include "core/linux_compat.h"
#endif

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "app/app.h"
#include "core/input.h"
#include "gpu/backend.h"

namespace {

enum : uint16_t { kUp = 1, kDown = 2, kLeft = 4, kRight = 8, kStart = 0x10, kBack = 0x20, kL3 = 0x40, kR3 = 0x80 };
enum { kA, kB, kX, kY, kBlack, kWhite, kLt, kRt };

struct Input {
    const char* name;
    uint16_t button;  // digital mask, or 0
    int analog;       // analog index, or -1
    int axis;         // 0 none, 1 lx, 2 ly, 3 rx, 4 ry
    int sign;
    int key;          // virtual key, or 0
};

const Input kInputs[] = {
    {"a", 0, kA, 0, 0, VK_SPACE},        {"b", 0, kB, 0, 0, 'E'},
    {"x", 0, kX, 0, 0, 'Q'},             {"y", 0, kY, 0, 0, 'R'},
    {"black", 0, kBlack, 0, 0, 'G'},     {"white", 0, kWhite, 0, 0, 'F'},
    {"lt", 0, kLt, 0, 0, VK_LSHIFT},     {"rt", 0, kRt, 0, 0, VK_LCONTROL},
    {"up", kUp, -1, 0, 0, VK_UP},        {"down", kDown, -1, 0, 0, VK_DOWN},
    {"left", kLeft, -1, 0, 0, VK_LEFT},  {"right", kRight, -1, 0, 0, VK_RIGHT},
    {"start", kStart, -1, 0, 0, VK_RETURN}, {"back", kBack, -1, 0, 0, VK_BACK},
    {"l3", kL3, -1, 0, 0, 'Z'},          {"r3", kR3, -1, 0, 0, 'C'},
    {"lx-", 0, -1, 1, -1, 'A'},          {"lx+", 0, -1, 1, 1, 'D'},
    {"ly-", 0, -1, 2, -1, 'S'},          {"ly+", 0, -1, 2, 1, 'W'},
    {"rx-", 0, -1, 3, -1, 'J'},          {"rx+", 0, -1, 3, 1, 'L'},
    {"ry-", 0, -1, 4, -1, 'K'},          {"ry+", 0, -1, 4, 1, 'I'},
};

struct Step {
    double from, to;
    const Input* input;  // null: capture a frame
    bool done = false;
};

std::vector<Step> LoadScript() {
    std::vector<Step> steps;
    const char* path = std::getenv("POP3_INPUT_SCRIPT");
    if (!path) return steps;
    std::ifstream f(path);
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream s(line);
        double from, to;
        std::string name;
        if (!(s >> from >> to >> name)) continue;
        if (name == "capture") steps.push_back({from, to, nullptr});
        for (const Input& in : kInputs)
            if (name == in.name) steps.push_back({from, to, &in});
    }
    return steps;
}

void Apply(input::Pad& pad, const Input& in) {
    pad.connected = true;
    pad.buttons |= in.button;
    if (in.analog >= 0) pad.analog[in.analog] = 255;
    int16_t v = in.sign > 0 ? 32767 : -32768;
    if (in.axis == 1) pad.lx = v;
    if (in.axis == 2) pad.ly = v;
    if (in.axis == 3) pad.rx = v;
    if (in.axis == 4) pad.ry = v;
}

}  // namespace

void KeyboardPad(int port, input::Pad& pad) {
    if (port != 0) return;
    static std::vector<Step> script = LoadScript();
    static const auto start = std::chrono::steady_clock::now();
    // a keyboard is always there, so the game never asks for a controller
    pad.connected = true;
    if (GetForegroundWindow() == HWND(app::Window()))
        for (const Input& in : kInputs)
            if (GetAsyncKeyState(in.key) & 0x8000) Apply(pad, in);
    if (!script.empty()) {
        double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        for (Step& s : script) {
            if (!s.input) {
                if (t >= s.from && !s.done) gpu::g_capture = s.done = true;
            } else if (t >= s.from && t < s.to) {
                Apply(pad, *s.input);
            }
        }
    }
}

