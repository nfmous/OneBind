# Changes

## 1.3.1

### New

- **Turn off a mod's own key.** Select a mod in the list and press F. Its own key stops opening it, so another mod can use that key, and only OneBind opens it. Press F again to turn the key back on. It is off for every mod until you choose it.
- **Key clashes are shown.** If two mods in the list open with the same key, OneBind says so when you select one.
- **More mods are found.** OneBind now also lists plugins that read the keyboard themselves, if their settings file names a menu key, and finds settings files kept in a folder with the mod's name.

### Fixed

- **The controller did nothing in OneBind while Windows reported Num Lock, Caps Lock or Scroll Lock as held.**
- **Scripts that share a key no longer open together** when you pick one of them in OneBind.
- Many more key names are read from mods and settings files, Print Screen and left or right Shift, Ctrl and Alt can open OneBind, and some keys of menus you added are no longer pressed as their number pad twin.

## 1.2.1

### Fixed

- **Scripts whose menu opens with Delete or some other keys were missing from the list.** OneBind only knew a few keys, written one way. It now also finds `"DEL"`, Page Up, Page Down, the number pad's key codes and more, and keys written straight into the script.
- **Changing the open key in the settings file.** Lines such as `MenuKey=Delete`, without spaces around the `=`, were ignored, and F6 stayed. Extra spaces, quotes, a comment after the key and Windows's own key names, such as `Suppr`, now work too. If OneBind still can't read the key, it says so in `vise.log` and keeps what you wrote.

## 1.2

### New

- **Add a mod menu.** Put menus OneBind does not find in the list yourself, including ones from mods that do not use VISE. Press A in the list, type a name and press the key that opens the menu. Ctrl, Shift and Alt can go with it. To change or remove an entry, press K on it or click **Edit**.
- **Return after added menus.** OneBind tries to come back when you close a menu you added. It often can't tell if such a menu is open or closed, so if it doesn't return, press F6. Each entry has its own **Close key** and can have the return turned off.

### Fixed

- **Long diagonal lines across the screen.** On some setups the small arrows in OneBind were stretched right across the picture.
- Number pad keys showed as letters, and one you had set for a mod was saved as the wrong key. If you set one before, set it again.

## 1.1.1

- **Customize menu:** fonts, font size, file names, letter icons, themes, colors, panel opacity and round corners.
- **Update check** when the game starts. It can be turned off.

## 1.0

- First release.
