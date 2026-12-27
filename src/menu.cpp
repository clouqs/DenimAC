#include "menu.hpp"
#include <algorithm>
#include "esp.hpp"

namespace ac {
namespace {
const ImVec4 Good(0.35f, 0.85f, 0.4f, 1), Warn(1, 0.72f, 0.3f, 1), Bad(1, 0.4f, 0.35f, 1);

// The same switch is shown wherever it matters: nothing is written to the game while it is off.
void WriteSwitch(MenuModel& m) {
    ImGui::Checkbox("Allow DMA writes to the game", &m.settings.dma.allowWrites);
    if (!m.settings.dma.allowWrites) ImGui::TextColored(Warn, "Read-only: aim and modifiers have no effect until this is on.");
    else if (m.report.stats.restoring) ImGui::TextColored(Warn, "Restoring the game's original values...");
    else ImGui::TextColored(Good, "Writes on: %llu done, %llu failed.", static_cast<unsigned long long>(m.report.stats.writes),
                            static_cast<unsigned long long>(m.report.stats.failed));
    ImGui::Separator();
}

void EspTab(MenuModel& m) {
    auto& e = m.settings.esp;
    ImGui::Checkbox("Enable player ESP", &e.enabled); ImGui::SameLine(); ImGui::Checkbox("Show teammates", &e.showTeam);
    ImGui::Checkbox("Boxes", &e.drawBoxes); ImGui::SameLine(); ImGui::Checkbox("Fill boxes", &e.filledBoxes);
    ImGui::Combo("Box style", &e.boxStyle, "Outline\0Corners\0");
    ImGui::Checkbox("Names", &e.drawNames); ImGui::SameLine(); ImGui::Checkbox("Distance / HP / armour", &e.drawDistance);
    ImGui::Checkbox("Health bars", &e.drawHealth); ImGui::SameLine(); ImGui::Checkbox("Armour bars", &e.drawArmor);
    ImGui::Checkbox("Weapon", &e.drawWeapon); ImGui::SameLine(); ImGui::Checkbox("Ammo counters", &e.drawAmmo);
    ImGui::Checkbox("Head markers", &e.drawHead); ImGui::SameLine(); ImGui::Checkbox("Look direction", &e.drawView);
    ImGui::Checkbox("Score / ping", &e.drawStats); ImGui::SameLine(); ImGui::Checkbox("Offscreen arrows", &e.offscreen);
    ImGui::Checkbox("Snaplines", &e.drawLines); ImGui::SameLine(); ImGui::Checkbox("Highlight aim target", &e.targetHighlight);
    ImGui::Combo("Line origin", &e.lineOrigin, "Top\0Center\0Bottom\0");
    ImGui::SliderFloat("Minimum distance (units)", &e.minDistance, 0, e.maxDistance);
    ImGui::SliderFloat("Maximum distance (units)", &e.maxDistance, 1, 1000);
    e.minDistance = std::min(e.minDistance, e.maxDistance);
    ImGui::SliderFloat("Line thickness", &e.thickness, 1, 4);
    ImGui::SliderFloat("Fill opacity", &e.fillAlpha, 0, 0.5f);
    ImGui::ColorEdit3("Enemy colour", e.enemyColor);
    ImGui::ColorEdit3("Team colour", e.teamColor);
    ImGui::Separator();
    ImGui::Checkbox("Radar", &e.radar); ImGui::SameLine(); ImGui::Checkbox("Crosshair", &e.crosshair);
    ImGui::SliderFloat("Radar range", &e.radarRange, 10, 300);
    ImGui::SliderFloat("Radar size", &e.radarSize, 120, 350);
}

void AimTab(MenuModel& m) {
    auto& a = m.settings.aim;
    WriteSwitch(m);
    ImGui::Checkbox("Enable aim", &a.enabled); ImGui::SameLine(); ImGui::Checkbox("Team filter", &a.teamCheck);
    ImGui::Checkbox("Require aim key", &a.aimKey);
    constexpr int keys[] = {0x02, 0x01, 0x05, 0x06, 0x12, 0x10};
    int key = 0;
    for (int i = 0; i < 6; ++i) if (keys[i] == a.aimKeyCode) key = i;
    if (ImGui::Combo("Aim key", &key, "Right mouse\0Left mouse\0Mouse 4\0Mouse 5\0Alt\0Shift\0")) a.aimKeyCode = keys[key];
    ImGui::TextDisabled("Keys are read from the game, so press them on the gaming PC.");
    ImGui::Checkbox("Only while firing", &a.onlyFiring); ImGui::SameLine(); ImGui::Checkbox("Only scoped", &a.scopedOnly);
    ImGui::Checkbox("Require target on screen", &a.screenCheck);
    ImGui::TextWrapped("Screen filtering does not test walls. Aim and automatic fire can target through cover.");
    ImGui::Combo("Priority", &a.priority, "Closest to crosshair\0Closest distance\0Lowest health\0");
    ImGui::Combo("Aim point", &a.targetBone, "Head / eye level\0Neck estimate\0Chest estimate\0");
    ImGui::Checkbox("Keep target until invalid", &a.stickyTarget);
    ImGui::SliderInt("Acquisition delay (ms)", &a.switchDelayMs, 0, 1000);
    ImGui::SliderFloat("Aim cone radius (degrees)", &a.fov, 1, 180);
    ImGui::SliderFloat("Aim distance (units)", &a.maxDistance, 1, 1000);
    ImGui::Checkbox("Smooth aim", &a.smoothAim);
    ImGui::SliderFloat("Smoothing", &a.smoothAmount, 1, 30);
    ImGui::SliderFloat("Turn speed (degrees / sec)", &a.maxDegreesPerSecond, 30, 1080);
    ImGui::SliderFloat("Deadzone (degrees)", &a.deadzone, 0, 2);
    ImGui::Checkbox("Velocity prediction", &a.prediction);
    ImGui::SliderFloat("Prediction lead (sec)", &a.leadSeconds, 0, 0.3f, "%.3f");
    ImGui::Checkbox("Draw cone guide", &a.drawFov); ImGui::SameLine(); ImGui::Checkbox("Draw target marker", &a.drawTarget);
    ImGui::Checkbox("Automatic fire when aligned", &a.autoFire);
    ImGui::SliderFloat("Fire tolerance (degrees)", &a.fireTolerance, 0.05f, 3);
}

void ModifiersTab(MenuModel& m) {
    auto& c = m.settings.modifiers;
    WriteSwitch(m);
    ImGui::TextWrapped("Local matches only. Weapon settings use the shared gun table and also affect bots.");
    if (m.report.stats.gunsUnknown) ImGui::TextColored(Bad, "Unexpected gun table: weapon modifiers are off.");
    ImGui::Checkbox("Maintain health / armour", &c.godMode);
    ImGui::SliderInt("Health", &c.healthValue, 1, 1000);
    ImGui::SliderInt("Armour", &c.armourValue, 0, 1000);
    const bool canAct = m.settings.dma.allowWrites && m.report.snapshot.Ready();
    ImGui::BeginDisabled(!canAct);
    if (ImGui::Button("Apply health / armour once")) m.actions.heal = true;
    ImGui::EndDisabled();
    ImGui::Separator();
    ImGui::Checkbox("Refill all ammunition", &c.infiniteAmmo);
    ImGui::Checkbox("No recoil / weapon kick", &c.noRecoil); ImGui::SameLine(); ImGui::Checkbox("No spread", &c.noSpread);
    ImGui::Checkbox("Fast reload", &c.noReload); ImGui::SameLine(); ImGui::Checkbox("Full auto", &c.fullAuto);
    ImGui::Checkbox("Rapid fire", &c.rapidFire);
    ImGui::SliderInt("Shot interval (ms)", &c.rapidFireValue, 1, 1000);
    ImGui::Separator();
    ImGui::Checkbox("Speed multiplier", &c.speedHack);
    ImGui::SliderFloat("Movement multiplier", &c.speedMultiplier, 1, 8);
    ImGui::Checkbox("Editing-state fly / noclip", &c.noClip);
    ImGui::SliderFloat("Fly speed", &c.flySpeed, 1, 8);
    ImGui::TextDisabled("Fly: movement keys, SPACE up, crouch down.");
    ImGui::Checkbox("Bunny hop (hold SPACE)", &c.bunnyHop); ImGui::SameLine(); ImGui::Checkbox("Air jump (tap SPACE)", &c.airJump);
    ImGui::Checkbox("Hover", &c.hover); ImGui::SameLine(); ImGui::Checkbox("Remove camera roll", &c.noRoll);
    ImGui::BeginDisabled(!canAct);
    if (ImGui::Button("Save position")) m.actions.savePosition = true;
    ImGui::SameLine();
    ImGui::BeginDisabled(!m.report.stats.bookmark);
    if (ImGui::Button("Return to saved position")) m.actions.teleport = true;
    ImGui::EndDisabled();
    ImGui::EndDisabled();
    ImGui::Checkbox("Override FOV", &c.fovOverride);
    ImGui::SliderInt("Camera FOV", &c.fovValue, 30, 150);
    ImGui::Checkbox("Local game speed", &c.timeScale);
    ImGui::SliderInt("Game speed percent", &c.gameSpeed, 25, 300);
}

void PlayersTab(MenuModel& m) {
    const Snapshot& s = m.report.snapshot;
    if (!ImGui::BeginTable("players", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_ScrollY)) return;
    for (const char* title : {"Name", "Team", "Health", "Weapon", "K / D", "Ping"}) ImGui::TableSetupColumn(title);
    ImGui::TableHeadersRow();
    for (int i = 0; s.Ready() && i < s.count; ++i) {
        const Player& p = s.players[i];
        ImGui::TableNextRow();
        ImGui::TableNextColumn(); ImGui::TextUnformatted(p.name);
        ImGui::TableNextColumn(); ImGui::Text("%d", p.team);
        ImGui::TableNextColumn(); ImGui::Text("%d", p.health);
        ImGui::TableNextColumn(); ImGui::TextUnformatted(WeaponName(p.gun));
        ImGui::TableNextColumn(); ImGui::Text("%d / %d", p.frags, p.deaths);
        ImGui::TableNextColumn(); ImGui::Text("%d", p.ping);
    }
    ImGui::EndTable();
}

void DmaTab(MenuModel& m) {
    auto& d = m.settings.dma;
    const Snapshot& s = m.report.snapshot;
    ImGui::Text("Read rate: %.0f Hz", m.report.rate);
    ImGui::SliderInt("Target read rate (0 = max)", &d.readRate, 0, 2000);
    ImGui::Text("Game: %dx%d  |  mode %d", s.width, s.height, s.gamemode);
    WriteSwitch(m);

    switch (static_cast<FuserStatus>(m.overlay.status)) {
    case FuserStatus::Exclusive:
        ImGui::TextColored(Good, "Overlay: exclusive %ldx%ld @ %.3f Hz", m.overlay.outputWidth, m.overlay.outputHeight, m.overlay.outputMilliHz / 1000.0f);
        break;
    case FuserStatus::Borderless:
        ImGui::TextColored(Good, "Overlay: borderless %ldx%ld", m.overlay.outputWidth, m.overlay.outputHeight);
        if (m.overlay.error) ImGui::TextColored(Warn, "Exclusive fullscreen refused: 0x%08lX", static_cast<unsigned long>(m.overlay.error));
        break;
    case FuserStatus::Restoring: ImGui::TextColored(Warn, "Overlay: restoring exclusive fullscreen..."); break;
    case FuserStatus::Failed: ImGui::TextColored(Bad, "Overlay error: 0x%08lX", static_cast<unsigned long>(m.overlay.error)); break;
    default: ImGui::Text("Overlay: %s", m.overlayRunning ? "starting" : "stopped"); break;
    }
    if (m.overlayRunning && static_cast<FuserStatus>(m.overlay.status) != FuserStatus::Exclusive &&
        s.width > 0 && m.overlay.outputWidth > 0 && (s.width != m.overlay.outputWidth || s.height != m.overlay.outputHeight))
        ImGui::TextColored(Warn, "Game and overlay resolutions differ: the boxes are scaled.");
    if (ImGui::Button(m.overlayRunning ? "Stop overlay" : "Start overlay on second display"))
        (m.overlayRunning ? m.stopOverlay : m.startOverlay) = true;
    ImGui::Checkbox("Exclusive fullscreen", &d.exclusive);
    ImGui::SliderInt("Overlay refresh rate (Hz)", &d.refreshRate, 24, 240);
    ImGui::TextDisabled("Fullscreen settings apply when the overlay is started again. ESC closes it.");
    ImGui::Checkbox("Alignment test", &d.calibration);
}

void PreviewTab(MenuModel& m) {
    const Snapshot& s = m.report.snapshot;
    const ImVec2 origin = ImGui::GetCursorScreenPos(), room = ImGui::GetContentRegionAvail();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float aspect = s.width > 0 && s.height > 0 ? static_cast<float>(s.width) / s.height : 16.0f / 9;
    const ImVec2 size(std::min(room.x, room.y * aspect), std::min(room.y, room.x / aspect));
    if (size.x < 1 || size.y < 1) return;
    draw->AddRectFilled(origin, ImVec2(origin.x + size.x, origin.y + size.y), IM_COL32(0, 0, 0, 255));
    if (m.settings.dma.calibration) DrawCalibration(draw, origin, size);
    else DrawEsp(draw, origin, size, s, m.settings.esp, m.settings.aim, m.report.target);
    ImGui::Dummy(size);
}

void ProfileTab(MenuModel& m) {
    if (ImGui::Button("Save settings")) {
        SaveProfile(m.profile, m.settings);
        std::error_code error;
        m.message = std::filesystem::exists(m.profile, error) ? "Saved." : "Could not write the file.";
    }
    ImGui::SameLine();
    if (ImGui::Button("Load settings")) m.message = LoadProfile(m.profile, m.settings) ? "Loaded." : "No saved profile.";
    ImGui::TextUnformatted(m.message.c_str());
    ImGui::TextWrapped("Profiles save ESP, aim settings and modifier values. Modifier switches and DMA writes always start off. "
                       "The keys match AssaultMe.ini: copy it here with the name below to import it.");
    ImGui::TextWrapped("%s", reinterpret_cast<const char*>(m.profile.u8string().c_str()));
}
} // namespace

void ApplyStyle() {
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 0;
    style.FrameRounding = 4;
    style.FrameBorderSize = 1;
    style.ItemSpacing = ImVec2(8, 5);
}

void DrawMenu(MenuModel& m) {
    const ImGuiIO& io = ImGui::GetIO();
    const Snapshot& s = m.report.snapshot;
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("AssaultCube DMA", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    const ImVec4 colour = s.state == State::Ready ? Good : s.state == State::WrongBuild || s.state == State::Online ? Bad : Warn;
    ImGui::TextColored(colour, "%s", m.report.error.empty() ? Describe(s.state) : m.report.error.c_str());
    ImGui::TextDisabled("1.3.0.2 x86  |  local and bot matches only  |  INSERT: hide menu");
    if (ImGui::BeginTabBar("tabs")) {
        constexpr const char* names[] = {"ESP & radar", "Aim", "Modifiers", "Players", "DMA / Fuser", "Preview", "Profile"};
        constexpr void (*tabs[])(MenuModel&) = {EspTab, AimTab, ModifiersTab, PlayersTab, DmaTab, PreviewTab, ProfileTab};
        for (int i = 0; i < 7; ++i) {
            if (!ImGui::BeginTabItem(names[i], nullptr, m.forceTab == i ? ImGuiTabItemFlags_SetSelected : 0)) continue;
            ImGui::BeginChild("body");
            tabs[i](m);
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
}
} // namespace ac
