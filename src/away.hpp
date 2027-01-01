// Coming back after a menu the player added by hand, or one a mod draws itself. OneBind cannot see such a menu, so it
// watches for one of two things, and never presses anything to find out:
//  - a window that appeared over the game right after the key press, and is gone again
//  - if there was none: the player pressing the key that closes the menu
// Whenever that leaves doubt it stays away, and MenuKey opens it as always.
#pragma once
struct Seen {
  HWND window;
  DWORD pid;
  bool onTop;
};
RECT areaInFront() {
  RECT r{};
  GetWindowRect(GetForegroundWindow(), &r);
  return r;
}
RECT (*gameArea)() = areaInFront;
vector<Seen> windowsOver(const RECT &area) { // asks Windows only, never the programs, so none can hold us up
  struct Look {
    const RECT &area;
    vector<Seen> found;
  } look{area, {}};
  EnumWindows([](HWND h, LPARAM p) -> BOOL {
    auto &look = *(Look *)p;
    RECT r, both;
    if (!IsWindowVisible(h) || IsIconic(h) || !GetWindowRect(h, &r) || r.right - r.left < 40 || r.bottom - r.top < 40 ||
        !IntersectRect(&both, &r, &look.area))
      return TRUE;
    DWORD hidden = 0; // windows can be "visible" and still not shown
    DwmGetWindowAttribute(h, DWMWA_CLOAKED, &hidden, sizeof hidden);
    wchar_t name[64] = L"";
    GetClassNameW(h, name, 64);
    if (hidden || !wcscmp(name, L"Windows.UI.Core.CoreWindow") || !wcscmp(name, L"tooltips_class32") ||
        !wcsncmp(name, L"TaskSwitcher", 12) || !wcscmp(name, L"XamlExplorerHostIslandWindow")) // notifications, tips, Alt+Tab
      return TRUE;
    Seen s{h, 0, (GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0};
    GetWindowThreadProcessId(h, &s.pid);
    look.found.push_back(s);
    return TRUE;
  }, (LPARAM)&look);
  return look.found;
}
struct Away {
  bool on = false;
  Mod mod;
  AddedMenu menu;
  RECT area{};
  vector<Seen> before;  // there already when the key was pressed
  vector<DWORD> owners; // programs that showed a new window right after
  double at = 0, looked = 0, front = 0, gone = 0, escape = 0, due = 0, tried = 0;
  bool armed = false, down = false, settled = false, wasOpen = false;
} away; // guarded by nav
constexpr double Opens = 1.5; // how long a menu may take to show its window

void watchFor(const Mod &m) { // just before its key is pressed
  lock_guard<recursive_mutex> lock(nav);
  away = {};
  if (m.kind == Added && (m.slot < 0 || m.slot >= int(added.size()) || !added[m.slot].comeBack))
    return;
  away.mod = m;
  if (m.kind == Added)
    away.menu = added[m.slot];
  else
    away.menu.vk = m.vk;
  away.area = gameArea();
  away.before = windowsOver(away.area);
  away.at = away.front = clockNow();
  away.on = true;
}
void passAway() { // a mod that opens from OneBind only still gets its key while its menu may be open
  lock_guard<recursive_mutex> lock(nav);
  if (state == Inside)
    return;
  const bool its = away.on && away.mod.blind && only.count(away.mod.file) && !(away.escape && clockNow() - away.escape > 5);
  passSlot = its ? away.mod.slot : -1;
  passVk = its ? away.mod.vk : 0;
}
bool chordDown(int vk, int mods) {
  auto held = [](int k) { return (realAsync(k) & 0x8000) != 0; };
  return vk && held(vk) && (!(mods & VISE_KEY_MOD_CTRL) || held(VK_CONTROL)) &&
         (!(mods & VISE_KEY_MOD_SHIFT) || held(VK_SHIFT)) && (!(mods & VISE_KEY_MOD_ALT) || held(VK_MENU));
}
bool otherMenuOpen() { // one the player opened meanwhile
  Mod vise;
  vise.kind = ViseMenu;
  if (isOpen(vise))
    return true;
  for (int i = 0, n = used; i < n; i++)
    if (slots[i].lastAt > away.at && slots[i].meter.busy())
      return true;
  return false;
}
void comeBack(double dt) { // once per frame
  lock_guard<recursive_mutex> lock(nav);
  if (!away.on)
    return;
  if (state != Closed) { // the player was faster
    away.on = false;
    return;
  }
  const double t = clockNow();
  const bool front = gameInFront();
  if (!front)
    away.front = 0;
  else if (!away.front)
    away.front = t;

  if (!away.due && t - away.looked >= .1) { // the windows
    away.looked = t;
    auto fresh = windowsOver(away.area);
    auto has = [](const vector<Seen> &list, const Seen &s) {
      return any_of(list.begin(), list.end(), [&](auto &o) { return o.window == s.window && o.pid == s.pid; });
    };
    auto stale = [&](const Seen &s) { return has(away.before, s); };
    const auto now = fresh;
    fresh.erase(remove_if(fresh.begin(), fresh.end(), stale), fresh.end());
    auto &own = away.owners;
    if (t - away.at < Opens) {
      for (auto &s : fresh)
        if (find(own.begin(), own.end(), s.pid) == own.end())
          own.push_back(s.pid);
    } else if (own.empty() && !away.settled && away.looked - away.at < Opens + .3 && front) {
      // Nothing came, but a window over the game went: the menu was open, and the press closed it.
      away.settled = true;
      for (auto &s : away.before)
        if (s.onTop && s.pid != GetCurrentProcessId() && !has(now, s))
          away.due = t, away.wasOpen = true;
    }
    if (!own.empty()) {
      bool open = any_of(fresh.begin(), fresh.end(), [&](auto &s) { return find(own.begin(), own.end(), s.pid) != own.end(); });
      if (open)
        away.gone = 0;
      else if (!away.gone)
        away.gone = t;
      // Some hide while another program is in front: give them time to show again.
      if (away.gone && t - away.gone > .3 && away.front && t - away.front > .6)
        away.due = t;
    }
  }

  if (!away.due && away.owners.empty() && front) { // no window: the closing key
    auto &m = away.menu;
    const bool down = chordDown(m.closeVk, m.closeMods) || chordDown(m.vk, m.mods);
    if (!away.armed)
      away.armed = t - away.at > .25 && !down; // our own press is over
    else if (down && !away.down) {
      if (away.escape && t - away.escape > 5) // Esc has probably closed it long ago, and this opens it again
        away.on = false;
      else
        away.due = t;
    } else if (realAsync(VK_ESCAPE) & 0x8000 || realAsync(VK_BACK) & 0x8000)
      away.escape = t;
    else
      for (int k : {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN, VK_NUMPAD2, VK_NUMPAD4, VK_NUMPAD5, VK_NUMPAD6, VK_NUMPAD8})
        if (realAsync(k) & 0x8000) // still finding their way around in it
          away.escape = 0;
    away.down = down;
    if (t - away.at > 300) // closed some other way, most likely
      away.on = false;
  }

  if (away.on && away.due && front && t - away.due > .25) {
    if (otherMenuOpen())
      return;
    if (handsOff() && !padBits && !chordDown(away.menu.closeVk, 0) && !chordDown(away.menu.vk, 0)) {
      target = away.mod;
      note = away.wasOpen ? target.name + " was open already, so its key closed it." : "";
      showList();
    } else if ((away.tried += dt) > 3) // busy playing: do not pop up in the middle of that
      away.on = false;
  }
}
