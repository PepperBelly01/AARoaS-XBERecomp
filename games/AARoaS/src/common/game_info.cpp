#include <cctype>
#include <string>
#include <string_view>
#include "app/app.h"
#include "audio/audio.h"

// The game draws 4:3 only, whatever the console reports: pillarboxed by default rather than stretched. The settings
// file's aspect still wins, it loads after this.
static const bool g_aspect_default = (app::Get().aspect = app::kAspect4x3, true);

void PatchUserIni();  // mouse.cpp: the game's mouse acceleration and smoothing off
bool PatchGameText(const char* path, std::vector<uint8_t>& data);  // text.cpp
void StancePad(int port, input::Pad& pad);  // stance.cpp
extern bool g_look_spring_applied;  // mouse.cpp

// the overlay's Audio volumes (audio/audio.h): the wave banks in SoundsXBox say what a sound is. Voices: the
// instructors (I-*) and each mission's dialogue, named by role and mission number (AR1_, FTLR2_, G3_, R1_, S2_, SF1_,
// SFZ1_...); music: MUSIC and STINGERS; ambient: each level's background (L-*); effects: the shared sounds (S-*:
// weapons, explosions, aircraft, foley, the menu), each level's one-shots (OS-*) and SFX_STREAMED (flybys, trucks).
// MUSIC.xwb also holds each map's background (rain, birds: the L-* banks are only short extras such as ROOF_RAIN;
// user, 2026-12-07): its waves are in the order of MUSIC.xsb's cue names, 0 ANOTHERWORLD, 1-27 the A_ ambiences
// (A_AMBUSH to A_TUNNEL, all 22050 Hz), 28 on the songs. Waves 1-27 are file bytes 0x800 + 5695488 up to 0x800 +
// 64049152 (the bank's entry table: data at 0x800, wave 1 at 5695488, wave 28 at 64049152)
static int SoundCategory(const char* path, uint64_t offset) {
    std::string_view p(path);
    size_t slash = p.find_last_of("\\/");
    std::string name(slash == std::string_view::npos ? p : p.substr(slash + 1));
    for (char& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (name.size() < 4 || name.compare(name.size() - 4, 4, ".xwb") != 0) return audio::kSoundOther;
    auto is = [&](std::string_view prefix) { return name.compare(0, prefix.size(), prefix) == 0; };
    if (is("i-")) return audio::kSoundVoice;
    if (is("l-")) return audio::kSoundAmbient;
    if (is("s-") || is("os-") || is("sfx_")) return audio::kSoundEffects;
    if (name == "music.xwb" && offset >= 0x800 + 5695488ull && offset < 0x800 + 64049152ull) return audio::kSoundAmbient;
    if (is("music") || is("stingers")) return audio::kSoundMusic;
    size_t letters = 0;
    while (letters < name.size() && std::isalpha(static_cast<unsigned char>(name[letters]))) letters++;
    std::string_view role = std::string_view(name).substr(0, letters);
    if (letters < name.size() && std::isdigit(static_cast<unsigned char>(name[letters])) &&
        (role == "ar" || role == "ftlr" || role == "g" || role == "r" || role == "s" || role == "sf" || role == "sfz"))
        return audio::kSoundVoice;
    return audio::kSoundOther;
}

// America's Army: Rise of a Soldier (Xbox, USA). XDK 5849, Unreal Engine 2 based.
const app::GameInfo app::kGame = {
    .title = L"America's Army: Rise of a Soldier",
    .short_title = L"America's Army",
    .name = L"AARoaS",
    .log = "aaroas",
    .settings = "settings.toml",
    .splash = L"splash",
    .missing = L"Put America's Army: Rise of a Soldier in the assets folder: its disc image (.iso), or default.xbe "
               L"with its folders (MapsXBoxL, System, TexturesXBoxW, ...) beside it.",
    .images = {{"default.xbe", "AARoaS"}},
    .options = {{"look_spring_default_applied", &g_look_spring_applied, nullptr}},  // mouse.cpp: Look Spring off once
    .fov = 75,  // the player camera's angle (widescreen.cpp)
    .screen_2d = true,
    .skip_intros = true,  // intro.cpp
    .sound_category = SoundCategory,  // the overlay's volumes, above
    .max_fps = 0,  // any: the recoil, sway and aim lock step at the game's 30 Hz (recoil.cpp)
    .ambient_occlusion = true,  // widescreen.cpp
    // the controller as xboxuser.ini binds it: A Action, B _Command, X Reload, Y _Weapon, Black _DisplayMap,
    // White AltFire, LT TweakLock, RT Fire, Start ShowMenu, left thumb Sprint, right thumb Zoom. Mouse look: mouse.cpp
    // the user's own layout (2026-11-12), the defaults. Virtual keys: 0x01 left mouse, 0x02 right, 0x04 middle,
    // 0x0D Enter, 0x08 Backspace, 0x09 Tab, 0x1B Escape, 0x20 Space, 0x25-0x28 arrows (left, up, right, down),
    // 0xA0 left Shift, 0xA4 0xA5 left and right Alt
    .key_actions = {{"Move Forward", input::PadTarget::LeftStick, 0, {'W', 0}},
                    {"Move Back", input::PadTarget::LeftStick, 1, {'S', 0}},
                    {"Move Left", input::PadTarget::LeftStick, 2, {'A', 0}},
                    {"Move Right", input::PadTarget::LeftStick, 3, {'D', 0}},
                    {"Fire", input::PadTarget::Analog, 7, {0x01, 0}},
                    {"Aim / Zoom", input::PadTarget::Button, 7, {input::kWheel, 0}},
                    {"Action / Select", input::PadTarget::Analog, 0, {'F', 0x0D}},
                    {"Command / Back", input::PadTarget::Analog, 1, {'G', 0x08}},
                    {"Reload", input::PadTarget::Analog, 2, {'R', 0}},
                    {"Switch Weapon", input::PadTarget::Analog, 3, {0x04, 0}},
                    {"Alt Fire", input::PadTarget::Analog, 5, {'Z', 0}},
                    {"Map", input::PadTarget::Analog, 4, {0x09, 0}},
                    {"Sprint", input::PadTarget::Button, 6, {0xA0, 0}},
                    {"Slow Walk", input::PadTarget::SlowWalk, 50, {0x20, 0}},  // the stick half over (35% is in the dead zone)
                    {"Tweak Lock", input::PadTarget::Analog, 6, {0x02, 0}},
                    {"Free Look", input::PadTarget::Game, 0, {0xA4, 0xA5}},  // mouse.cpp: Alt, left or right
                    {"Toggle HUD", input::PadTarget::Game, 1, {'H', 0}},      // mouse.cpp: the overlay's Hide HUD
                    {"D-Pad Up", input::PadTarget::Button, 0, {'C', 0x26}},
                    {"D-Pad Down", input::PadTarget::Button, 1, {'X', 0x28}},
                    {"D-Pad Left", input::PadTarget::Button, 2, {'Q', 0x25}},
                    {"D-Pad Right", input::PadTarget::Button, 3, {'E', 0x27}},
                    {"Pause Menu", input::PadTarget::Button, 4, {0x1B, 0}}},
    .mouse_y_ratio = 1.0f,  // with acceleration off (mouse.cpp) the game turns and tilts alike
    .aim_assist = true,     // aim_assist.cpp
    .movement_modes = true,  // stance.cpp: Sprint and Lean, Hold or Toggle
    .grass_distance = true,  // drawdistance.cpp: Grass Distance
    .persistent_bodies = true,  // bodies.cpp
    // .weapon_tuning: tuning.cpp's Recoil System, tabled for a later version (the mouse trigger squeeze made it
    // unneeded; user, 2026-11-13). Not offered, the game's own weapon values are used whatever the settings file says
    .radial_menu_analog = 3,  // the weapon wheel: Y held (Switch Weapon), picked with the left stick, the mouse here
    .patch_file = PatchGameText,  // text.cpp: the menus' text names keys, not buttons
    .load = nullptr,
    .save = nullptr,
    .init = PatchUserIni,  // mouse.cpp
    .loaded = nullptr,
    .window = nullptr,
    .message = nullptr,
    .ui = nullptr,
    .pad = StancePad,  // stance.cpp
    .rumble = nullptr,
    .issues = L"https://github.com/PepperBelly01/AARoaS-XBERecomp/issues/new",  // F10's Bug Report (core/report.cpp)
};
