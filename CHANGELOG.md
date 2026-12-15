# Changelog

## 0.1.9

- Fork fix: background auto-reapply (armour/clothes reset) and the save guard now make native calls with PHONE_NATIVE_ANY_TIME. Without it calls only ran while the phone was out, so with the phone closed each stage remove waited and timed out after 20 s and the copied head/body never came back (real-device log 2026-12-16). Manual copies still run on the phone script for donor ownership.
- Re-apply only removes/adds pieces that actually differ, retries a failed piece once, then logs and skips it instead of aborting the whole look
- Version label fixed: the 0.1.8 build still showed 0.1.7 in the log and app info

## 0.1.7

- Fork build (gmydxw1): long nearby names wrap onto two lines instead of overlapping the row label
- Copy log export: pedswap.log records donor name, model ID, part, look K/T, outfit pieces, height and walk, plus the player result; the remembered choice is also written to /data/pedswap/remembered.txt
- Stale recovery records no longer lock the app after switching character, reloading or respawning; the old record is cleared and the current look becomes the starting point
- Remembered look auto-reapply: if armour, clothes changes or a mission reset the copied head/body in the same session, it is staged back on (clothes are not forced over armour); detections and attempts are logged
- Whole look is built piece by piece on the protagonist's staged look, head first, with a head-piece check and automatic restore, instead of applying the donor's look request directly (teeth-only head on some variants)

## 0.1.6

- **Needs [FruitBasket 0.2.9](https://github.com/hadobedo/FruitBasket/releases/latest),** update FruitBasket too
- Changing your look, height or walk should be much quicker, and you no longer see the ped pop up in front of you while it copies them
- Says when you already walk like them

## 0.1.5

- **Their walk is back!** Copy how someone walks from Change my look. Back to my own look puts your walk back too

## 0.1.4

- **The list has 1401 peds now instead of 500!**
- Fixed copying a ped's look saying it couldn't confirm the new ped
- Become a ped and walk changes are off for now, since the game could save with the wrong character. Before updating, switch back to Jason or Lucia and reset your look with the old version

## 0.1.3

- **PedSwitcher has its own icon on the phone's home screen now!** Needs FruitBasket 0.2.5, so update that too

## 0.1.2

- Works with FruitBasket 0.2.3, which fixes saves failing to load. Update FruitBasket too

## 0.1.1

- PedSwitcher now has its own icon in FruitBasket's Get Apps and Installed lists

## 0.1

- First release. Needs FruitBasket 0.2.0+ and GTA VI 01.002.001 (PPSA38500). Make a manual save before playing as another ped. Some peds don't spawn yet. While you're another ped, autosaves are skipped; a pause-menu save brings Jason or Lucia back for it.
