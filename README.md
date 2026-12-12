# PedSwitcher

<p align="center">
  <img src="docs/readme/banner.jpg" alt="PedSwitcher: the main menu and Change my look on the GTA VI phone, with a photo of two peds holding hands" width="100%">
</p>

Use [FruitBasket](https://github.com/hadobedo/FruitBasket/releases/latest) on the GTA VI phone to copy another ped's clothes, body, head or height onto Jason or Lucia.

<p align="center">
  <img src="docs/readme/run.gif" alt="Running around with a ped's walk" width="70%">
</p>

<p align="center">
  <img src="docs/readme/sunset.jpg" alt="Playing as a ped in town at sunset" width="48%">
  <img src="docs/readme/woods.jpg" alt="Two peds in the woods" width="48%">
</p>

**Test build.** Stand-ins are off for now. The game could save with the wrong character. Walk changes are off too. The pictures above show the earlier release.

Before updating, use the old app to switch back to Jason or Lucia and reset your look. This build can't undo an old swap.

## Requirements
- [FruitBasket](https://github.com/hadobedo/FruitBasket/releases/latest) 0.2.3 or newer
- GTA VI PPSA38500, version 01.002.001 (other versions are refused for now)

## Install
1. Install the latest [FruitBasket](https://github.com/hadobedo/FruitBasket/releases/latest).
2. Install PedSwitcher from Get Apps in FruitBasket.

Offline, or if you prefer: send `install-pedswap.elf` from [Releases](../../releases/latest) to port 9021 while FruitBasket is running. It installs PedSwitcher to the phone.

## Changing your look
Open **Change my look** and pick someone nearby or a name from the list. If the app can't tell which ped it created, it leaves everyone alone. **Remove leftover peds** can only remove a ped the app can still identify as its own.

Use **Back to my own look** before switching characters. Missions can change your look too. PedSwitcher leaves saving to the game. Use a disposable offline save for testing.

## Build
```
cd pedswap-app
make FB=/path/to/FruitBasket release
```
Needs the [PS5 payload SDK](https://github.com/ps5-payload-dev/sdk) and [FruitBasket 0.2.3](https://github.com/hadobedo/FruitBasket/tree/v0.2.3).

## License
GPL-3.0
