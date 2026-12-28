# Changes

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
