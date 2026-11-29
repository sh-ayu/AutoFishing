<img src="logo.png" alt="AutoFishing" width="128" align="right">

# AutoFishing (LeviLamina Client)

[日本語版 README はこちら (README.ja.md)](README.ja.md)

A lightweight native C++20 client mod for **Minecraft: Bedrock Edition 1.26.60.5** with **LeviLamina Client (26.60.x)** that automates fishing: it reels in the moment a fish bites and casts again, with randomized human-like delays.

---

## Compatibility

- **Minecraft: Bedrock Edition**: `1.26.60.5` (Windows x64 / GDK)
- **LeviLamina Client**: `26.60.x`
- **Worlds**: Single-player, LAN and dedicated servers.
  - In single-player the integrated server's hook state is read directly (exact).
  - On servers the bite is detected from the hook's `ActorEventPacket` (`FishhookHooktime`) sent by the server.

> **Note:** Many public servers forbid automation. Check the server's rules (or ask the owner) before using this mod in multiplayer.

---

## Usage

1. Hold a fishing rod in your main hand and cast once by hand.
2. Press **Right Shift** to turn AutoFishing on. It reels in on every bite and recasts automatically.
3. Press **Right Shift** again to turn it off.

The toggle key is ignored while chat or any menu is open. Status messages are shown in chat (Japanese).

The rod is used by feeding a right click into the game's own mouse input, so it keeps working while the game window is in the background. Nothing is clicked while the inventory, chat or any menu is open (a bite during that time is missed).

> **Fishing while you use another window**: turn **off** the game setting that opens the pause menu when the window loses focus (`pause_menu_on_focus_lost` in `options.txt`). If it is on, the pause menu opens as soon as you switch away and fishing stops.

### Automatic stop
- The fishing rod is no longer in your main hand
- The rod's remaining durability drops to `minDurability` or below
- You leave the world

If nothing bites for `watchdogTicks` (about 90 seconds by default), it reels in and casts again.

---

## Configuration

`mods/AutoFishing/config/config.ini` (created on first launch, restart the game to apply). 20 ticks = 1 second.

| Key | Default | Description |
|---|---|---|
| `toggleKey` | `RShift` | Toggle key: `A`-`Z`, `0`-`9`, `F1`-`F24`, `RShift`/`LShift`/`RCtrl`/`LCtrl`/`RAlt`, `Insert`/`Home`/`End`/`PageUp`/`PageDown`/`Delete`/`Pause`, or `0xNN` |
| `reelDelayMin` / `reelDelayMax` | `3` / `9` | Bite → reel delay, random each time. The fish stays hooked for only 15-30 ticks, so keep the max at 12 or below |
| `recastDelayMin` / `recastDelayMax` | `10` / `30` | Reel → recast delay, random each time |
| `minDurability` | `8` | Stop when the rod has this many uses left (or fewer) |
| `watchdogTicks` | `1800` | Recast if nothing bites for this long (+0-25% random) |
| `serverDetect` | `true` | In single-player, read the integrated server's hook state |
| `chatMessages` | `true` | Show status messages in chat |
| `debugLog` | `false` | Log hook events, bites and the delays used |
| `inputMode` | `inject` | `inject`: feed a right click into the game's mouse device (works in the background). `mouse`: OS-level right click via `SendInput` (window must be focused). `gamemode`: call `GameMode::useItem` directly (not sent to the server, so it fails even in single-player; debugging only) |

Delays are drawn as the average of two uniform samples, so most reactions land mid-range with occasional fast or slow ones.

---

## How it works

| Hook | Purpose |
|---|---|
| `ClientNetworkHandler::handle(ActorEventPacket)` | Bite detection on servers: `FishhookHooktime` (13) for the player's own hook |
| `FishingHook::postNormalTick` | Bite detection in single-player: `mTimeUntilNibble > 0` on the integrated server |
| `LocalPlayer::normalTick` | Toggle key polling and the wait → reel → recast state machine |
| `Mouse::_instance()` → `MouseDevice::feed` (call, not hook) | Right click injection: the same entry point real mouse input goes through, so the client sends the normal item-use packets |

Observed hook events on 1.26.60: `FishhookTease` (14) = random nibbles while waiting, `FishhookFishpos` (12) = fish swimming toward the hook, `FishhookHooktime` (13) = hooked (the catch window opens).

---

## Installation

### Via Lip (LeviMC)
```bash
lip install github.com/sh-ayu/AutoFishing
```

### Manual Installation
1. Install **LeviLamina Client** (`26.60.x`) for Minecraft Bedrock `1.26.60.5` (e.g., via LeviLauncher).
2. Download `AutoFishing-client-windows-x64.zip` from the GitHub Releases page.
3. Close Minecraft and extract the `AutoFishing` folder into your instance's `mods/` directory:
   ```text
   <Instance>/mods/AutoFishing/
     ├── AutoFishing.dll
     ├── manifest.json
     └── LICENSE
   ```
4. Launch Minecraft.

---

## Building from Source

### Prerequisites
- Windows x64, [xmake](https://xmake.io/) 3.0+, LLVM `clang-cl`, Visual Studio Build Tools (MSVC)
- Either the `levilamina` xmake client package (`--ll_sdk=package`) or local LeviLamina headers (`--ll_src=<path>`) + `sdk/LeviLamina.lib` (`--ll_sdk=fallback`, default)

### Build
```powershell
xmake f -p windows -a x64 -m release --ll_sdk=fallback -y
xmake build AutoFishing
```

The packaged mod output is generated in `bin/AutoFishing/`.

---

## License

Released under the **MIT License**. See [LICENSE](LICENSE) for details.
