#include "settings.hpp"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
void Transfer(const std::filesystem::path& file, Settings& settings, bool save) {
    const std::wstring path = file.wstring();
    auto& e = settings.esp;
    auto& a = settings.aim;
    auto& c = settings.modifiers;
    auto& d = settings.dma;
    auto wide = [](const char* text) { return std::wstring(text, text + std::char_traits<char>::length(text)); };
    auto boolean = [&](const char* key, bool& v) {
        if (save) WritePrivateProfileStringW(L"features", wide(key).c_str(), v ? L"1" : L"0", path.c_str());
        else v = GetPrivateProfileIntW(L"features", wide(key).c_str(), v ? 1 : 0, path.c_str()) != 0;
    };
    auto number = [&](const char* key, float& v, float lo, float hi) {
        wchar_t b[64];
        swprintf(b, 64, L"%.4f", v);
        if (save) {
            WritePrivateProfileStringW(L"values", wide(key).c_str(), b, path.c_str());
        } else {
            wchar_t read[64];
            GetPrivateProfileStringW(L"values", wide(key).c_str(), b, read, 64, path.c_str());
            const float n = static_cast<float>(wcstod(read, nullptr));
            if (std::isfinite(n)) v = std::clamp(n, lo, hi);
        }
    };
    auto integer = [&](const char* key, int& v, int lo, int hi) {
        float f = static_cast<float>(v);
        number(key, f, static_cast<float>(lo), static_cast<float>(hi));
        v = static_cast<int>(std::lround(f));
    };
#define B(obj, field) boolean(#obj "." #field, obj.field)
#define F(obj, field, lo, hi) number(#obj "." #field, obj.field, lo, hi)
#define I(obj, field, lo, hi) integer(#obj "." #field, obj.field, lo, hi)
    B(e, enabled); B(e, drawBoxes); B(e, drawLines); B(e, drawHealth); B(e, drawArmor); B(e, drawNames);
    B(e, drawDistance); B(e, drawWeapon); B(e, drawAmmo); B(e, drawHead); B(e, drawView); B(e, drawStats);
    B(e, showTeam); B(e, filledBoxes); B(e, radar); B(e, offscreen); B(e, crosshair); B(e, targetHighlight);
    I(e, boxStyle, 0, 1); I(e, lineOrigin, 0, 2); F(e, maxDistance, 1, 1000); F(e, minDistance, 0, 1000);
    F(e, thickness, 1, 4); F(e, fillAlpha, 0, 0.5f); F(e, radarRange, 10, 300); F(e, radarSize, 120, 350);
    const char* axis[] = {"x", "y", "z"};
    for (int i = 0; i < 3; ++i) {
        number((std::string("e.enemyColor.") + axis[i]).c_str(), e.enemyColor[i], 0, 1);
        number((std::string("e.teamColor.") + axis[i]).c_str(), e.teamColor[i], 0, 1);
    }
    B(a, enabled); B(a, smoothAim); B(a, screenCheck); B(a, teamCheck); B(a, aimKey); B(a, onlyFiring);
    B(a, scopedOnly); B(a, stickyTarget); B(a, prediction); B(a, drawFov); B(a, drawTarget); B(a, autoFire);
    F(a, smoothAmount, 1, 30); F(a, fov, 1, 180); F(a, maxDistance, 1, 1000); F(a, leadSeconds, 0, 0.3f);
    F(a, maxDegreesPerSecond, 30, 1080); F(a, deadzone, 0, 2); F(a, fireTolerance, 0.05f, 3);
    I(a, aimKeyCode, 1, 255); I(a, switchDelayMs, 0, 1000);
    integer("a.priority", a.priority, 0, 2); integer("a.bone", a.targetBone, 0, 2);
    // Modifiers always start disabled: a profile only carries their values.
    I(c, healthValue, 1, 1000); I(c, armourValue, 0, 1000); I(c, rapidFireValue, 1, 1000);
    I(c, fovValue, 30, 150); I(c, gameSpeed, 25, 300); F(c, speedMultiplier, 1, 8); F(c, flySpeed, 1, 8);
    I(d, readRate, 0, 2000); I(d, refreshRate, 24, 500); B(d, exclusive);
#undef B
#undef F
#undef I
}
} // namespace

void SaveProfile(const std::filesystem::path& file, Settings& settings) { Transfer(file, settings, true); }

bool LoadProfile(const std::filesystem::path& file, Settings& settings) {
    std::error_code error;
    if (!std::filesystem::exists(file, error)) return false;
    Transfer(file, settings, false);
    return true;
}
