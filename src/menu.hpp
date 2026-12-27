#pragma once
#include <filesystem>
#include <string>
#include "worker.hpp"

namespace ac {
// What the menu needs. It never touches the DMA thread or the overlay directly, so the render test
// draws it with made-up data.
struct MenuModel {
    Settings& settings;
    const Report& report;
    Actions& actions;
    const FuserShared& overlay;
    bool overlayRunning = false;
    std::filesystem::path profile;
    std::string message; // result of the last profile action
    bool startOverlay = false, stopOverlay = false, hide = false; // requests, handled by the caller
    int forceTab = -1;                                           // render test only
};

void ApplyStyle();
void DrawMenu(MenuModel& model);
} // namespace ac
