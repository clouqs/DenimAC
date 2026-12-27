#include "esp.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace ac {
namespace {
constexpr float Pi = 3.14159265359f;

struct Painter {
    ImDrawList* dl;
    float ui; // 1 at 1080p

    void Text(float x, float y, const char* s, ImU32 color = IM_COL32_WHITE) const {
        ImFont* font = ImGui::GetFont();
        const float size = std::max(5.0f, 14.0f * ui);
        x = std::floor(x - font->CalcTextSizeA(size, FLT_MAX, 0, s).x / 2);
        dl->AddText(font, size, ImVec2(x + 1, y + 1), IM_COL32(0, 0, 0, 220), s);
        dl->AddText(font, size, ImVec2(x, y), color, s);
    }
    void Bar(float x, float y, float w, float h, int value, ImU32 color) const {
        const float fraction = std::clamp(value / 100.0f, 0.0f, 1.0f);
        dl->AddRectFilled(ImVec2(x - 1, y - 1), ImVec2(x + w + 1, y + h + 1), IM_COL32(0, 0, 0, 210));
        dl->AddRectFilled(ImVec2(x, y + h * (1 - fraction)), ImVec2(x + w, y + h), color);
    }
};

ImU32 Color(const float (&c)[3], float alpha = 1) { return ImGui::ColorConvertFloat4ToU32(ImVec4(c[0], c[1], c[2], alpha)); }
} // namespace

EspCounts DrawEsp(ImDrawList* dl, ImVec2 origin, ImVec2 size, const Snapshot& s,
                  const EspSettings& e, const AimSettings& aim, const AimTarget& target) {
    EspCounts counts;
    if (!s.Ready() || !s.matrixValid || size.x <= 0 || size.y <= 0) return counts;
    const float ui = std::clamp(size.y / 1080.0f, 0.2f, 4.0f), line = 15 * ui;
    const float thickness = std::max(1.0f, e.thickness * ui);
    const Painter paint{dl, ui};
    const ImVec2 center(origin.x + size.x / 2, origin.y + size.y / 2), end(origin.x + size.x, origin.y + size.y);
    const auto screen = [&](const Vec3& p, ImVec2& out) {
        Vec2 n;
        if (!Project(s, p, n)) return false;
        out = ImVec2(origin.x + n.x * size.x, origin.y + n.y * size.y);
        return true;
    };
    const float selfYaw = s.self.yaw * Pi / 180;
    // Offset of a player in the local view: x to the right, y towards the bottom of the screen.
    const auto relative = [&](const Player& p) {
        const float dx = p.eye.x - s.self.o.x, dy = p.eye.y - s.self.o.y;
        return ImVec2(dx * std::cos(selfYaw) + dy * std::sin(selfYaw), dy * std::cos(selfYaw) - dx * std::sin(selfYaw));
    };

    dl->PushClipRect(origin, end, true);
    if (e.crosshair) {
        dl->AddLine(ImVec2(center.x - 6 * ui, center.y), ImVec2(center.x + 6 * ui, center.y), IM_COL32_WHITE, std::max(1.0f, ui));
        dl->AddLine(ImVec2(center.x, center.y - 6 * ui), ImVec2(center.x, center.y + 6 * ui), IM_COL32_WHITE, std::max(1.0f, ui));
    }
    if (aim.enabled && aim.drawFov && aim.fov < 89) {
        const float radius = std::tan(aim.fov * Pi / 180) / std::tan(std::clamp(s.fovy, 5.0f, 170.0f) * Pi / 360) * size.y / 2;
        if (std::isfinite(radius)) dl->AddCircle(center, radius, IM_COL32(220, 220, 255, 150), 128, std::max(1.0f, ui));
    }
    const float half = e.radarSize * ui / 2;
    const ImVec2 rc(origin.x + 28 * ui + half, origin.y + 70 * ui + half);
    if (e.radar) {
        dl->AddRectFilled(ImVec2(rc.x - half, rc.y - half), ImVec2(rc.x + half, rc.y + half), IM_COL32(10, 14, 22, 210), 8 * ui);
        dl->AddRect(ImVec2(rc.x - half, rc.y - half), ImVec2(rc.x + half, rc.y + half), IM_COL32(120, 130, 160, 200), 8 * ui);
        dl->AddLine(ImVec2(rc.x - half, rc.y), ImVec2(rc.x + half, rc.y), IM_COL32(100, 100, 120, 80));
        dl->AddLine(ImVec2(rc.x, rc.y - half), ImVec2(rc.x, rc.y + half), IM_COL32(100, 100, 120, 80));
        dl->AddTriangleFilled(ImVec2(rc.x, rc.y - 5 * ui), ImVec2(rc.x - 4 * ui, rc.y + 4 * ui), ImVec2(rc.x + 4 * ui, rc.y + 4 * ui), IM_COL32_WHITE);
        paint.Text(rc.x, rc.y + half + 5 * ui, "RADAR / world units");
    }
    for (int i = 0; i < s.count; ++i) {
        const Player& p = s.players[i];
        if (!p.Alive()) continue;
        ++counts.alive;
        if (p.teammate && !e.showTeam) { ++counts.filtered; continue; }
        const float dx = p.eye.x - s.self.o.x, dy = p.eye.y - s.self.o.y, dz = p.eye.z - s.self.o.z;
        const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (distance < e.minDistance || distance > e.maxDistance) { ++counts.filtered; continue; }
        const bool targeted = target.address && p.address == target.address;
        ImU32 color = Color(p.teammate ? e.teamColor : e.enemyColor);
        if (e.targetHighlight && targeted) color = IM_COL32(255, 220, 60, 255);
        if (e.radar) {
            const ImVec2 r = relative(p);
            const float x = r.x / e.radarRange * half, y = r.y / e.radarRange * half;
            if (std::fabs(x) < half - 5 * ui && std::fabs(y) < half - 5 * ui)
                dl->AddCircleFilled(ImVec2(rc.x + x, rc.y + y), std::max(2.0f, 3 * ui), color);
        }
        if (!e.enabled) continue;
        ImVec2 top, bottom;
        if (!screen(p.Top(), top) || !screen(p.Feet(), bottom)) {
            if (e.offscreen) {
                const ImVec2 r = relative(p);
                const float angle = std::atan2(r.y, r.x), radius = std::min(size.x, size.y) * 0.42f, arrow = 14 * ui;
                const ImVec2 tip(center.x + std::cos(angle) * radius, center.y + std::sin(angle) * radius);
                dl->AddTriangleFilled(tip, ImVec2(tip.x - std::cos(angle - 0.5f) * arrow, tip.y - std::sin(angle - 0.5f) * arrow),
                    ImVec2(tip.x - std::cos(angle + 0.5f) * arrow, tip.y - std::sin(angle + 0.5f) * arrow), color);
            }
            continue;
        }
        const float h = std::fabs(bottom.y - top.y), w = h * 0.45f;
        if (h < 3 * ui || h > size.y * 3) continue;
        const float x = (top.x + bottom.x) / 2 - w / 2, y = std::min(top.y, bottom.y), mid = x + w / 2;
        if (x + w < origin.x || x > end.x || y + h < origin.y || y > end.y) continue;
        ++counts.drawn;
        const ImVec2 lo(x, y), hi(x + w, y + h);
        if (e.filledBoxes) dl->AddRectFilled(lo, hi, Color(p.teammate ? e.teamColor : e.enemyColor, e.fillAlpha));
        if (e.drawBoxes && e.boxStyle == 0) {
            dl->AddRect(ImVec2(x - 1, y - 1), ImVec2(x + w + 1, y + h + 1), IM_COL32(0, 0, 0, 200), 0, 0, thickness + 1);
            dl->AddRect(lo, hi, color, 0, 0, thickness);
        } else if (e.drawBoxes) {
            for (int corner = 0; corner < 4; ++corner) {
                const float cx = x + (corner & 1 ? w : 0), cy = y + (corner & 2 ? h : 0);
                dl->AddLine(ImVec2(cx, cy), ImVec2(cx + (corner & 1 ? -w : w) * 0.3f, cy), color, thickness);
                dl->AddLine(ImVec2(cx, cy), ImVec2(cx, cy + (corner & 2 ? -h : h) * 0.25f), color, thickness);
            }
        }
        if (e.drawLines) dl->AddLine(ImVec2(center.x, e.lineOrigin == 0 ? origin.y : e.lineOrigin == 1 ? center.y : end.y), bottom, color, thickness);
        if (e.drawNames) paint.Text(mid, y - 17 * ui, p.name);
        if (e.drawHealth) paint.Bar(x - 7 * ui, y, 4 * ui, h, p.health, IM_COL32(80, 230, 110, 255));
        if (e.drawArmor) paint.Bar(x + w + 3 * ui, y, 4 * ui, h, p.armour, IM_COL32(90, 170, 255, 255));
        char label[128];
        float ty = y + h + 3 * ui;
        if (e.drawDistance) {
            snprintf(label, sizeof(label), "%.0f u | %d HP / %d AP", distance, p.health, p.armour);
            paint.Text(mid, ty, label);
            ty += line;
        }
        if (e.drawWeapon || e.drawAmmo) {
            const char* weapon = e.drawWeapon ? WeaponName(p.gun) : "";
            if (e.drawAmmo) snprintf(label, sizeof(label), "%s [%d / %d]", weapon, p.mag, p.ammo);
            else snprintf(label, sizeof(label), "%s", weapon);
            paint.Text(mid, ty, label);
            ty += line;
        }
        if (e.drawStats) {
            snprintf(label, sizeof(label), "K:%d D:%d | %d ms", p.frags, p.deaths, p.ping);
            paint.Text(mid, ty, label);
        }
        ImVec2 eye, point;
        if (e.drawHead && screen(p.eye, eye)) dl->AddCircle(eye, std::max(2.0f, h * 0.07f), color, 24, thickness);
        if (e.drawView) {
            const float yaw = p.yaw * Pi / 180, pitch = p.pitch * Pi / 180;
            const Vec3 ahead{p.eye.x + std::sin(yaw) * 8 * std::cos(pitch), p.eye.y - std::cos(yaw) * 8 * std::cos(pitch), p.eye.z + std::sin(pitch) * 8};
            if (screen(p.eye, eye) && screen(ahead, point)) dl->AddLine(eye, point, color, thickness);
        }
        if (aim.drawTarget && targeted && screen(target.point, point)) {
            dl->AddCircle(point, 6 * ui, IM_COL32(255, 220, 60, 255), 24, 2 * ui);
            dl->AddLine(center, point, IM_COL32(255, 220, 60, 160), std::max(1.0f, ui));
        }
    }
    dl->PopClipRect();
    return counts;
}

void DrawCalibration(ImDrawList* dl, ImVec2 origin, ImVec2 size) {
    const ImVec2 center(origin.x + size.x / 2, origin.y + size.y / 2);
    dl->AddRect(ImVec2(origin.x + 8, origin.y + 8), ImVec2(origin.x + size.x - 8, origin.y + size.y - 8), IM_COL32_WHITE, 0, 0, 2);
    dl->AddLine(ImVec2(center.x - 40, center.y), ImVec2(center.x + 40, center.y), IM_COL32_WHITE, 2);
    dl->AddLine(ImVec2(center.x, center.y - 40), ImVec2(center.x, center.y + 40), IM_COL32_WHITE, 2);
}
} // namespace ac
