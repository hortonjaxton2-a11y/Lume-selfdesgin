#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace lume::agent_quota {
struct Item {
    std::wstring id, label, sub;
    std::optional<double> pct;
    std::uint32_t color = 0x58b3ff;
    bool demo = false;
};
struct Snapshot {
    bool hasBattery = false, onAC = false;
    std::optional<double> batteryPct;
    std::vector<Item> items;
    bool live = false, demo = false;
};
Snapshot BuildSnapshotFromDisk(const std::filesystem::path& directory);
}
