#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace fruit {
struct TrackKey {
    uint32_t station, sound;
    bool operator==(const TrackKey&) const = default;
};
struct KeyHash {
    size_t operator()(const TrackKey& key) const noexcept {
        return static_cast<size_t>((static_cast<uint64_t>(key.station) << 32) | key.sound);
    }
};
struct Record { TrackKey key; uint32_t sound_ref, sound_ref_2; };
struct Playlist { std::string id, name; std::vector<TrackKey> tracks; };
struct Plan { std::string id, name; std::vector<Record> tracks; std::vector<size_t> unresolved; };

// An incomplete playlist never yields a playable plan. The caller gets exact
// zero-based missing positions and may retry when additional records arrive.
inline Plan build_plan(const Playlist& playlist, const std::unordered_map<TrackKey,Record,KeyHash>& records) {
    Plan result{playlist.id, playlist.name, {}, {}};
    for (size_t i=0; i<playlist.tracks.size(); ++i) {
        auto it=records.find(playlist.tracks[i]);
        if (it==records.end() || !(it->second.key == playlist.tracks[i]) || !it->second.sound_ref || !it->second.sound_ref_2)
            result.unresolved.push_back(i);
        else
            result.tracks.push_back(it->second);
    }
    if (!result.unresolved.empty()) result.tracks.clear();
    return result;
}
inline bool ready(const Plan& plan) { return !plan.id.empty() && !plan.tracks.empty() && plan.unresolved.empty(); }
}
