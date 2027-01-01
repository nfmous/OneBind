# OneBind 1.3.1

**One key for every mod menu.** OneBind is a small [VISE](https://github.com/letilav0/VISE) plugin. Press F6 and it lists every installed mod that has a menu of its own. Pick one and it opens. Back out of it and the list is there again, ready for the next one.

No more remembering which mod sits on which key, and no more two mods fighting over the same one.

![Press F6: every mod menu in one list](docs/images/1-open-the-list.png)

![Pick a mod: its own menu opens, with its own controls](docs/images/2-pick-a-mod.png)

![Back out: the list is there again, ready for the next one](docs/images/3-back-to-the-list.png)

*Tested with VISE 1.1.0, game build 1.0.2.1.*

## What it does

- **Finds mods by itself.** Mods need no support for OneBind and nothing has to be registered.
- **Frees up keys.** Turn off a mod's own key, and another mod can use it.
- **Opens any of them from one list,** with keyboard, mouse or controller.
- **Comes back when you back out,** so you can go through several menus in a row.
- **Hands over completely.** Once a mod's menu is open, every key except F6 goes to that mod, and its controls are its own.
- **Leaves mods alone.** No mod file is changed, and what a mod draws is not altered.

## Install

1. Close the game.
2. Open the `bin` folder that has `vise_core.dll` in it.
3. Copy the `plugins` and `scripts` folders from [OneBind1.3.1.zip](release/OneBind1.3.1.zip) into it.
4. Start the game and press F6.

Keep the file names. The `!!` makes OneBind load before the mods it lists.

To remove it, delete `plugins\!!OneBind.asi`, `plugins\!!OneBind.ini` and `scripts\OneBind.luau`. Every mod goes back to its own key.

## Use

| | Keyboard and mouse | Controller |
|---|---|---|
| Open or close the list | F6 | Hold both stick clicks |
| Move | Up / Down, or point | D-pad or left stick |
| Open a mod | Enter or click | A / Cross |
| Back to the list | The mod's own back key | The mod's own back button |
| Close everything | F6 | Hold both stick clicks |
| Set a mod's key | K | |
| Turn a mod's own key off or on | F | |
| Add a mod menu | A, or **Add a mod menu** at the bottom of the list | **Add a mod menu**, then a keyboard for the name and key |
| Customize the look | C, or **Customize** at the bottom of the list | **Customize** at the bottom of the list |

The controller works in the list itself. Whether it works inside a mod's menu is up to that mod.

If a row says **Set key**, OneBind could not find the key that opens that mod. Select it, press the key once, and it is remembered.

## Turn off a mod's own key

Two mods on the same key, or a key you want for something else? Select the mod in the list and press F. The row shows **Only here**: its own key no longer opens it, but OneBind does. Press F again to turn the key back on.

- Other mods on that key keep working, and your choice is remembered.
- While you are in a menu you opened from OneBind, the mod's own key still closes it.
- It does not work for menus you added yourself, because OneBind has to press their key as a keyboard would.

## Add a mod menu yourself

For a menu OneBind did not find, including one from a mod that does not use VISE:

1. Press A in the list.
2. Type a name and press Enter.
3. Press the key that opens the mod's menu. Ctrl, Shift and Alt can go with it.
4. Press Enter to add it to the list.

To change or remove it later, select it and press K, or click **Edit**.

These entries work differently from the mods OneBind finds:

- **OneBind often can't tell if such a menu is open or closed.** It tries to return when you close it. If it doesn't, press F6.
- OneBind presses the key as a keyboard would, so any other mod that uses the same key reacts too.
- A mod that ignores simulated key presses will not open this way.

How it knows when to return, without pressing anything to find out:

- If the menu is a window of its own over the game, OneBind returns when that window is gone.
- If not, OneBind returns when you press the key that closes the menu. That is the menu's own key, or the **Close key** you set.
- It waits until the game is in front, no key is held and no other mod's menu is open. If you are already busy playing, it stays away.
- Closing OneBind yourself never brings it back.

It can return too early if the close key also goes back a page, and it won't return if you close a menu without a window by mouse or controller. Turn off **Return here after it** for an entry where this gets in the way.

## Customize

Press C in the list. The options open beside it, and every change shows at once:

- **Font:** Inter, Vice Script, Neon Tube, Comic Book, Executive, Autobahn, Supercar, Muscle or Grand Tourer.
- **Font size:** 80% to 150%.
- **File names** and **letter icons:** show or hide them.
- **Colors:** eight themes, or your own panel, text, highlight and accent colors.
- **Panel opacity** and **round corners.**
- **Check for updates:** on or off.
- **Reset the look:** puts the original look back.

## Settings

`plugins\!!OneBind.ini` is written on the first start.

| Setting | Default | |
|---|---|---|
| `MenuKey` | `F6` | The key that opens the list: a name such as `Delete`, or a Windows key code. Change it while the game is closed |
| `ControllerOpens` | `1` | `0` turns the stick shortcut off |
| `CheckForUpdates` | `1` | `0` turns the update check off. **Check for updates** in Customize does the same |
| `[Look]` | | What you chose in Customize |
| `[Keys]` | | Keys you set yourself, one line per mod |
| `[OnlyHere]` | | Mods whose own key is turned off |
| `[Menus]` | | Menus you added yourself, for example `My mod = Ctrl+F9`. Optional after the key: `, close Esc` and `, stay away` |

## Updates

When the game starts, OneBind asks GitHub which release is the newest. If yours is older, a message at the right of the screen says so for about ten seconds:

> **OneBind**
> 1.2.1 -> 1.3.1
> Get updates @ github.com/nfmous/OneBind

Nothing is downloaded or installed, and the request carries nothing about you or your mods. To turn it off, use **Check for updates** in Customize.

## What is listed

- Plugins (`.asi`) that listen for keys and draw on VISE's overlay.
- Plugins that read the keyboard themselves, if their settings file names a menu key. They appear once the game is running and they have asked for that key. If such a mod also draws its menu itself, OneBind returns when you press its menu key again. If it doesn't, press F6.
- VISE's own menu, with the pages other mods add to it.
- Scripts in `scripts` that name their menu key, for example `menu_key = "F12"`.

- Menus you added yourself.

Not found by itself: mods that draw their own overlay outside VISE, and the launcher's own menu. You can [add those yourself](#add-a-mod-menu-yourself) if a key opens them.

## How it works

1. **It loads first.** VISE starts each plugin by looking up its start function. OneBind stands in for that lookup, in memory only, and gives every later plugin a copy of VISE's function table in which registering a key or a drawing callback passes through OneBind. That is how it knows which mods have a menu.
2. **It finds the key** in the mod's INI file or script.
3. **It presses that key for that one mod.** Other plugins on the same key do not notice. Scripts run together in VISE, so scripts that share a key open together. This is also why several mods can share F6: they no longer get it from the keyboard, only from OneBind.
4. **It notices when the menu closes.** A menu is a lot of extra text. OneBind counts how much text a mod draws, and when that drops back to what it was before, the list returns. The text itself goes straight from the mod to VISE.

While the list is open, the game gets no keyboard, mouse or controller input. If a future VISE starts plugins in another way, `vise.log` says "cannot see other mods" and everything else runs as usual.

## Known limits

- Mods with their own controller shortcut keep it. If one also uses both stick clicks, both menus open: turn off one of the two shortcuts.
- If all of VISE's 16 shared canvases are in use by other mods, OneBind shows its text in VISE's font instead of Inter.

## Build

Needs Visual Studio's C++ tools and VISE's `vise.h`. Set `VISE_SDK` to the folder that holds it and run `build.cmd`. The result is in `dist`.

## Changes

See [CHANGELOG.md](https://github.com/nfmous/OneBind/blob/main/CHANGELOG.md).

## License

[MIT](LICENSE). VISE and the Inter font are listed in [THIRD-PARTY.md](THIRD-PARTY.md).
