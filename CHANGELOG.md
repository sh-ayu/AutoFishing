# Changelog

All notable changes to **AutoFishing (LeviLamina Client)** are documented in this file.

## [1.0.0] - 2026-11-27

Initial release for **Minecraft: Bedrock Edition 1.26.60.5 / LeviLamina Client 26.60.x**.

### Added
- **Bite detection**
  - Servers: `ClientNetworkHandler::handle(ActorEventPacket)` reacts to `FishhookHooktime` (13) for the local player's own hook (owner ID, with a proximity fallback).
  - Single-player: `FishingHook::postNormalTick` reads `mTimeUntilNibble` on the integrated server; packet detection is skipped while this is available.
- **Reel & recast state machine** on `LocalPlayer::normalTick`: wait → reel → recast, with a watchdog recast when nothing bites.
- **Real right-click input** (`inputMode = mouse`): press and release are sent on separate ticks, only while the game window is focused and no menu or chat is open. `gamemode` mode is kept for single-player.
- **Randomized delays**: reel, recast and watchdog delays are drawn from configurable ranges (average of two uniform samples).
- **Safety stops**: rod not in main hand, low durability, leaving the world.
- **Toggle key** (default Right Shift), polled directly so it works even when another mod consumes the key event; ignored outside the in-game HUD.
- `config.ini` generated on first launch, optional chat messages and debug logging.
