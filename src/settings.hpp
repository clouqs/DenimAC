#pragma once
#include <filesystem>

// Same names and defaults as AssaultMe, so its INI profiles load here too.
// Plain data: copied to the DMA thread and to the overlay process.
struct EspSettings {
    bool enabled = true, drawBoxes = true, drawLines = false, drawHealth = true, drawNames = true;
    bool drawDistance = true, drawArmor = true, drawWeapon = true, drawAmmo = true, drawHead = false;
    bool drawView = false, drawStats = false, showTeam = false, filledBoxes = false;
    bool radar = false, offscreen = false, crosshair = false, targetHighlight = true;
    int boxStyle = 0, lineOrigin = 2;
    float maxDistance = 500, minDistance = 0, thickness = 1.5f, fillAlpha = 0.12f, radarRange = 80;
    float radarSize = 200;
    float enemyColor[3] = {1, 0.3f, 0.25f}, teamColor[3] = {0.2f, 0.7f, 1};
};

struct AimSettings {
    enum Priority { ClosestToCrosshair, ClosestDistance, LowestHealth };
    enum Point { Head, Neck, Chest };
    bool enabled = false, smoothAim = true, screenCheck = true, teamCheck = true;
    bool aimKey = true, onlyFiring = false, scopedOnly = false, stickyTarget = true;
    bool prediction = false, drawFov = true, drawTarget = true, autoFire = false;
    int aimKeyCode = 0x02, switchDelayMs = 100; // key: Windows virtual-key code, as in AssaultMe
    float smoothAmount = 5, fov = 15, maxDistance = 300, leadSeconds = 0.05f;
    float maxDegreesPerSecond = 360, deadzone = 0.05f, fireTolerance = 0.5f;
    int priority = ClosestToCrosshair, targetBone = Head;
};

struct ModifierSettings {
    bool godMode = false, infiniteAmmo = false, noRecoil = false, noReload = false, noSpread = false;
    bool fullAuto = false, rapidFire = false, speedHack = false, noClip = false, bunnyHop = false;
    bool airJump = false, hover = false, fovOverride = false, timeScale = false, noRoll = false;
    int healthValue = 100, armourValue = 100, rapidFireValue = 60, fovValue = 100, gameSpeed = 100;
    float speedMultiplier = 2, flySpeed = 2;
};

struct DmaSettings {
    bool allowWrites = false; // never saved: every session starts read-only
    int readRate = 500;       // samples per second, 0 = as fast as possible
    bool exclusive = true;    // DXGI exclusive fullscreen, otherwise a borderless window
    int refreshRate = 120;
    bool calibration = false;
};

struct Settings {
    EspSettings esp;
    AimSettings aim;
    ModifierSettings modifiers;
    DmaSettings dma;
};

void SaveProfile(const std::filesystem::path& file, Settings& settings);
bool LoadProfile(const std::filesystem::path& file, Settings& settings);
