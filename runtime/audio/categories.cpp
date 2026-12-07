// Sound categories (audio.h): which file each range of guest memory was last read from, so a voice playing data
// there takes that file's category, and each category's level from the overlay's sliders (Settings::volume_*)
#include <algorithm>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include "app/app.h"
#include "audio/audio.h"
#include "core/log.h"

namespace audio {
namespace {

struct Range {
    uint32_t end;
    int category;
};
std::mutex g_lock;
std::map<uint32_t, Range> g_ranges;  // by start, none overlapping

}  // namespace

const char* SoundCategoryName(int category) {
    static const char* const kNames[] = {"other", "effects", "ambient", "voice", "music", "reverb"};
    return category >= 0 && category < kSoundCategories ? kNames[category] : "?";
}

bool SortsSounds() { return app::kGame.sound_category != nullptr; }

void NoteRead(const char* xbox_path, uint64_t offset, uint32_t addr, uint32_t len) {
    if (!SortsSounds() || !len) return;
    int category = app::kGame.sound_category(xbox_path, offset);
    uint64_t end = uint64_t(addr) + len;
    if (end > 0xFFFFFFFFull) end = 0xFFFFFFFFull;
    std::lock_guard<std::mutex> lock(g_lock);
    static std::set<std::string> told;  // each sound file and category once: how it was sorted
    if (category > kSoundOther && told.insert(std::string(xbox_path) + " " + SoundCategoryName(category)).second)
        LOGR("sound: %s holds %s", xbox_path, SoundCategoryName(category));
    // what this read overwrote: trimmed or dropped, a range it splits keeps its two ends
    auto it = g_ranges.lower_bound(addr);
    if (it != g_ranges.begin()) {
        auto prev = std::prev(it);
        if (prev->second.end > addr) {
            Range tail = prev->second;
            prev->second.end = addr;
            if (tail.end > end) g_ranges[uint32_t(end)] = {tail.end, tail.category};
        }
    }
    it = g_ranges.lower_bound(addr);
    while (it != g_ranges.end() && it->first < end) {
        Range r = it->second;
        it = g_ranges.erase(it);
        if (r.end > end) {
            g_ranges[uint32_t(end)] = r;
            break;
        }
    }
    if (category > kSoundOther && category < kSoundCategories) g_ranges[addr] = {uint32_t(end), category};
}

int SoundDataCategory(uint32_t addr) {
    std::lock_guard<std::mutex> lock(g_lock);
    auto it = g_ranges.upper_bound(addr);
    if (it == g_ranges.begin()) return kSoundOther;
    --it;
    return addr < it->second.end ? it->second.category : kSoundOther;
}

float SoundLevel(int category) {
    if (!SortsSounds() || category <= kSoundOther || category >= kSoundCategories) return 1.0f;
    const app::Settings& s = app::Get();
    const uint32_t percent[] = {100, s.volume_effects, s.volume_ambient, s.volume_voice, s.volume_music, 100};
    return float(std::min(percent[category], 100u)) / 100.0f;
}

}  // namespace audio
