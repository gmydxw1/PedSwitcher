# PedSwitcher

<p align="center">
  <img src="docs/readme/banner.jpg" alt="PedSwitcher: the main menu and Change my look on the GTA VI phone, with a photo of two peds holding hands" width="100%">
</p>

A [FruitBasket](https://github.com/hadobedo/FruitBasket/releases/latest) phone app for GTA VI: play as another ped, or copy a ped's clothes, body, head, walk or height onto Jason or Lucia.

<p align="center">
  <img src="docs/readme/run.gif" alt="Running around with a ped's walk" width="70%">
</p>

<p align="center">
  <img src="docs/readme/sunset.jpg" alt="Playing as a ped in town at sunset" width="48%">
  <img src="docs/readme/woods.jpg" alt="Two peds in the woods" width="48%">
</p>

**Early release.** Make a manual save before playing as another ped. Some peds don't spawn yet.

## Requirements
- [FruitBasket](https://github.com/hadobedo/FruitBasket/releases/latest) 0.2.3 or newer
- GTA VI PPSA38500, version 01.002.001 (other versions are refused for now)

## Install
1. Install the latest [FruitBasket](https://github.com/hadobedo/FruitBasket/releases/latest).
2. Install PedSwitcher from Get Apps in FruitBasket.

Offline, or if you prefer: send `install-pedswap.elf` from [Releases](../../releases/latest) to port 9021 while FruitBasket is running. It installs PedSwitcher to the phone.

## Saving as another ped
While you play as another ped, autosaves are skipped. A save from the pause menu brings Jason or Lucia back for the save, then puts you back as the ped. You can turn this off in Settings; saves then happen as the ped.

## Build
```
cd pedswap-app
make FB=/path/to/FruitBasket release
```
Needs the [PS5 payload SDK](https://github.com/ps5-payload-dev/sdk) and [FruitBasket 0.2.3](https://github.com/hadobedo/FruitBasket/tree/v0.2.3).

## License
GPL-3.0
