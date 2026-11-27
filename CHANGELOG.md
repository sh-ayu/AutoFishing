# Changelog

All notable changes to **AutoFishing (LeviLamina Client)** are documented in this file.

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
