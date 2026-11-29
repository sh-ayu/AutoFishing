// AutoFishing: toggleable auto fishing for solo worlds.
//
// Flow: the player casts once by hand, then presses the toggle key.
//   Waiting --(bite)--> Reeling (short delay) --useItem--> Recasting (delay) --useItem--> Waiting
//
// Bite detection (either path is enough):
//   1. Client: ActorEventPacket FishhookHooktime(13) for a hook whose owner is the local player.
//   2. Solo only: server-side FishingHook::postNormalTick sees mTimeUntilHooked > 0 for a hook
//      owned by the local player (integrated server runs in the same process).
//
// Safety stops: rod not in main hand, low durability, leaving the world, or the toggle key.

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <random>
#include <string>
#include <unordered_map>

#include <ll/api/event/EventBus.h>
#include <ll/api/event/client/ClientExitLevelEvent.h>
#include <ll/api/memory/Hook.h>
#include <ll/api/mod/NativeMod.h>
#include <ll/api/mod/RegisterHelper.h>
#include <ll/api/service/TargetedBedrock.h>

#include <mc/client/game/ClientInstance.h>
#include <mc/client/network/ClientNetworkHandler.h>
#include <mc/client/player/LocalPlayer.h>
#include <mc/deps/input/Mouse.h>
#include <mc/deps/input/MouseAction.h>
#include <mc/deps/input/MouseDevice.h>
#include <mc/legacy/ActorRuntimeID.h>
#include <mc/legacy/ActorUniqueID.h>
#include <mc/network/NetworkIdentifier.h>
#include <mc/network/packet/ActorEventPacket.h>
#include <mc/world/actor/Actor.h>
#include <mc/world/actor/ActorEvent.h>
#include <mc/world/actor/ActorType.h>
#include <mc/world/actor/FishingHook.h>
#include <mc/world/gamemode/GameMode.h>
#include <mc/world/item/HandSlot.h>
#include <mc/world/item/Item.h>
#include <mc/world/item/ItemStack.h>
#include <mc/world/level/Level.h>

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>

namespace {

// ---------------------------------------------------------------- config

struct Config {
    int  toggleKey        = VK_RSHIFT;
    // Delays are picked at random in [min, max] each time (20 ticks = 1s).
    int  reelDelayMin     = 3;    // bite -> reel (the catch window is ~15-30 ticks)
    int  reelDelayMax     = 9;
    int  recastDelayMin   = 10;   // reel -> recast
    int  recastDelayMax   = 30;
    int  minDurability    = 8;    // stop when remaining uses <= this
    int  watchdogTicks    = 1800; // no bite for this long -> reel and recast
    bool serverDetect     = true; // solo-world fallback detection
    bool chatMessages     = true;
    bool debugLog         = false;
    enum class Input { Inject, Mouse, GameMode };
    Input input           = Input::Inject; // see inputMode in the config template
};

Config                cfg;
ll::mod::NativeMod*   self = nullptr;
std::atomic<bool>     loaded{false};

int parseKey(std::string v) {
    std::transform(v.begin(), v.end(), v.begin(), [](unsigned char c) { return (char)std::toupper(c); });
    if (v.size() == 1 && std::isalnum((unsigned char)v[0])) return v[0];
    if (v.size() >= 2 && v[0] == 'F') {
        int n = std::atoi(v.c_str() + 1);
        if (n >= 1 && n <= 24) return VK_F1 + n - 1;
    }
    static std::unordered_map<std::string, int> const names{
        {"INSERT", VK_INSERT}, {"HOME", VK_HOME}, {"END", VK_END}, {"PAGEUP", VK_PRIOR},
        {"PAGEDOWN", VK_NEXT}, {"RSHIFT", VK_RSHIFT}, {"RIGHTSHIFT", VK_RSHIFT}, {"LSHIFT", VK_LSHIFT},
        {"RCTRL", VK_RCONTROL}, {"LCTRL", VK_LCONTROL}, {"RALT", VK_RMENU}, {"DELETE", VK_DELETE}, {"PAUSE", VK_PAUSE}, {"NUMPAD0", VK_NUMPAD0},
    };
    if (auto it = names.find(v); it != names.end()) return it->second;
    if (v.rfind("0X", 0) == 0) {
        char* end  = nullptr;
        long  code = std::strtol(v.c_str() + 2, &end, 16);
        if (end != v.c_str() + 2 && *end == '\0' && code >= 1 && code <= 0xFE) return (int)code;
    }
    return 0;
}

constexpr char const* defaultConfig = R"(# AutoFishing config (key = value). Restart the game to apply.
# Toggle key: A-Z, 0-9, F1-F24, RShift/LShift/RCtrl/LCtrl/RAlt, Insert/Home/End/PageUp/PageDown/Delete/Pause, or 0xNN.
toggleKey = RShift
# Delays in ticks (20 ticks = 1 second).
# Each delay is picked at random between min and max every time.
# Keep reelDelayMax below ~12: the fish stays hooked for only 15-30 ticks.
reelDelayMin = 3
reelDelayMax = 9
recastDelayMin = 10
recastDelayMax = 30
# Stop when the rod has this many uses left (or fewer).
minDurability = 8
# Reel in and recast if nothing bites for this many ticks.
watchdogTicks = 1800
# Also watch the integrated server's hook in solo worlds (more reliable).
serverDetect = true
chatMessages = true
debugLog = false
# Rod input:
#   inject   = feed a right click straight into the game's mouse device (works while the window is in the background)
#   mouse    = send an OS-level right click (game window must be focused)
#   gamemode = call GameMode::useItem directly (single-player only, does not reach servers)
inputMode = inject
)";

void normalizeConfig() {
    if (cfg.reelDelayMax < cfg.reelDelayMin) std::swap(cfg.reelDelayMin, cfg.reelDelayMax);
    if (cfg.recastDelayMax < cfg.recastDelayMin) std::swap(cfg.recastDelayMin, cfg.recastDelayMax);
}

void loadConfig() {
    auto dir  = self->getConfigDir();
    auto path = dir / "config.ini";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (!std::filesystem::exists(path, ec)) {
        std::ofstream(path) << defaultConfig;
    }
    std::ifstream in(path);
    std::string   line;
    auto          trim = [](std::string s) {
        auto b = s.find_first_not_of(" \t\r");
        auto e = s.find_last_not_of(" \t\r");
        return b == std::string::npos ? std::string{} : s.substr(b, e - b + 1);
    };
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        auto key = trim(line.substr(0, eq));
        auto val = trim(line.substr(eq + 1));
        auto num = [&](int& out, int lo, int hi) {
            try {
                out = std::clamp(std::stoi(val), lo, hi);
            } catch (...) {}
        };
        auto flag = [&](bool& out) { out = val == "true" || val == "1" || val == "yes"; };
        if (key == "toggleKey") {
            if (int k = parseKey(val)) cfg.toggleKey = k;
        } else if (key == "reelDelayMin") num(cfg.reelDelayMin, 0, 14);
        else if (key == "reelDelayMax") num(cfg.reelDelayMax, 0, 14);
        else if (key == "recastDelayMin") num(cfg.recastDelayMin, 4, 200);
        else if (key == "recastDelayMax") num(cfg.recastDelayMax, 4, 200);
        else if (key == "minDurability") num(cfg.minDurability, 0, 64);
        else if (key == "watchdogTicks") num(cfg.watchdogTicks, 200, 12000);
        else if (key == "serverDetect") flag(cfg.serverDetect);
        else if (key == "chatMessages") flag(cfg.chatMessages);
        else if (key == "debugLog") flag(cfg.debugLog);
        else if (key == "inputMode") cfg.input = val == "mouse" ? Config::Input::Mouse : val == "gamemode" ? Config::Input::GameMode : Config::Input::Inject;
    }
}

// ---------------------------------------------------------------- state

enum class State { Off, Waiting, Reeling, Recasting };

std::atomic<bool>     toggleRequested{false};
std::atomic<bool>     biteSignal{false};
std::atomic<bool>     waitingForBite{false};      // read by the server thread
std::atomic<int64_t>  localPlayerUid{INT64_MIN};  // read by the server thread
std::atomic<int>      lastBiteSource{0};          // 1 = packet, 2 = server
std::atomic<uint64_t> serverSeenMs{0};            // last time the server reported our hook

// Client-thread-only state.
State state          = State::Off;
int   stateTicks     = 0;
int   lastServerHook = 0;

void notify(LocalPlayer& player, std::string const& msg) {
    self->getLogger().info("{}", msg);
    if (!cfg.chatMessages) return;
    try {
        player.displayClientMessage("§b[AutoFishing]§r " + msg, std::nullopt);
    } catch (...) {}
}

bool isOwnHook(Actor const& hook, LocalPlayer const& player) {
    if (!hook.isType(ActorType::FishingHook)) return false;
    auto owner = hook.getSourceUniqueID();
    if (owner.rawID != -1 && owner.rawID != 0) return owner == player.getOrCreateUniqueID();
    // Owner not synced to the client: fall back to proximity.
    return hook.distanceToSqr(player) < 48.0f * 48.0f;
}

void signalBite(int source) {
    if (biteSignal.exchange(true)) return;
    lastBiteSource.store(source, std::memory_order_relaxed);
}

// ---------------------------------------------------------------- hooks

LL_TYPE_INSTANCE_HOOK(
    FishEventPacketHook,
    ll::memory::HookPriority::Normal,
    ClientNetworkHandler,
    &ClientNetworkHandler::$handle,
    void,
    ::NetworkIdentifier const& source,
    ::ActorEventPacket const&  packet
) {
    origin(source, packet);
    try {
        auto event = packet.mEventId;
        if ((int)event < 11 || (int)event > 14) return;
        auto client = ll::service::getClientInstance();
        if (!client) return;
        auto* player = client->getLocalPlayer();
        if (!player) return;
        auto* hook = player->getLevel().getRuntimeEntity(packet.mRuntimeId, false);
        if (!hook || !isOwnHook(*hook, *player)) return;
        if (cfg.debugLog) self->getLogger().info("hook event {} data {}", (int)event, (int)packet.mData);
        // In solo the server-side hook state is exact; only use packets when it is not available.
        if (GetTickCount64() - serverSeenMs.load(std::memory_order_relaxed) < 2000) return;
        // Observed on 1.26.60: Tease(14) = random nibbles while waiting, Fishpos(12) = fish swimming over,
        // Hooktime(13) = the fish is hooked (sent exactly when the catch window opens).
        if (event == ActorEvent::FishhookHooktime) signalBite(1);
    } catch (...) {}
}

LL_TYPE_INSTANCE_HOOK(
    ServerHookTick,
    ll::memory::HookPriority::Normal,
    FishingHook,
    &FishingHook::postNormalTick,
    void
) {
    origin();
    if (!cfg.serverDetect) return;
    try {
        auto uid = localPlayerUid.load(std::memory_order_relaxed);
        if (uid == INT64_MIN || getSourceUniqueID().rawID != uid) return;
        // The client's own copy of the hook ticks too (all fields 0); only the integrated server's copy counts.
        if (getLevel().isClientSide()) return;
        serverSeenMs.store(GetTickCount64(), std::memory_order_relaxed);
        int hooked = mTimeUntilHooked, lured = mTimeUntilLured, nibble = mTimeUntilNibble;
        if (cfg.debugLog && (hooked > 0 || lured > 0 || nibble > 0)) {
            static int pH = -1, pL = -1, pN = -1;
            if ((hooked > 0) != (pH > 0) || (lured > 0) != (pL > 0) || (nibble > 0) != (pN > 0))
                self->getLogger().info("server hook: untilHooked={} untilLured={} nibble={}", hooked, lured, nibble);
            pH = hooked, pL = lured, pN = nibble;
        }
        // nibble > 0 is the window in which reeling in catches the fish.
        if (nibble > 0 && waitingForBite.load(std::memory_order_acquire)) signalBite(2);
    } catch (...) {}
}

bool gameFocused() {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

bool rightHeld = false;

Config::Input heldBy = Config::Input::Inject;

void sendRight(bool down) {
    if (heldBy == Config::Input::Inject) {
        auto& dev = Mouse::_instance();
        dev.feed(
            MouseAction::ActionRight,
            down ? MouseAction::DataDown : MouseAction::DataUp,
            dev._x,
            dev._y,
            0,
            0,
            false
        );
    } else {
        INPUT in{};
        in.type       = INPUT_MOUSE;
        in.mi.dwFlags = down ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP;
        SendInput(1, &in, sizeof(INPUT));
    }
}

void releaseRight() {
    if (!rightHeld) return;
    try {
        sendRight(false);
    } catch (...) {}
    rightHeld = false;
}

bool inGameScreen() {
    try {
        auto client = ll::service::getClientInstance();
        if (!client) return false;
        auto screen = client->getTopScreenName();
        return screen == "hud_screen" || screen == "in_game_play_screen";
    } catch (...) {
        return false;
    }
}

// Returns false when the click could not be sent yet (retry next tick).
bool useRod(LocalPlayer& player) {
    if (cfg.input != Config::Input::GameMode) {
        if (rightHeld || !inGameScreen()) return false;
        if (cfg.input == Config::Input::Mouse && !gameFocused()) return false;
        heldBy = cfg.input;
        try {
            sendRight(true);
        } catch (...) {
            return false;
        }
        rightHeld = true; // released on the next tick so the game sees a real press
        return true;
    }
    auto& stack = const_cast<ItemStack&>(player.getSelectedItem());
    auto* mode  = player.mGameMode.get();
    if (!mode) return false;
    return mode->useItem(stack, HandSlot::Mainhand);
}

// Returns an error message when fishing must stop, otherwise nullopt.
std::optional<std::string> checkRod(LocalPlayer& player) {
    auto const& stack = player.getSelectedItem();
    if (stack.isNull() || stack.getTypeName() != "minecraft:fishing_rod") return "釣り竿を持っていないので停止しました";
    if (auto* item = stack.mItem.get()) {
        int max = item->getMaxDamage();
        if (max > 0 && max - stack.getDamageValue() <= cfg.minDurability)
            return "竿の耐久が残り少ないので停止しました";
    }
    return std::nullopt;
}

std::mt19937 rng{std::random_device{}()};
int          phaseTarget = 0; // ticks to spend in the current Reeling/Recasting phase

// Average of two uniform draws: centred around the middle with occasional fast/slow reactions.
int pickDelay(int lo, int hi) {
    std::uniform_int_distribution<int> d(lo, hi);
    return (d(rng) + d(rng) + 1) / 2;
}

void setState(State s) {
    state       = s;
    stateTicks  = 0;
    phaseTarget = s == State::Reeling   ? pickDelay(cfg.reelDelayMin, cfg.reelDelayMax)
                : s == State::Recasting ? pickDelay(cfg.recastDelayMin, cfg.recastDelayMax)
                : s == State::Waiting   ? cfg.watchdogTicks + pickDelay(0, cfg.watchdogTicks / 4)
                                        : 0;
    if (s == State::Waiting) biteSignal.store(false);
    waitingForBite.store(s == State::Waiting, std::memory_order_release);
}

void stop(LocalPlayer& player, std::string const& why) {
    if (state == State::Off) return;
    setState(State::Off);
    notify(player, why);
}

// Polled from the client tick: the LL key event does not fire for every key (e.g. F8).
void pollToggleKey() {
    static bool wasDown = false;
    SHORT       st      = GetAsyncKeyState(cfg.toggleKey);
    bool        down    = (st & 0x8000) != 0;
    bool        pressed = (down && !wasDown) || (!down && (st & 1)); // catch taps shorter than a tick
    wasDown             = down;
    if (!pressed || !gameFocused()) return;
    try {
        auto client = ll::service::getClientInstance();
        if (!client) return;
        auto screen = client->getTopScreenName();
        if (screen != "hud_screen" && screen != "in_game_play_screen") { // ignore chat/menus
            static int logged = 0;
            if (logged++ < 10) self->getLogger().info("toggle key ignored on screen '{}'", screen);
            return;
        }
    } catch (...) {
        return;
    }
    self->getLogger().info("toggle key pressed");
    toggleRequested.store(true);
}

LL_TYPE_INSTANCE_HOOK(
    LocalPlayerTick,
    ll::memory::HookPriority::Normal,
    LocalPlayer,
    &LocalPlayer::$normalTick,
    void
) {
    origin();
    try {
        auto& player = *this;
        localPlayerUid.store(player.getOrCreateUniqueID().rawID, std::memory_order_relaxed);
        static bool tickLogged = false;
        if (!tickLogged) {
            tickLogged = true;
            self->getLogger().info("local player tick hook active");
        }

        releaseRight();
        pollToggleKey();
        if (toggleRequested.exchange(false)) {
            if (state == State::Off) {
                if (auto err = checkRod(player)) {
                    notify(player, *err);
                } else {
                    setState(State::Waiting);
                    notify(player, "オン（先にウキを投げておいてください）");
                }
            } else {
                stop(player, "オフ");
            }
        }
        if (state == State::Off) return;

        if (auto err = checkRod(player)) {
            stop(player, *err);
            return;
        }
        ++stateTicks;

        switch (state) {
        case State::Waiting:
            if (biteSignal.load() && stateTicks > 20) {
                if (cfg.debugLog) self->getLogger().info("bite (source {})", lastBiteSource.load());
                setState(State::Reeling);
            } else if (biteSignal.load()) {
                biteSignal.store(false); // stale signal right after a cast
            } else if (stateTicks >= phaseTarget) {
                if (cfg.debugLog) self->getLogger().info("watchdog recast");
                setState(State::Reeling);
            }
            break;
        case State::Reeling:
            if (stateTicks >= phaseTarget) {
                if (!useRod(player)) break;
                if (cfg.debugLog) self->getLogger().info("reel after {} ticks", stateTicks);
                setState(State::Recasting);
            }
            break;
        case State::Recasting:
            if (stateTicks >= phaseTarget) {
                if (!useRod(player)) break;
                if (cfg.debugLog) self->getLogger().info("cast after {} ticks", stateTicks);
                setState(State::Waiting);
            }
            break;
        default:
            break;
        }
    } catch (...) {}
}

// ---------------------------------------------------------------- mod

class AutoFishingMod {
public:
    bool load() {
        self = ll::mod::NativeMod::current().get();
        loadConfig();
        normalizeConfig();
        return true;
    }

    bool enable() {
        if (LocalPlayerTick::hook() != 0) return false;
        if (FishEventPacketHook::hook() != 0) {
            LocalPlayerTick::unhook();
            return false;
        }
        if (ServerHookTick::hook() != 0) self->getLogger().warn("server-side hook detection unavailable");

        auto& bus   = ll::event::EventBus::getInstance();
        exitListener = bus.emplaceListener<ll::event::client::ClientExitLevelEvent>(
            [](auto&) {
                releaseRight();
                state = State::Off;
                waitingForBite.store(false, std::memory_order_release);
                biteSignal.store(false);
                toggleRequested.store(false);
                localPlayerUid.store(INT64_MIN, std::memory_order_relaxed);
                serverSeenMs.store(0, std::memory_order_relaxed);
            },
            ll::event::EventPriority::Normal,
            ll::mod::NativeMod::current()
        );
        loaded.store(true);
        self->getLogger().info("AutoFishing enabled (toggle key 0x{:X})", cfg.toggleKey);
        return true;
    }

    bool disable() {
        loaded.store(false);
        waitingForBite.store(false, std::memory_order_release);
        auto& bus = ll::event::EventBus::getInstance();
        if (keyListener) bus.removeListener(keyListener);
        if (exitListener) bus.removeListener(exitListener);
        keyListener = exitListener = nullptr;
        releaseRight();
        ServerHookTick::unhook();
        FishEventPacketHook::unhook();
        LocalPlayerTick::unhook();
        state = State::Off;
        biteSignal.store(false);
        toggleRequested.store(false);
        localPlayerUid.store(INT64_MIN, std::memory_order_relaxed);
        serverSeenMs.store(0, std::memory_order_relaxed);
        return true;
    }

private:
    ll::event::ListenerPtr keyListener, exitListener;
};

AutoFishingMod mod;

} // namespace

LL_REGISTER_MOD(AutoFishingMod, mod)
