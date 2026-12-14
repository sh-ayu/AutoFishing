# Changelog

All notable changes to **AutoFishing (LeviLamina Client)** are documented in this file.

## [1.0.4] - 2026-12-14

### Fixed

- Fix `lip install`: depend on `github.com/LiteLDev/LeviLamina` with a version range instead of the removed `#client` variant / an exact version. No code changes; the DLL is the same as in v1.0.3.

## [1.0.3] - 2026-11-29

### Fixed
- The single-player bite check read the client thread's fishing state from the integrated server thread without synchronization; it now uses an atomic flag that is set only while waiting for a bite, so a bite can no longer be signalled while reeling or recasting.
- `toggleKey` values written as `0xNN` are now validated: trailing garbage or codes outside `0x01`–`0xFE` fall back to the default key instead of being used as-is.
- Leaving a world or disabling the mod now also clears the pending toggle, the bite signal and the server-hook timestamp, so a new session starts clean.

### Changed
- README: to fish while using another window, turn off `pause_menu_on_focus_lost` in the game settings; otherwise the pause menu opens when the window loses focus and fishing stops.

## [1.0.2] - 2026-11-29

### Fixed
- Bites were never detected on servers: the client's own copy of the fishing hook also runs `FishingHook::postNormalTick`, which made the mod think the integrated server was available and ignore the server's `FishhookHooktime` packet. Only the integrated server's hook (non-client level) now counts for single-player detection.

## [1.0.1] - 2026-11-27

### Changed
- Lip package logo is now the fishing rod icon (`logo.png`) instead of the author avatar. No code changes.

## [1.0.0] - 2026-11-27

Initial release for **Minecraft: Bedrock Edition 1.26.60.5 / LeviLamina Client 26.60.x**.

### Added
- **Bite detection**
  - Servers: `ClientNetworkHandler::handle(ActorEventPacket)` reacts to `FishhookHooktime` (13) for the local player's own hook (owner ID, with a proximity fallback).
  - Single-player: `FishingHook::postNormalTick` reads `mTimeUntilNibble` on the integrated server; packet detection is skipped while this is available.
- **Reel & recast state machine** on `LocalPlayer::normalTick`: wait → reel → recast, with a watchdog recast when nothing bites.
- **Right-click injection** (`inputMode = inject`, default): press and release are fed into `MouseDevice::feed` on separate ticks, so it works while the game window is in the background and the client sends the normal item-use packets. Skipped while a menu, chat or the inventory is open.
  - `mouse` (OS-level `SendInput`, window must be focused) and `gamemode` (direct `GameMode::useItem`, debugging only) are kept as alternatives.
- **Randomized delays**: reel, recast and watchdog delays are drawn from configurable ranges (average of two uniform samples).
- **Safety stops**: rod not in main hand, low durability, leaving the world.
- **Toggle key** (default Right Shift), polled directly so it works even when another mod consumes the key event; ignored outside the in-game HUD.
- `config.ini` generated on first launch, optional chat messages and debug logging.
