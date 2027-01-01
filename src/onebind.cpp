// OneBind: one menu (F6) that lists every mod with a menu of its own and opens it.
//
// This file must sort before the other mods in plugins\ ("!!OneBind.asi"). VISE looks up each
// plugin's vise_plugin_init through GetProcAddress right before starting it. We
// stand in for that lookup, so every later plugin starts with a copy of its host
// table whose key and HUD slots pass through here. That tells us which mods have
// a menu, lets us press a mod's menu key for that mod alone, and shows (by what it
// draws) when its menu closes again. No mod is modified, on disk or in memory.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dwmapi.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>
#include <vise.h>
#include "canvasapi.h"
#include "padguard.hpp"

extern "C" IMAGE_DOS_HEADER __ImageBase;
namespace {
using namespace std;
namespace fs = filesystem;
#include "ui.hpp"

vise_host_api_v1 api{};
fs::path plugins, iniPath; // ...\plugins, ...\plugins\!!OneBind.ini
constexpr const char *Version = "1.3.1";

vise_str_view_t view(const char *s) { return {s, strlen(s)}; }
double seconds() {
  static LARGE_INTEGER f = [] { LARGE_INTEGER x; QueryPerformanceFrequency(&x); return x; }();
  LARGE_INTEGER t;
  QueryPerformanceCounter(&t);
  return double(t.QuadPart) / f.QuadPart;
}
double (*clockNow)() = seconds;
string lower(string s) {
  for (auto &c : s)
    c = char(tolower(uint8_t(c)));
  return s;
}
void say(const string &s) {
  if (api.log)
    api.log(api.ctx, VISE_LOG_INFO, view(("[OneBind] " + s).c_str()));
}

// ---- keys -------------------------------------------------------------------
const pair<const char *, int> keyNames[] = {
    {"INSERT", VK_INSERT}, {"INS", VK_INSERT}, {"HOME", VK_HOME}, {"END", VK_END},
    {"DELETE", VK_DELETE}, {"DEL", VK_DELETE}, {"PAGEUP", VK_PRIOR}, {"PGUP", VK_PRIOR},
    {"PAGEDOWN", VK_NEXT}, {"PGDN", VK_NEXT}, {"PAUSE", VK_PAUSE}, {"SCROLL", VK_SCROLL},
    {"TAB", VK_TAB}, {"GRAVE", VK_OEM_3}, {"TILDE", VK_OEM_3}};
// Read, but never shown or written: VISE's names for scripts, then Windows's own.
const pair<const char *, int> moreNames[] = {
    {"XBUTTON1", VK_XBUTTON1}, {"MOUSE4", VK_XBUTTON1}, {"XBUTTON2", VK_XBUTTON2}, {"MOUSE5", VK_XBUTTON2},
    {"MMB", VK_MBUTTON}, {"MOUSE3", VK_MBUTTON}, {"BACKSPACE", VK_BACK}, {"BACK", VK_BACK},
    {"ENTER", VK_RETURN}, {"RETURN", VK_RETURN}, {"SHIFT", VK_SHIFT}, {"CTRL", VK_CONTROL},
    {"CONTROL", VK_CONTROL}, {"ALT", VK_MENU}, {"MENU", VK_MENU}, {"CAPSLOCK", VK_CAPITAL},
    {"CAPS", VK_CAPITAL}, {"ESC", VK_ESCAPE}, {"ESCAPE", VK_ESCAPE}, {"SPACE", VK_SPACE},
    {"SPACEBAR", VK_SPACE}, {"LEFT", VK_LEFT}, {"UP", VK_UP}, {"RIGHT", VK_RIGHT}, {"DOWN", VK_DOWN},
    {"MULTIPLY", VK_MULTIPLY}, {"ADD", VK_ADD}, {"SUBTRACT", VK_SUBTRACT}, {"DECIMAL", VK_DECIMAL},
    {"DIVIDE", VK_DIVIDE}, {"LSHIFT", VK_LSHIFT}, {"RSHIFT", VK_RSHIFT}, {"LCTRL", VK_LCONTROL},
    {"LCONTROL", VK_LCONTROL}, {"RCTRL", VK_RCONTROL}, {"RCONTROL", VK_RCONTROL}, {"LALT", VK_LMENU},
    {"LMENU", VK_LMENU}, {"RALT", VK_RMENU}, {"RMENU", VK_RMENU}, {"SEMICOLON", VK_OEM_1},
    {"EQUALS", VK_OEM_PLUS}, {"PLUS", VK_OEM_PLUS}, {"COMMA", VK_OEM_COMMA}, {"MINUS", VK_OEM_MINUS},
    {"PERIOD", VK_OEM_PERIOD}, {"SLASH", VK_OEM_2}, {"LBRACKET", VK_OEM_4}, {"BACKSLASH", VK_OEM_5},
    {"RBRACKET", VK_OEM_6}, {"APOSTROPHE", VK_OEM_7},
    {"PRIOR", VK_PRIOR}, {"NEXT", VK_NEXT}, {"CAPITAL", VK_CAPITAL}, {"CLEAR", VK_CLEAR}, {"HELP", VK_HELP},
    {"SNAPSHOT", VK_SNAPSHOT}, {"PRINTSCREEN", VK_SNAPSHOT}, {"PRTSC", VK_SNAPSHOT}, {"PRTSCN", VK_SNAPSHOT},
    {"NUMLOCK", VK_NUMLOCK}, {"SCROLLLOCK", VK_SCROLL}, {"SEPARATOR", VK_SEPARATOR}, {"LWIN", VK_LWIN},
    {"RWIN", VK_RWIN}, {"APPS", VK_APPS}, {"OEM_1", VK_OEM_1}, {"OEM_2", VK_OEM_2}, {"OEM_3", VK_OEM_3},
    {"OEM_4", VK_OEM_4}, {"OEM_5", VK_OEM_5}, {"OEM_6", VK_OEM_6}, {"OEM_7", VK_OEM_7}, {"OEM_8", VK_OEM_8},
    {"OEM_102", VK_OEM_102}, {"OEM_PLUS", VK_OEM_PLUS}, {"OEM_COMMA", VK_OEM_COMMA},
    {"OEM_MINUS", VK_OEM_MINUS}, {"OEM_PERIOD", VK_OEM_PERIOD}};
int keyCode(string s) { // "F7", "0x76", "118", "VK_INSERT", "K", "NUMPAD5"
  for (auto &c : s)
    c = char(toupper(uint8_t(c)));
  if (s.rfind("VK_", 0) == 0)
    s = s.substr(3);
  if (s.size() > 1 && s[0] == 'F' && isdigit(uint8_t(s[1]))) {
    int n = atoi(s.c_str() + 1);
    return n >= 1 && n <= 24 ? VK_F1 + n - 1 : 0;
  }
  for (auto &[name, vk] : keyNames)
    if (s == name)
      return vk;
  for (auto &[name, vk] : moreNames)
    if (s == name)
      return vk;
  for (string pad : {"NUMPAD", "NUM"})
    if (s.size() == pad.size() + 1 && s.rfind(pad, 0) == 0 && isdigit(uint8_t(s.back())))
      return VK_NUMPAD0 + s.back() - '0';
  if (s.size() == 1 && isalpha(uint8_t(s[0])))
    return s[0];
  char *end = nullptr;
  long n = strtol(s.c_str(), &end, s.rfind("0X", 0) == 0 ? 16 : 10);
  return end != s.c_str() && !*end && n >= 8 && n < 255 ? int(n) : 0;
}
bool extended(int vk) { // keys whose scan code is shared with the number pad
  return (vk >= VK_PRIOR && vk <= VK_DOWN) || vk == VK_INSERT || vk == VK_DELETE || vk == VK_DIVIDE ||
         vk == VK_NUMLOCK || vk == VK_SNAPSHOT || vk == VK_APPS || vk == VK_LWIN || vk == VK_RWIN || vk == VK_SLEEP ||
         vk == VK_RCONTROL || vk == VK_RMENU || (vk >= VK_BROWSER_BACK && vk <= VK_LAUNCH_APP2);
}
bool modifier(int vk) { return (vk >= VK_SHIFT && vk <= VK_MENU) || (vk >= VK_LSHIFT && vk <= VK_RMENU); }
string keyName(int vk) {
  if (vk == VK_SNAPSHOT) // Windows has only its Alt+SysRq side
    return "Print Screen";
  if (vk >= VK_F1 && vk <= VK_F24)
    return "F" + to_string(vk - VK_F1 + 1);
  for (auto &[name, code] : keyNames)
    if (vk == code)
      return string(1, name[0]) + lower(name + 1);
  if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) // not a-z: those codes are the number pad
    return string(1, char(vk));
  wchar_t s[40]; // ";", "Num 5", "Space": as Windows calls it
  if (int n = GetKeyNameTextW(LONG(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC) << 16 | extended(vk) << 24), s, 40); n > 0)
    return Type::narrow(wstring(s, n));
  return "key " + to_string(vk);
}
string keySaved(int vk) { // a name keyCode() understands, or the key code
  auto s = keyName(vk);
  if (keyCode(s) != vk) {
    char code[8];
    snprintf(code, sizeof code, "0x%02X", vk);
    s = code;
  }
  return s;
}
// The key as a script or its stored data has it, where "5" is the key 5 and "[" is a key too.
int scriptKey(const string &s) {
  static const pair<char, int> signs[] = {
      {'-', VK_OEM_MINUS}, {'=', VK_OEM_PLUS}, {'[', VK_OEM_4}, {']', VK_OEM_6}, {';', VK_OEM_1}, {'\'', VK_OEM_7},
      {',', VK_OEM_COMMA}, {'.', VK_OEM_PERIOD}, {'/', VK_OEM_2}, {'\\', VK_OEM_5}, {'`', VK_OEM_3}};
  if (s.size() == 1 && isdigit(uint8_t(s[0])))
    return s[0];
  if (s == "\\\\") // a backslash inside quotes
    return VK_OEM_5;
  for (auto &[sign, vk] : signs)
    if (s.size() == 1 && s[0] == sign)
      return vk;
  return !s.empty() && isdigit(uint8_t(s[0])) ? 0 : keyCode(s);
}
// Keys that mostly do something inside a menu or in the game. A setting has to say plainly
// that one of these opens the menu: "menu_key", not "menu_key_up".
bool everyday(int vk) {
  return vk < VK_PAUSE || modifier(vk) || vk == VK_ESCAPE || vk == VK_SPACE || (vk >= VK_LEFT && vk <= VK_DOWN);
}
bool plainName(string k) {
  static const regex plain(R"((?:key)?(?:toggle|open|show)?(?:menu|overlay)?(?:toggle|open)?(?:hot)?(?:key|bind|vk)?(?:menu|toggle|open)?)");
  k = lower(k);
  k.erase(remove_if(k.begin(), k.end(), [](char c) { return c == '_' || c == ' ' || c == '.' || c == '-'; }), k.end());
  return regex_match(k, plain);
}
string trimmed(const string &s) {
  auto a = s.find_first_not_of(" \t\"'"), b = s.find_last_not_of(" \t\r\"'");
  return a == string::npos ? "" : s.substr(a, b - a + 1);
}
// A key in OneBind's own INI, as people write it: also Esc, a digit, "Page Up", and the
// name Windows has for it in the player's language ("Suppr"). Not for other mods' INIs,
// where such words can mean something else.
int ownKey(string s) {
  const string whole = s;
  s = trimmed(s);
  if (s.size() == 1 && isdigit(uint8_t(s[0])))
    return s[0];
  const string l = lower(s);
  if (l == "esc" || l == "escape")
    return VK_ESCAPE;
  if (l == "backspace")
    return VK_BACK;
  if (l == "suppr")
    return VK_DELETE;
  if (int vk = keyCode(s))
    return vk;
  string close = s;
  close.erase(remove_if(close.begin(), close.end(), [](char c) { return c == ' ' || c == '_'; }), close.end());
  if (int vk = keyCode(close))
    return vk;
  if (s == "~")
    return VK_OEM_3;
  if (s.empty() && !whole.empty()) // the ' key, which trimming took for a quote
    return whole.find_first_not_of("' \t\r") == string::npos ? VK_OEM_7 : 0;
  static const pair<const char *, int> sides[] = {
      {"leftshift", VK_LSHIFT}, {"rightshift", VK_RSHIFT}, {"leftctrl", VK_LCONTROL},
      {"rightctrl", VK_RCONTROL}, {"leftalt", VK_LMENU}, {"rightalt", VK_RMENU}};
  for (auto &[name, vk] : sides)
    if (lower(close) == name)
      return vk;
  if (!s.empty())
    for (int vk = VK_BACK; vk < 255; vk++) {
      wchar_t w[40];
      const UINT scan = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
      if (scan && GetKeyNameTextW(LONG(scan << 16 | extended(vk) << 24), w, 40) > 0 && !_wcsicmp(w, Type::wide(s).c_str()))
        return vk;
    }
  return 0;
}
const pair<const char *, int> modNames[] = {
    {"Ctrl+", VISE_KEY_MOD_CTRL}, {"Shift+", VISE_KEY_MOD_SHIFT}, {"Alt+", VISE_KEY_MOD_ALT}};
string chordName(int vk, int mods, bool saved = false) { // "Ctrl+F5"
  string s;
  for (auto &[name, bit] : modNames)
    if (mods & bit)
      s += name;
  return s + (saved ? keySaved(vk) : keyName(vk));
}
void readChord(string s, int &vk, int &mods) {
  mods = 0;
  for (bool more = true; more;) {
    more = false;
    for (auto &[name, bit] : modNames)
      if (lower(s).rfind(lower(name), 0) == 0)
        s = s.substr(strlen(name)), mods |= bit, more = true;
  }
  vk = ownKey(s);
}
string readText(const fs::path &p, size_t most = 2 << 20) {
  ifstream in(p, ios::binary);
  string s(most, 0);
  in.read(s.data(), most);
  s.resize(size_t(max<streamsize>(0, in.gcount())));
  return s;
}
// The key that opens a mod's menu, as its own INI states it.
int keyFromIni(const string &text) {
  static const regex line(R"re(^[ \t]*([A-Za-z_][\w .-]*?)[ \t]*=[ \t]*"?([A-Za-z0-9_]+)"?)re");
  static const regex chord(R"(^\s*\+)"); // Ctrl+F5 is not Ctrl
  int best = 0, score = 0;
  istringstream in(text);
  for (string row; getline(in, row);) {
    smatch m;
    if (!regex_search(row, m, line))
      continue;
    string k = lower(m[1]);
    auto has = [&](const char *s) { return k.find(s) != string::npos; };
    if (!(has("key") || has("vk") || has("bind")) || has("reload") || has("stop") ||
        has("block") || has("pad") || has("controller") || has("button") || has("close"))
      continue;
    int points = has("menu") ? 4 : has("toggle") ? 3 : has("open") ? 2 : has("overlay") ? 2
                 : k == "key" || k == "hotkey" ? 1 : 0;
    if (int vk = keyCode(m[2]); vk && points > score &&
        (isdigit(uint8_t(string(m[2])[0])) || !everyday(vk) || (plainName(k) && !regex_search(string(m.suffix()), chord))))
      best = vk, score = points;
  }
  return best;
}
// The key that opens a script's menu. The surest way of writing it wins, wherever it stands:
// a name that says so, then a press that switches a menu, then a plain "key".
int keyFromScript(const string &text) {
  static const regex named(R"re(\b((?:\w*(?:menu|toggle|open)_?(?:hot)?(?:key|bind)|key_?(?:menu|toggle|open))\w*)\s*=\s*(?:"([^"\s]{1,16})"|'([^'\s]{1,16})'|(0x[0-9a-f]+|\d+)\b))re", regex::icase);
  static const regex pressed(R"re(just_pressed\(\s*(?:"([^"\s]{1,16})"|'([^'\s]{1,16})')\s*\)\s*then\s+\w*(?:open|menu|visible|show)\w*\s*=\s*not\b)re", regex::icase);
  static const regex plain(R"((?:^|[\s{,(])(?:hot_?key|key)\s*=\s*["'](F\d{1,2}|INSERT|INS|HOME|END|DELETE|DEL)["'])", regex::icase);
  // Whether the script switches a menu on and off, so that even a letter must be its key.
  static const regex switches(R"(\b(?:\w+[._])?(?:is_?)?(?:menu_?)?(?:open|menu|visible|shown?)(?:_?menu)?\s*=\s*not\b)", regex::icase);
  for (sregex_iterator i(text.begin(), text.end(), named), end; i != end; ++i) {
    const string name = lower((*i)[1]), word = string((*i)[2]) + string((*i)[3]);
    if (name.find("pad") != string::npos || name.find("button") != string::npos || name.find("close") != string::npos)
      continue;
    if (word.empty()) {
      if (int vk = keyCode((*i)[4]); vk >= VK_PRIOR)
        return vk;
      continue;
    }
    const int vk = scriptKey(word);
    if (vk && ((word.size() > 1 && !everyday(vk)) || (plainName(name) && (name.find("menu") != string::npos || regex_search(text, switches)))))
      return vk;
  }
  smatch m;
  for (auto from = text.begin(); regex_search(from, text.end(), m, pressed); from = m.suffix().first) {
    const string word = string(m[1]) + string(m[2]), line = m[0];
    if (int vk = scriptKey(word); vk && ((word.size() > 1 && !everyday(vk)) || regex_search(line, switches)))
      return vk;
  }
  return regex_search(text, m, plain) ? keyCode(m[1]) : 0;
}

#include "look.hpp"
// ---- settings -----------------------------------------------------------------
int menuKey = VK_F6;
string unreadKey; // what the INI says for MenuKey, if that is no key OneBind knows
bool padOpens = true, checkUpdates = true;
map<string, int> taught; // file name -> key the player pressed for it
set<string> only;        // file names of mods that open from OneBind only: their own key is kept from them
struct AddedMenu {
  string name;
  int vk = 0, mods = 0;
  int closeVk = 0, closeMods = 0; // 0: the same key closes it
  bool comeBack = true;           // show the list again once it closes
};
vector<AddedMenu> added; // menus the player added by hand
mutex saveGate;
void save() {
  lock_guard<mutex> lock(saveGate);
  ofstream out(iniPath, ios::binary | ios::trunc);
  out << "[OneBind]\r\n; Opens OneBind. A name such as F6 or a Windows key code.\r\nMenuKey = "
      << (unreadKey.empty() ? keySaved(menuKey) : unreadKey) << "\r\n; 1 = holding both stick clicks opens it too\r\nControllerOpens = "
      << int(padOpens) << "\r\n; 1 = look on GitHub for a newer OneBind when the game starts\r\nCheckForUpdates = "
      << int(checkUpdates) << "\r\n\r\n[Look]\r\n";
  writeLook(out);
  out << "\r\n; Keys OneBind presses for mods that do not say theirs in an INI.\r\n[Keys]\r\n";
  for (auto &[name, vk] : taught)
    out << name << " = " << keySaved(vk) << "\r\n";
  out << "\r\n; Mods that open from OneBind only. Their own key does not reach them.\r\n[OnlyHere]\r\n";
  for (auto &name : only)
    out << name << " = 1\r\n";
  out << "\r\n; Menus you added yourself: name = key. Ctrl+, Shift+ and Alt+ can go before the key."
         "\r\n; After the key: \", close Esc\" if another key closes it, \", stay away\" if OneBind should not return by itself.\r\n[Menus]\r\n";
  for (auto &m : added)
    out << m.name << " = " << (m.vk ? chordName(m.vk, m.mods, true) : "none")
        << (m.closeVk ? ", close " + chordName(m.closeVk, m.closeMods, true) : "") << (m.comeBack ? "" : ", stay away") << "\r\n";
}
void load() {
  if (!fs::exists(iniPath))
    return save();
  istringstream in(readText(iniPath));
  bool keys = false, menus = false, here = false;
  for (string row; getline(in, row);) {
    while (!row.empty() && isspace(uint8_t(row.back())))
      row.pop_back();
    row.erase(0, min(row.size(), row.find_first_not_of(" \t")));
    if (row.empty() || row[0] == ';')
      continue;
    if (row[0] == '[') {
      keys = row == "[Keys]";
      menus = row == "[Menus]";
      here = row == "[OnlyHere]";
      continue;
    }
    auto eq = row.rfind(" = ");
    size_t after = eq + 3;
    if (eq == string::npos) { // typed by hand, without the spaces
      if (eq = row.rfind('='); eq == string::npos)
        continue;
      after = eq + 1;
    }
    string k = row.substr(0, eq), v = row.substr(after);
    while (!k.empty() && isspace(uint8_t(k.back())))
      k.pop_back();
    if (auto note = v.find(" ;"); note != string::npos)
      v.erase(note);
    v = trimmed(v);
    int vk = ownKey(v);
    if (menus) {
      AddedMenu m; // kept without a key too: the list then asks for one
      m.name = k;
      istringstream parts(v);
      string part;
      getline(parts, part, ',');
      readChord(part, m.vk, m.mods);
      while (getline(parts, part, ',')) {
        part.erase(0, part.find_first_not_of(' '));
        if (lower(part).rfind("close ", 0) == 0)
          readChord(part.substr(6), m.closeVk, m.closeMods);
        else if (lower(part) == "stay away")
          m.comeBack = false;
      }
      added.push_back(m);
    } else if (keys) {
      if (vk)
        taught[k] = vk;
    } else if (here) {
      if (v != "0")
        only.insert(k);
    } else if (readLook(k, v))
      continue;
    else if (k == "MenuKey")
      vk ? void(menuKey = vk) : void(unreadKey = v);
    else if (k == "ControllerOpens")
      padOpens = v != "0";
    else if (k == "CheckForUpdates")
      checkUpdates = v != "0";
  }
}

#include "update.hpp"

// ---- how much a mod draws ----------------------------------------------------
// A menu shows up as extra text over what the mod draws anyway.
struct Meter {
  double margin = 4;            // extra drawing that means "a menu"
  atomic<uint32_t> count{0};    // since the last frame
  double now = 0, base = 1e9;   // base: what it drew just before its key was pressed
  void frame() { // on the overlay thread, once per frame
    now = max(double(count.exchange(0)), now * .6); // rides over skipped frames
    if (now < .5)
      now = 0;
  }
  bool busy() const { return now >= base + margin; }
  bool shrank() const { return now <= base - margin; }
};

// ---- mods ------------------------------------------------------------------
constexpr int Slots = 64;
enum Kind { Plugin, Script, ViseMenu, Added }; // Added: by the player, by hand
struct Hook {
  int slot;
  void *fn, *user;
  vise_handle_t handle;
};
struct Slot {
  HMODULE module = nullptr;
  string file, name;
  vise_plugin_entry_fn init = nullptr;
  vise_plugin_shutdown_fn stop = nullptr;
  alignas(16) unsigned char table[2048]{};
  vise_host_api_v1 real{};
  Meter meter;
  int lastVk = 0; // for learning which key opens it
  double lastAt = -9;
  bool wasBusy = false;
  decltype(&GetAsyncKeyState) asyncWas = nullptr, stateWas = nullptr; // set if it asks Windows for keys itself
  atomic<bool> pollMenu{false}; // listed, and that is the only way it gets keys
  atomic<bool> viaPoll{false};  // it takes keys both ways, and its menu key this way
  atomic<bool> asked[256]{};    // the keys it has asked for
  atomic<int> pollVk{0}, pollNew{0}; // the key OneBind presses for it now
  atomic<int> quietVk{0};       // its own menu key, when that is kept from it
} slots[Slots];
atomic<int> used{0};
mutex gate; // hooks
vector<unique_ptr<Hook>> keys, huds;

struct Mod {
  Kind kind = Plugin;
  int slot = -1; // Added: which of the added menus
  string file, name;
  int vk = 0, mods = 0;
  bool blind = false; // a plugin that draws its menu itself, where OneBind can't see it
};
vector<Mod> mods; // rebuilt whenever OneBind opens
Meter scripts;
bool scriptsSeen = false; // the scripts' drawing passes through us
HMODULE viseMenu = nullptr, luau = nullptr;

// ---- OneBind's state ------------------------------------------------------------
enum State { Closed, Listing, Waiting, Inside };
atomic<int> state{Closed};
enum Page { ListPage, LookPage, ColourPage, EntryPage };
atomic<int> page{ListPage}; // while Listing
Mod target;                // Waiting: about to open. Inside: open now
double since = 0;
bool seenOpen = false, asking = false;
double gone = 0, backAt = 0;
int row = 0;
string note;
atomic<double> escapeUntil{0};
recursive_mutex nav; // everything above from here on

// ---- keys kept from mods that open from OneBind only -------------------------------
atomic<bool> quietScripts[256]; // kept from at least one script
mutex scriptGate;               // the next three
map<int, set<string>> quietFiles; // from which
string passScript, pressScript; // the script whose key passes, and the one OneBind presses for
atomic<bool> quietStale{true};
double quietAt = -9;
atomic<int> passVk{0}, passSlot{-1}; // while such a mod is open from here, its key is its alone
bool keptFrom(int slot, int vk) { // not for scripts, see scriptAsync
  if (vk <= 0 || vk > 255)
    return false;
  if (vk == passVk)
    return slot != passSlot;
  return slot >= 0 && slots[slot].quietVk == vk;
}

bool swallow(uint32_t vk) { return int(vk) == menuKey || state == Listing || state == Waiting; }

void VISE_CALL keyWrap(void *user, uint32_t vk, int32_t down, uint32_t mods) {
  auto h = (Hook *)user;
  if (down && swallow(vk))
    return;
  if (int(vk) == menuKey)
    return;
  if ((down || vk == VK_SNAPSHOT) && keptFrom(h->slot, int(vk))) // Print Screen only comes as it is let go
    return;
  auto &s = slots[h->slot];
  if (down && !(mods & VISE_KEY_MOD_REPEAT)) {
    s.lastVk = int(vk);
    s.lastAt = clockNow();
    if (state == Closed)
      s.meter.base = s.meter.now;
  }
  if (h->fn)
    ((vise_key_fn)h->fn)(h->user, vk, down, mods);
}

// The mod's HUD callback gets the overlay's own drawing table with the two text
// calls counted. Each becomes a few instructions that count and then jump to the
// original, so the call still comes from the mod and its arguments are untouched.
struct Counted {
  void *text = nullptr, *textPx = nullptr; // the originals
  unsigned char *code = nullptr;           // a page of its own, never changed once in use
};
constexpr int PxAt = 64;
unsigned char *counted(int slot, void *text, void *textPx) {
  static mutex door;
  static vector<Counted> made[Slots];
  lock_guard<mutex> lock(door);
  for (auto &c : made[slot])
    if (c.text == text && c.textPx == textPx)
      return c.code;
  if (made[slot].size() >= 8) // the overlay keeps changing its functions
    return nullptr;
  auto page = (unsigned char *)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
  if (!page)
    return nullptr;
  auto write = [&](unsigned char *p, void *original, int alphaAt) {
    auto put = [&](initializer_list<int> b) { for (int x : b) *p++ = uint8_t(x); };
    auto ptr = [&](void *v) { memcpy(p, &v, 8); p += 8; };
    put({0x49, 0x83, 0x79, 0x08, 0x00, 0x74, 23});               // empty text: do not count
    put({0x81, 0x7C, 0x24, alphaAt, 0x0A, 0xD7, 0xA3, 0x3C, 0x7E, 13}); // nor alpha <= .02
    put({0x48, 0xB8}), ptr(&slots[slot].meter.count);            // mov rax, &count
    put({0xF0, 0xFF, 0x00});                                     // lock inc dword [rax]
    put({0x48, 0xB8}), ptr(original);                            // mov rax, original
    put({0xFF, 0xE0});                                           // jmp rax
  };
  write(page, text, 0x48);
  write(page + PxAt, textPx, 0x50);
  DWORD old;
  if (!VirtualProtect(page, 4096, PAGE_EXECUTE_READ, &old)) {
    VirtualFree(page, 0, MEM_RELEASE);
    return nullptr;
  }
  FlushInstructionCache(GetCurrentProcess(), page, 4096);
  made[slot].push_back({text, textPx, page});
  return page;
}
void VISE_CALL hudWrap(void *user, const vise_draw_api_v1 *d) {
  auto h = (Hook *)user;
  if (!h->fn)
    return;
  alignas(16) unsigned char copy[1024];
  if (d->size > sizeof copy || d->size < offsetof(vise_draw_api_v1, measure_text)) {
    ((vise_hud_fn)h->fn)(h->user, d);
    return;
  }
  memcpy(copy, d, d->size);
  auto mine = (vise_draw_api_v1 *)copy;
  bool px = d->size >= offsetof(vise_draw_api_v1, draw_text_px) + sizeof(void *) && d->draw_text_px;
  if (auto code = counted(h->slot, (void *)d->draw_text, px ? (void *)d->draw_text_px : nullptr)) {
    if (d->draw_text)
      mine->draw_text = (decltype(mine->draw_text))code;
    if (px)
      mine->draw_text_px = (decltype(mine->draw_text_px))(code + PxAt);
  }
  ((vise_hud_fn)h->fn)(h->user, mine);
}

template <class F>
vise_status_t enlist(int s, vector<unique_ptr<Hook>> &list, F add, void *ctx, void *fn,
                     void *user, void *wrap, vise_handle_t *out) {
  auto h = make_unique<Hook>(Hook{s, fn, user, {}});
  vise_handle_t handle{};
  auto r = add(ctx, wrap, h.get(), &handle);
  if (out)
    *out = handle;
  if (r != VISE_OK)
    return r;
  h->handle = handle;
  lock_guard<mutex> lock(gate);
  quietStale = true;
  list.push_back(move(h)); // kept for good: the host may still be inside it
  return r;
}
void retire(int s, vector<unique_ptr<Hook>> &list, vise_handle_t handle) {
  lock_guard<mutex> lock(gate);
  for (auto &h : list)
    if (h->slot == s && h->handle.id == handle.id && h->handle.generation == handle.generation)
      h->fn = nullptr;
}
template <int S> struct Gate {
  static vise_status_t VISE_CALL addKey(void *c, vise_key_fn fn, void *u, vise_handle_t *out) {
    if (!fn)
      return slots[S].real.register_key(c, fn, u, out);
    return enlist(S, keys, [](void *c, void *f, void *u, vise_handle_t *o) {
      return slots[S].real.register_key(c, (vise_key_fn)f, u, o); }, c, (void *)fn, u,
      (void *)keyWrap, out);
  }
  static vise_status_t VISE_CALL addHud(void *c, vise_hud_fn fn, void *u, vise_handle_t *out) {
    if (!fn)
      return slots[S].real.register_hud(c, fn, u, out);
    return enlist(S, huds, [](void *c, void *f, void *u, vise_handle_t *o) {
      return slots[S].real.register_hud(c, (vise_hud_fn)f, u, o); }, c, (void *)fn, u,
      (void *)hudWrap, out);
  }
  static vise_status_t VISE_CALL dropKey(void *c, vise_handle_t h) {
    auto r = slots[S].real.unregister_key(c, h);
    if (r == VISE_OK)
      retire(S, keys, h);
    return r;
  }
  static vise_status_t VISE_CALL dropHud(void *c, vise_handle_t h) {
    auto r = slots[S].real.unregister_hud(c, h);
    if (r == VISE_OK)
      retire(S, huds, h);
    return r;
  }
  static vise_status_t VISE_CALL init(const vise_host_api_v1 *host, vise_plugin_info_v1 *info) {
    auto &s = slots[S];
    constexpr size_t need = offsetof(vise_host_api_v1, unregister_key) + sizeof(void *);
    if (!host || host->abi_major != 1 || host->size < need || host->size > sizeof s.table)
      return s.init(host, info); // unknown host: stay out of the way
    memcpy(&s.real, host, min<size_t>(sizeof s.real, host->size));
    memcpy(s.table, host, host->size);
    auto t = (vise_host_api_v1 *)s.table;
    if (t->register_key && t->unregister_key)
      t->register_key = addKey, t->unregister_key = dropKey;
    if (t->register_hud && t->unregister_hud)
      t->register_hud = addHud, t->unregister_hud = dropHud;
    auto r = s.init(t, info);
    if (r == VISE_OK && info && info->name.data && info->name.len && info->name.len < 80)
      s.name.assign(info->name.data, info->name.len);
    return r;
  }
  static void VISE_CALL stop(const vise_host_api_v1 *host) {
    auto &s = slots[S];
    if (s.stop)
      s.stop(((vise_host_api_v1 *)s.table)->size ? (vise_host_api_v1 *)s.table : host);
    lock_guard<mutex> lock(gate);
    for (auto list : {&keys, &huds})
      for (auto &h : *list)
        if (h->slot == S)
          h->fn = nullptr;
  }
};
template <int... I> auto gates(integer_sequence<int, I...>) {
  return array<pair<vise_plugin_entry_fn, vise_plugin_shutdown_fn>, sizeof...(I)>{
      {{Gate<I>::init, Gate<I>::stop}...}};
}
const auto thunks = gates(make_integer_sequence<int, Slots>{});

// ---- the scripts' drawing ------------------------------------------------------
// VISE hands the script runtime a size-tagged table of overlay functions. Each
// becomes "count one, jump to the original", which works whatever its arguments.
using SetBridge = int64_t(VISE_CALL *)(void *);
SetBridge setBridge = nullptr;
void *stub(void *original) {
  static map<void *, void *> made;
  static unsigned char *page = nullptr, *at = nullptr;
  if (auto it = made.find(original); it != made.end())
    return it->second;
  if (!page) {
    page = at = (unsigned char *)VirtualAlloc(nullptr, 8192, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!page)
      return nullptr;
  }
  if (at + 32 > page + 8192)
    return nullptr;
  // mov rax,&count / lock inc dword [rax] / mov rax,original / jmp rax
  auto p = at;
  auto put = [&](initializer_list<int> b) { for (int x : b) *p++ = uint8_t(x); };
  auto ptr = [&](void *v) { memcpy(p, &v, 8); p += 8; };
  put({0x48, 0xB8}), ptr(&scripts.count);
  put({0xF0, 0xFF, 0x00});
  put({0x48, 0xB8}), ptr(original);
  put({0xFF, 0xE0});
  made[original] = at;
  auto made_ = at;
  at += 32;
  return made_;
}
void lockStubs(void *any, bool writable) {
  DWORD old;
  if (any)
    VirtualProtect((void *)((uintptr_t)any & ~uintptr_t(0xffff)), 8192,
                   writable ? PAGE_READWRITE : PAGE_EXECUTE_READ, &old);
}
int64_t VISE_CALL bridgeWrap(void *table) {
  static unsigned char copy[4096];
  static void *page = nullptr;
  static bool failed = false;
  uint32_t size = table ? *(uint32_t *)table : 0;
  if (!size || size > sizeof copy || size < 0x88 || failed)
    return setBridge(table);
  lockStubs(page, true);
  memcpy(copy, table, size);
  auto core = GetModuleHandleW(L"vise_core.dll");
  int n = 0;
  for (size_t at = 8; at + 8 <= size; at += 8) {
    void *p;
    memcpy(&p, copy + at, 8);
    MEMORY_BASIC_INFORMATION m;
    if (!p || !VirtualQuery(p, &m, sizeof m) || m.AllocationBase != (void *)core ||
        !(m.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE)))
      continue;
    if (auto s = stub(p)) {
      memcpy(copy + at, &s, 8);
      page = s;
      n++;
    }
  }
  lockStubs(page, false);
  FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
  if (!n)
    return setBridge(table);
  scriptsSeen = true;
  return setBridge(copy);
}

// ---- mods that ask Windows for the key themselves ---------------------------------
// VISE's own menu and the script runtime. Each sees the real keyboard, except that the
// key OneBind presses for it looks down for a moment.
SHORT(WINAPI *realAsync)(int) = GetAsyncKeyState;
atomic<int> fakeVk{0}, scriptVk{0};
SHORT asyncFor(int vk, int pressed, int slot) {
  if (vk && vk == pressed)
    return SHORT(0x8001);
  if (vk == menuKey)
    return 0;
  if (state == Listing || state == Waiting || keptFrom(slot, vk))
    return 0;
  return realAsync(vk);
}
int viseSlot = -1;
SHORT WINAPI asyncWrap(int vk) { return asyncFor(vk, fakeVk, viseSlot); }
#include "caller.hpp"
SHORT WINAPI scriptAsync(int vk) { // the script runtime, for one script at a time
  const bool pressed = vk && vk == scriptVk, pass = vk && vk == passVk, quiet = vk > 0 && vk < 256 && quietScripts[vk];
  if (!pressed && !pass && !quiet) {
    static atomic<int> turn{0};
    if (!caller::learned && caller::tries > 0 && ++turn % 7 == 0)
      caller::script(luau);
    return asyncFor(vk, 0, -1);
  }
  const string who = caller::script(luau); // "" if unknown: then it could be any of them
  lock_guard<mutex> lock(scriptGate);
  if (pressed && (who.empty() || who == pressScript))
    return SHORT(0x8001);
  if (vk == menuKey || state == Listing || state == Waiting)
    return 0;
  if (pass ? passSlot >= 0 || !(who.empty() || who == passScript) : quiet && (who.empty() || quietFiles[vk].count(who)))
    return 0;
  return realAsync(vk);
}
// Any other plugin that asks Windows. It gets the plain answer, unless OneBind presses the key
// for it or keeps the key from it.
SHORT pollFor(int slot, int vk, SHORT real) {
  auto &s = slots[slot];
  if (vk > 0 && vk < 256 && !s.asked[vk] && !s.asked[vk].exchange(true))
    quietStale = true;
  if (vk && vk == s.pollVk)
    return SHORT(0x8000 | s.pollNew.exchange(0)); // "pressed since you last asked" is true once
  if (keptFrom(slot, vk) || (s.pollMenu && (vk == menuKey || state == Listing || state == Waiting)))
    return 0;
  return real;
}
template <int S> SHORT WINAPI pollAsync(int vk) { // Windows is always asked, so that no old press is left over for later
  auto was = slots[S].asyncWas;
  return pollFor(S, vk, was && was != GetAsyncKeyState ? was(vk) : realAsync(vk));
}
template <int S> SHORT WINAPI pollState(int vk) {
  auto was = slots[S].stateWas;
  return pollFor(S, vk, (was ? was : GetKeyState)(vk));
}
template <int... I> auto pollers(integer_sequence<int, I...>) {
  return array<pair<decltype(&GetAsyncKeyState), decltype(&GetKeyState)>, sizeof...(I)>{{{pollAsync<I>, pollState<I>}...}};
}
const auto polls = pollers(make_integer_sequence<int, Slots>{});
bool scriptKeys = false; // the script runtime asks us
FARPROC(WINAPI *luauRealProc)(HMODULE, LPCSTR) = GetProcAddress;
FARPROC WINAPI luauProc(HMODULE m, LPCSTR name) { // it looks the function up on first use
  auto f = luauRealProc(m, name);
  return f && (ULONG_PTR(name) >> 16) && !strcmp(name, "GetAsyncKeyState") ? (FARPROC)scriptAsync : f;
}
bool swapImport(HMODULE module, const char *name, void *to, void **original) {
  auto b = (unsigned char *)module;
  auto nt = (IMAGE_NT_HEADERS *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
  auto &dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
  if (!dir.VirtualAddress)
    return false;
  for (auto d = (IMAGE_IMPORT_DESCRIPTOR *)(b + dir.VirtualAddress); d->Name; d++) {
    if (!d->OriginalFirstThunk)
      continue;
    auto names = (IMAGE_THUNK_DATA *)(b + d->OriginalFirstThunk);
    auto calls = (void **)(b + d->FirstThunk);
    for (; names->u1.AddressOfData; names++, calls++) {
      if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal) ||
          strcmp((char *)((IMAGE_IMPORT_BY_NAME *)(b + names->u1.AddressOfData))->Name, name))
        continue;
      DWORD old;
      if (!VirtualProtect(calls, sizeof *calls, PAGE_READWRITE, &old))
        return false;
      if (*calls != to) {
        *original = *calls;
        InterlockedExchangePointer(calls, to);
      }
      VirtualProtect(calls, sizeof *calls, old, &old);
      return true;
    }
  }
  return false;
}

// The same for functions a module only looks up on first use.
bool swapDelayed(HMODULE module, const char *name, void *to) {
  auto b = (unsigned char *)module;
  auto nt = (IMAGE_NT_HEADERS *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
  auto &dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DELAY_IMPORT];
  if (!dir.VirtualAddress)
    return false;
  for (auto d = (IMAGE_DELAYLOAD_DESCRIPTOR *)(b + dir.VirtualAddress); d->DllNameRVA; d++) {
    if (!d->Attributes.RvaBased)
      continue;
    auto names = (IMAGE_THUNK_DATA *)(b + d->ImportNameTableRVA);
    auto calls = (void **)(b + d->ImportAddressTableRVA);
    for (; names->u1.AddressOfData; names++, calls++) {
      if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal) ||
          strcmp((char *)((IMAGE_IMPORT_BY_NAME *)(b + names->u1.AddressOfData))->Name, name))
        continue;
      DWORD old;
      if (!VirtualProtect(calls, sizeof *calls, PAGE_READWRITE, &old))
        return false;
      InterlockedExchangePointer(calls, to);
      VirtualProtect(calls, sizeof *calls, old, &old);
      return true;
    }
  }
  return false;
}

// ---- standing in for VISE's lookup ----------------------------------------------
FARPROC(WINAPI *realProc)(HMODULE, LPCSTR) = nullptr;
bool caught = false;
fs::path pathOf(HMODULE m) {
  wchar_t p[32768];
  DWORD n = GetModuleFileNameW(m, p, DWORD(size(p)));
  return fs::path(wstring(p, n));
}
int slotFor(HMODULE m) {
  int n = used;
  auto file = pathOf(m).filename().u8string();
  for (int i = 0; i < n; i++)
    if (slots[i].file == file) {
      slots[i].module = m; // the same mod, loaded again
      return i;
    }
  if (n >= Slots)
    return -1;
  slots[n].module = m;
  slots[n].file = file;
  slots[n].name = fs::u8path(file).stem().u8string();
  used = n + 1;
  return n;
}
FARPROC WINAPI procWrap(HMODULE m, LPCSTR name) {
  auto r = realProc(m, name);
  if (!r || (ULONG_PTR(name) >> 16) == 0 || m == (HMODULE)&__ImageBase)
    return r;
  const DWORD error = GetLastError();
  if (!strcmp(name, "vise_plugin_init") || !strcmp(name, "vise_plugin_shutdown")) {
    int s = slotFor(m);
    if (s >= 0 && name[12] == 'i') {
      slots[s].init = (vise_plugin_entry_fn)r;
      r = (FARPROC)thunks[s].first;
      auto file = lower(slots[s].file);
      if (file == "vise-menu.asi" &&
          (swapImport(m, "GetAsyncKeyState", (void *)asyncWrap, (void **)&realAsync) ||
           swapDelayed(m, "GetAsyncKeyState", (void *)asyncWrap)))
        viseMenu = m, viseSlot = s;
      if (file == "vise-luau.asi") {
        luau = m;
        scriptKeys = swapImport(m, "GetProcAddress", (void *)luauProc, (void **)&luauRealProc);
      }
      if (file != "vise-menu.asi" && file != "vise-luau.asi") {
        auto &t = slots[s];
        void *was = nullptr;
        if (swapImport(m, "GetAsyncKeyState", (void *)polls[s].first, &was)) {
          if (was)
            t.asyncWas = (decltype(t.asyncWas))was;
        } else if (swapDelayed(m, "GetAsyncKeyState", (void *)polls[s].first))
          t.asyncWas = GetAsyncKeyState;
        was = nullptr;
        if (swapImport(m, "GetKeyState", (void *)polls[s].second, &was)) {
          if (was)
            t.stateWas = (decltype(t.stateWas))was;
        } else if (swapDelayed(m, "GetKeyState", (void *)polls[s].second))
          t.stateWas = GetKeyState;
      }
    } else if (s >= 0) {
      slots[s].stop = (vise_plugin_shutdown_fn)r;
      r = (FARPROC)thunks[s].second;
    }
  } else if (!strcmp(name, "vise_luau_set_ui_bridge")) {
    setBridge = (SetBridge)r;
    r = (FARPROC)bridgeWrap;
  }
  SetLastError(error);
  return r;
}

// ---- which mods have a menu ------------------------------------------------------
string dropExtension(const string &f) { return fs::u8path(f).stem().u8string(); }
int keyOf(const Mod &m) {
  error_code e;
  if (m.kind == ViseMenu) {
    wchar_t base[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    static const regex vk(R"re("toggle_vk"\s*:\s*(\d+))re");
    smatch found;
    if (n && n < MAX_PATH) {
      auto text = readText(fs::path(base) / "VISE" / "vise-menu-settings.json");
      if (regex_search(text, found, vk))
        if (int k = keyCode(found[1]))
          return k;
    }
    return VK_F4;
  }
  if (auto it = taught.find(m.file); it != taught.end())
    return it->second;
  if (m.kind == Plugin) { // next to it, or in a folder with its name
    const auto name = dropExtension(m.file);
    for (auto &n : {name, name.substr(min(name.size(), name.find_first_not_of('!')))})
      for (auto &p : {plugins / fs::u8path(n + ".ini"), plugins / fs::u8path(n) / fs::u8path(n + ".ini")})
        if (int k = n.empty() ? 0 : keyFromIni(readText(p)))
          return k;
    return 0;
  }
  auto folder = plugins.parent_path() / "scripts";
  // A key changed inside the script's own menu is kept in its stored data.
  static const regex kept(R"re("menu_key"\s*:\s*\{[^}]*"key"\s*:\s*"([^"\s]+)")re");
  auto data = readText(folder / ".data" / fs::u8path(dropExtension(m.file) + ".json"));
  smatch found;
  if (regex_search(data, found, kept))
    if (int k = scriptKey(found[1]))
      return k;
  return keyFromScript(readText(folder / fs::u8path(m.file)));
}
void keepQuiet() { // which keys to keep from which mods, from the list as it is now
  map<int, set<string>> files;
  int plugin[Slots]{};
  for (auto &m : mods)
    if (m.vk > 0 && m.vk < 256 && m.kind != Added && only.count(m.file))
      m.kind == Script ? void(files[m.vk].insert(m.file)) : void(plugin[m.slot] = m.vk);
  {
    lock_guard<mutex> lock(scriptGate);
    quietFiles = files;
  }
  for (int i = 0; i < 256; i++)
    quietScripts[i] = files.count(i) > 0;
  for (int i = 0; i < Slots; i++)
    slots[i].quietVk = plugin[i];
}
void findMods() {
  quietStale = false;
  mods.clear();
  for (int i = 0, n = used; i < n; i++) {
    auto &s = slots[i];
    if (s.module == luau && luau)
      continue;
    Mod m{Plugin, i, s.file, s.name};
    if (s.module == viseMenu && viseMenu) {
      m.kind = ViseMenu;
      m.name = "VISE menu";
    } else {
      lock_guard<mutex> lock(gate);
      auto live = [&](auto &list) {
        return any_of(list.begin(), list.end(), [&](auto &h) { return h->slot == i && h->fn; });
      };
      const bool told = live(keys);
      if (!told || !live(huds)) { // else it takes keys and draws: it has a menu
        // Many mods ask Windows about keys. One has a menu if its settings name a menu key and it asks for that one.
        m.vk = keyOf(m);
        s.pollMenu = m.vk > 0 && m.vk < 256 && s.asked[m.vk];
        if (!s.pollMenu)
          continue;
        m.blind = !live(huds);
      } else
        s.pollMenu = false;
    }
    if (!m.vk)
      m.vk = keyOf(m);
    mods.push_back(m);
  }
  error_code e;
  if (luau && scriptKeys)
    for (auto &f : fs::directory_iterator(plugins.parent_path() / "scripts", e)) {
      auto name = f.path().filename().u8string();
      auto end = lower(f.path().extension().u8string());
      if (!f.is_regular_file(e) || (end != ".luau" && end != ".lua") || lower(name) == "onebind.luau")
        continue;
      Mod m{Script, -1, name, dropExtension(name)};
      if ((m.vk = keyOf(m)))
        mods.push_back(m);
    }
  for (int i = 0; i < int(added.size()); i++) {
    auto &a = added[i];
    mods.push_back({Added, i, "Added by you" + (a.vk ? ", " + chordName(a.vk, a.mods) : ""), a.name, a.vk, a.mods});
  }
  sort(mods.begin(), mods.end(), [](auto &a, auto &b) { return lower(a.name) < lower(b.name); });
  keepQuiet();
}
Meter *meterOf(const Mod &m) {
  return m.kind == Script ? &scripts : m.kind == Plugin ? &slots[m.slot].meter : nullptr;
}
bool isOpen(const Mod &m) {
  if (m.kind == ViseMenu) {
    int32_t open = 0;
    return api.is_menu_open && api.is_menu_open(api.ctx, &open) == VISE_OK && open;
  }
  return meterOf(m)->busy();
}

// ---- pressing a mod's key, on the script thread -----------------------------------
struct Press {
  Mod mod;
  int stage = 0;
  double at = 0;
} pressing;
vector<Mod> presses;
bool inFront() {
  DWORD pid = 0;
  GetWindowThreadProcessId(GetForegroundWindow(), &pid);
  return pid == GetCurrentProcessId();
}
bool (*gameInFront)() = inFront;
UINT(WINAPI *sendInput)(UINT, LPINPUT, int) = SendInput;
constexpr ULONG_PTR OurPress = 0x4F6E6542; // marks these presses as OneBind's
// A menu added by hand can belong to any kind of mod, so its key is pressed as a keyboard would.
void pressForAll(const Mod &m, bool down) {
  vector<int> order;
  for (auto &[bit, vk] : {pair<int, int>{VISE_KEY_MOD_CTRL, VK_CONTROL}, {VISE_KEY_MOD_SHIFT, VK_SHIFT}, {VISE_KEY_MOD_ALT, VK_MENU}})
    if (m.mods & bit)
      order.push_back(vk);
  order.push_back(m.vk);
  if (!down)
    reverse(order.begin(), order.end());
  vector<INPUT> in;
  for (int vk : order) {
    INPUT i{};
    i.type = INPUT_KEYBOARD;
    i.ki.wVk = WORD(vk);
    i.ki.wScan = WORD(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
    i.ki.dwFlags = (down ? 0 : KEYEVENTF_KEYUP) | (extended(vk) ? KEYEVENTF_EXTENDEDKEY : 0);
    i.ki.dwExtraInfo = OurPress;
    in.push_back(i);
  }
  if (sendInput(UINT(in.size()), in.data(), sizeof(INPUT)) != in.size())
    say("Windows did not accept the key press for " + m.name);
}
void watchFor(const Mod &m);
void deliver(const Mod &m, bool down) {
  if (m.kind == Added) {
    static bool pressed = false;
    if (down && gameInFront())
      watchFor(m);
    if (down ? gameInFront() : pressed) // never type into another program
      pressForAll(m, pressed = down);
  } else if (m.kind == Plugin) {
    vector<pair<vise_key_fn, void *>> calls;
    {
      lock_guard<mutex> lock(gate);
      for (auto &h : keys)
        if (h->slot == m.slot && h->fn)
          calls.push_back({(vise_key_fn)h->fn, h->user});
    }
    auto &s = slots[m.slot];
    if (m.blind && down)
      watchFor(m);
    if (s.pollMenu || s.viaPoll || (!down && s.pollVk)) {
      s.pollNew = down;
      s.pollVk = down ? m.vk : 0;
      return;
    }
    for (auto &[fn, user] : calls)
      fn(user, uint32_t(m.vk), down, 0);
  } else if (m.kind == ViseMenu) {
    fakeVk = down ? m.vk : 0;
  } else {
    {
      lock_guard<mutex> lock(scriptGate);
      pressScript = m.file;
    }
    scriptVk = down ? m.vk : 0;
  }
}
void pressTick() {
  if (pressing.stage && clockNow() - pressing.at > .1) {
    deliver(pressing.mod, false);
    pressing.stage = 0;
  }
  if (pressing.stage)
    return;
  Mod next;
  {
    lock_guard<recursive_mutex> lock(nav);
    if (presses.empty())
      return;
    if (presses.front().kind == Added || presses.front().blind) {
      if (state != Closed) { // OneBind is back already, and the press would land in it
        presses.erase(presses.begin());
        return;
      }
      if (clockNow() - since < .15) // until nothing holds the keyboard back any more
        return;
    }
    next = presses.front();
    presses.erase(presses.begin());
  }
  pressing = {next, 1, clockNow()};
  deliver(next, true);
}

// ---- moving between OneBind and the mods -------------------------------------------
uint32_t padBits = 0;
bool (*handsOff)() = [] { // nothing held that the next menu would also react to
  for (int k : {VK_RETURN, VK_SPACE, VK_LBUTTON, VK_ESCAPE, VK_BACK})
    if (GetAsyncKeyState(k) & 0x8000)
      return false;
  return true;
};
void go(State s) {
  const bool its = s == Inside && only.count(target.file);
  {
    lock_guard<mutex> lock(scriptGate);
    passScript = its && target.kind == Script ? target.file : "";
  }
  passSlot = its && target.kind != Script ? target.slot : -1;
  passVk = its ? target.vk : 0;
  state = s;
  page = ListPage;
  since = clockNow();
  asking = false;
}
void showList() {
  string keep = target.file;
  const auto kind = target.kind;
  const int slot = target.slot;
  findMods();
  row = clamp(row, 0, max(0, int(mods.size()) - 1));
  for (int i = 0; i < int(mods.size()); i++)
    if (mods[i].file == keep && mods[i].kind == kind && mods[i].slot == slot)
      row = i;
  go(Listing);
}
#include "away.hpp"
void leave() {
  escapeUntil = clockNow() + 1.5;
  go(Closed);
}
void toggleList() {
  lock_guard<recursive_mutex> lock(nav);
  note.clear();
  if (state == Closed)
    showList();
  else {
    if (state == Inside && (isOpen(target) || (target.kind == Script && !seenOpen))) // F6 leaves everything
      presses.push_back(target);
    leave();
  }
}
namespace custom {
void open();
void press(int vk);
}
struct Stroke {
  int vk, mods = 0;
  wchar_t letter = 0; // what it types, if anything
  bool pad = false;   // from the controller
};
namespace entry {
void open(int i);
void press(const Stroke &k);
bool wants(const Stroke &k);
}
int addRow() { return int(mods.size()); } // below the mods: add a menu, then customize
int lookRow() { return addRow() + 1; }
void pick(int i) {
  if (i < 0 || i > lookRow())
    return;
  row = i;
  note.clear();
  if (i == lookRow())
    return custom::open();
  if (i == addRow())
    return entry::open(-1);
  target = mods[i];
  if (target.kind == Added && !target.vk)
    return entry::open(target.slot);
  if (!target.vk) {
    asking = true;
    return;
  }
  go(Waiting);
}
void teach(int vk) {
  asking = false;
  taught[target.file] = target.vk = mods[row].vk = vk;
  save();
  go(Waiting);
}
void follow() { // once per frame
  lock_guard<recursive_mutex> lock(nav);
  double t = clockNow();
  if (state == Waiting) {
    // Open once Enter, the mouse and the pad are let go, or that same press would
    // also land in the mod's menu.
    if ((!handsOff() || padBits) && t - since < 1.5)
      return;
    if (target.kind == Added || target.blind) { // leave it alone; away.hpp looks for its end
      go(Closed);
      presses.push_back(target);
      return;
    }
    if (auto m = meterOf(target))
      m->base = m->now;
    seenOpen = target.kind == ViseMenu && isOpen(target);
    if (!seenOpen)
      presses.push_back(target);
    gone = backAt = 0;
    go(Inside);
  } else if (state == Inside) {
    bool open = isOpen(target);
    if (open) {
      seenOpen = true;
      gone = 0;
    } else if (seenOpen) {
      if (!gone)
        gone = t;
      if (t - gone > .15)
        showList(); // backed out: OneBind is where they left it
    } else if (target.kind == Script && t - since > 2) {
      // A script that draws too little to notice: go by Esc instead.
      if (backAt && t > backAt)
        showList();
    } else if (auto m = meterOf(target); m && m->shrank()) {
      m->base = m->now; // it was open already and that press closed it
      since = t;
      presses.push_back(target);
    } else if (t - since > 2 && target.kind == Plugin && !slots[target.slot].viaPoll && !slots[target.slot].pollMenu &&
               slots[target.slot].asked[target.vk & 255]) {
      slots[target.slot].viaPoll = true; // told of the key, it did nothing: perhaps it asks Windows for this one
      slots[target.slot].meter.base = slots[target.slot].meter.now;
      since = t;
      presses.push_back(target);
    } else if (t - since > 2 && target.kind != Script) {
      if (target.kind == Plugin)
        slots[target.slot].viaPoll = false;
      note = target.name + " did not open with " + keyName(target.vk) +
             ". Press K to set its key.";
      showList();
    }
  }
}
void keepKey(const Mod &m) { // its own key stops opening it, or does so again
  note.clear();
  if (m.kind == Added)
    note = "OneBind presses this key as a keyboard would, so it can't keep it from this menu.";
  else if (!m.vk)
    note = "Set its key first: press K.";
  else {
    if (!only.erase(m.file))
      only.insert(m.file);
    save();
    keepQuiet();
  }
}
string aboutKey(const Mod &m) { // what else its key does, if there is something to say
  const string key = keyName(m.vk);
  const bool kept = only.count(m.file) && m.vk;
  const Mod *other = nullptr;
  for (auto &o : mods)
    if (&o != &m && m.vk && o.vk == m.vk && !o.mods && !other && (kept ? m.kind == Script && o.kind == Script && !only.count(o.file) && !caller::learned : !only.count(o.file)))
      other = &o;
  if (kept)
    return key + " no longer opens this, only OneBind does." +
           (other ? " " + other->name + " is a script too, so " + key + " is off for it as well." : "");
  return other ? key + " opens " + other->name + " too. Press F to turn " + key + " off for this one." : "";
}
void listPress(const Stroke &k) { // while the list shows
  const int vk = k.vk;
  lock_guard<recursive_mutex> lock(nav);
  if (state != Listing)
    return;
  if (page == EntryPage)
    return entry::press(k);
  if (page != ListPage)
    return custom::press(vk);
  int n = int(mods.size()), rows = lookRow() + 1;
  if (asking) {
    if (vk == VK_ESCAPE)
      asking = false;
    else if (vk != menuKey && vk > VK_XBUTTON2 && !modifier(vk))
      teach(vk);
    return;
  }
  switch (vk) {
  case VK_UP: row = (row + rows - 1) % rows; break;
  case VK_DOWN: row = (row + 1) % rows; break;
  case VK_HOME: row = 0; break;
  case VK_END: row = rows - 1; break;
  case VK_RETURN: case VK_SPACE: pick(row); break;
  case VK_RIGHT: if (row < n) pick(row); break;
  case 'C': note.clear(); custom::open(); break;
  case 'A': note.clear(); entry::open(-1); break;
  case 'K':
    if (row < n && mods[row].kind == Added) {
      note.clear();
      entry::open(mods[row].slot);
    } else if (row < n && mods[row].kind != ViseMenu) {
      target = mods[row];
      note.clear();
      asking = true;
    }
    break;
  case 'F':
    if (row < n)
      keepKey(mods[row]);
    break;
  case VK_ESCAPE: case VK_BACK: leave(); break;
  }
}

// ---- keyboard -----------------------------------------------------------------
mutex queueGate;
vector<Stroke> queue;
wchar_t letterOf(int vk, uint32_t mods) { // on the thread that got the key: it knows the layout and Caps Lock
  BYTE held[256] = {};
  if (mods & VISE_KEY_MOD_SHIFT) held[VK_SHIFT] = 0x80;
  if (mods & VISE_KEY_MOD_CTRL) held[VK_CONTROL] = 0x80;
  if (mods & VISE_KEY_MOD_ALT) held[VK_MENU] = 0x80;
  held[VK_CAPITAL] = GetKeyState(VK_CAPITAL) & 1;
  wchar_t s[4] = {};
  int n = ToUnicodeEx(vk, MapVirtualKeyW(vk, MAPVK_VK_TO_VSC), held, s, 4, 4, GetKeyboardLayout(0)); // 4: leaves the keyboard's state alone
  return n == 1 && s[0] >= 32 && s[0] != 127 ? s[0] : 0;
}
atomic<bool> padHints{false};
void VISE_CALL onKey(void *, uint32_t vk, int32_t down, uint32_t mods) {
  // Windows reports Print Screen only when it is let go, and both Shifts as one key.
  static atomic<bool> printed{false};
  if (vk == VK_SNAPSHOT && !down && !printed.exchange(false))
    down = 1;
  else if (vk == VK_SNAPSHOT && down)
    printed = true;
  if (!down)
    return;
  if (menuKey >= VK_LSHIFT && menuKey <= VK_RMENU && int(vk) == VK_SHIFT + (menuKey - VK_LSHIFT) / 2 && realAsync(menuKey) & 0x8000)
    vk = menuKey;
  bool repeat = mods & VISE_KEY_MOD_REPEAT;
  if (repeat && page != EntryPage && vk != VK_UP && vk != VK_DOWN && !(page != ListPage && (vk == VK_LEFT || vk == VK_RIGHT)))
    return;
  Stroke k{int(vk), int(mods), page == EntryPage ? letterOf(int(vk), mods) : wchar_t(0)};
  lock_guard<mutex> lock(queueGate);
  if (queue.size() < 32)
    queue.push_back(k);
}

// ---- controller (raw buttons from OneBind.luau) --------------------------------------
namespace pad {
enum : uint32_t { Up = 1, Down = 2, Left = 4, Right = 8, A = 16, B = 32, LS = 4096, RS = 8192 };
mutex door;
uint32_t now = 0, edges = 0;
int family = 0; // 1 Xbox, 2 DualSense, 3 DualShock, 4 Nintendo, 5 other
double heard = -9;
void VISE_CALL receive(void *, vise_str_view_t, vise_str_view_t p) {
  double n = 0;
  if (!p.data || !p.len || p.len > 48)
    return;
  auto r = from_chars(p.data, p.data + p.len, n);
  if (r.ec != errc{} || r.ptr != p.data + p.len || !(n >= 0 && n < (6 << 20)))
    return;
  uint32_t v = uint32_t(n), bits = v >> 20 ? (v & 0xffff) | (v >> 16 & 15) : 0;
  lock_guard<mutex> lock(door);
  edges |= bits & ~now;
  now = bits;
  family = int(v >> 20);
  heard = clockNow();
}
bool keyboard() { // LarpMoreBetter can show the keyboard to the game as a pad
  for (int k = 8; k < 255; k++)
    if ((k < 0xC3 || k > 0xDA) && k != VK_NUMLOCK && k != VK_CAPITAL && k != VK_SCROLL && // these can seem held for hours
        (realAsync(k) & 0x8000))
      return true;
  return false;
}
bool (*typing)() = keyboard;
void step() {
  static uint32_t muted = 0;
  static double chordAt = 0, again = 0, typedAt = -9;
  static bool chord = false;
  uint32_t bits, fresh;
  double t = clockNow();
  {
    lock_guard<mutex> lock(door);
    if (t - heard > 2)
      now = edges = 0, family = 0;
    bits = now;
    fresh = edges;
    edges = 0;
  }
  // A PlayStation pad straight from its own reports: VISE may see it idle, as the game does.
  static guard::Reader reader;
  uint32_t real = 0, hits = 0;
  int kind = 0;
  const bool itself = reader.take(real, hits, kind); // then no key can pass for a button
  if (itself) {
    auto fold = [](uint32_t v) { return (v & 0xffff) | (v >> 16 & 15); };
    bits = fold(real);
    fresh = fold(hits);
    family = kind;
  }
  if (bits | fresh) {
    if (!itself && typing())
      typedAt = t;
    if (!itself && t - typedAt < .3)
      muted |= bits | fresh;
  }
  fresh &= ~muted;
  muted &= bits;
  uint32_t live = bits & ~muted;
  padBits = bits;
  bool on = padOpens && (live & (LS | RS)) == (LS | RS);
  if (on && !chord)
    chordAt = t;
  bool was = chord;
  chord = on;
  if (on && was && t - chordAt > .2) {
    toggleList();
    padHints = true;
    muted = bits;
    chord = false;
    return;
  }
  static int before = Closed;
  int s = state;
  if (s != before) { // a button held across a change belongs to the old menu
    before = s;
    muted = bits;
    return;
  }
  if (s != Listing || on)
    return;
  const uint32_t ways = page == ListPage ? Up | Down : Up | Down | Left | Right;
  uint32_t way = live & ways;
  bool repeat = way && !(fresh & way) && t >= again;
  if (fresh & ways)
    again = t + .4;
  else if (repeat)
    again = t + .1;
  if (fresh & (ways | A | B))
    padHints = true;
  const uint32_t go = (fresh | (repeat ? way : 0)) & ways;
  if (go & Up)
    listPress({VK_UP});
  else if (go & Down)
    listPress({VK_DOWN});
  else if (go)
    listPress({go & Left ? VK_LEFT : VK_RIGHT});
  else if (fresh & A)
    listPress({VK_RETURN});
  else if (fresh & B)
    listPress({VK_ESCAPE, 0, 0, true});
}
const char *name(uint32_t b) {
  bool ps = family == 2 || family == 3, n = family == 4;
  return b == A ? (ps ? "Cross" : n ? "B" : "A") : (ps ? "Circle" : n ? "A" : "B");
}
} // namespace pad

// ---- drawing ------------------------------------------------------------------
// Sizes are for a 1080-line screen. Pad: sheet edge to text; Inset: sheet edge to rows.
constexpr double Pad = 28, Inset = 12, Icon = 44, Gap = 16, Margin = 24;
const string customLabel = "Customize", addLabel = "Add a mod menu";
double rowRound() { return look.corners * 5 / 7.; }
void sheet(Panel &p, double w, double h) { // the panel itself, with a soft shadow
  for (int i = 6; i; i--)
    p.rect(-i * 2, 4 - i * 2, w + i * 4, h + i * 4, 0, .07 * look.opacity / 100, look.corners + i * 2);
  p.rect(0, 0, w, h, ink::surface, look.opacity / 100., look.corners);
}
#include "custom.hpp"
#include "entry.hpp"
Mouse (*mouseSource)(const vise_draw_api_v1 *, double, double, double) = readMouse;
bool toastUp = false;
double openness = 0, scroll = 0, sheetW = 0, marker = -1;

string monogram(const string &name) {
  auto letter = Type::wide(name).substr(0, 1);
  CharUpperW(letter.data());
  return Type::narrow(letter);
}
// While the menu is closed: draw its texts ahead, one a frame, so opening it is instant.
void prepare(const vise_draw_api_v1 *d) {
  struct Text {
    string s;
    double size;
    bool strong;
  };
  static vector<Text> todo;
  static size_t next = 0;
  static double height = 0;
  static int calm = 0;
  static int font = 0, size = 0;
  if (height != d->viewport_height || font != look.font || size != look.size) {
    height = d->viewport_height;
    font = look.font, size = look.size;
    calm = 0;
  }
  if (calm > 120) {
    if (next < todo.size()) {
      auto &t = todo[next++];
      type.ink(t.s, t.size * max(.5, height / 1080.) * look.size / 100, t.strong);
    }
    return;
  }
  if (++calm <= 120)
    return;
  lock_guard<recursive_mutex> lock(nav);
  findMods();
  next = 0;
  todo = {{"OneBind", 30, true}, {to_string(mods.size()) + (mods.size() == 1 ? " mod" : " mods"), 17, false},
          {"Back out of a mod to return here.", 17, false}};
  for (auto key : {"Arrows", "Enter", "K", "A", "C", "Esc", "D-pad"})
    todo.push_back({key, 15, true});
  todo.push_back({addLabel, 18, false});
  todo.push_back({customLabel, 18, false});
  for (auto what : {"Move", "Open", "Set key", "Close"})
    todo.push_back({what, 15, false});
  for (auto &m : mods) {
    todo.push_back({m.name, 21, true});
    if (look.files)
      todo.push_back({m.file, 16, false});
    if (look.icons)
      todo.push_back({monogram(m.name), 20, true});
  }
}
void drawList(const vise_draw_api_v1 *d, double dt) {
  lock_guard<recursive_mutex> lock(nav);
  bool on = state == Listing || state == Waiting;
  openness = ease(openness, on ? 1 : 0, dt, 18);
  if (openness <= 0) {
    custom::shown = entry::shown = 0;
    sheetW = 0;
    marker = -1;
    if (!toastUp)
      type.close(d);
    prepare(d);
    return;
  }
  type.open(d);
  double u = max(.5, d->viewport_height / 1080.);
  double tallest = d->viewport_height / u - 2 * Margin, widest = d->viewport_width / u - 2 * Margin;
  Panel p{d, 0, Margin * u, u, min(1., openness * 1.6)};
  const double k = p.k = look.size / 100.;
  const double RowH = look.files ? 28 + 48 * k : 28 + 26 * k, RowsTop = 64 + 36 * k, LineH = 24 * k,
               HintH = 12 + 28 * k, SetH = 26 + 26 * k;
  const double lead = look.icons ? Icon + Gap : 0; // before a mod's name

  // Which rows show.
  static double mx = -1, my = -1;
  p.ox = (Margin - (1 - openness) * 48) * u;
  if (state == Listing)
    p.mouse = mouseSource(d, p.ox, p.oy, u);
  const Mouse mouse = p.mouse;
  bool moved = p.mouse.live && (abs(p.mouse.x - mx) + abs(p.mouse.y - my) > 3 || p.mouse.click);
  if (moved)
    mx = p.mouse.x, my = p.mouse.y, padHints = false;
  const bool stirred = moved;
  const int opened = page; // a click that opens the other sheet is not also a click in it
  if (page != ListPage) // the mouse belongs to the customization menu
    p.mouse = {}, moved = false;
  const double FootMost = 3 * LineH + 2 * HintH + 52 + 2 * SetH + 8;
  int n = int(mods.size()), fit = max(1, int((tallest - RowsTop - FootMost) / RowH)), shown = min(n, fit);
  if (p.mouse.wheel)
    scroll -= p.mouse.wheel;
  else if (!moved)
    scroll = clamp(scroll, double(min(row, n - 1) - fit + 1), double(min(row, max(0, n - 1))));
  scroll = clamp(round(scroll), 0., double(max(0, n - fit)));
  int first = int(scroll);

  // The longest text on show sets the width. Messages wrap once they pass 560.
  const string title = "OneBind", total = to_string(n) + (n == 1 ? " mod" : " mods"),
               press = "Press the key that opens this menu";
  auto chip = [](const Mod &m) { return !m.vk ? "Set key" : m.kind == Added ? "Edit" : only.count(m.file) ? "Only here" : ""; };
  const string keyNote = row < n ? aboutKey(mods[row]) : "";
  const string about = !note.empty() ? note
                       : asking      ? "You only need to do this once."
                       : row == addRow()  ? "For a menu that is not in this list."
                       : row == lookRow() ? "Change the font, colors and more."
                       : mods[row].kind == Added ? added[mods[row].slot].comeBack ? "If you do not return here after it, press " + keyName(menuKey) + "."
                                                                                  : "After closing it, press " + keyName(menuKey) + " to return here."
                       : !keyNote.empty() ? keyNote
                       : mods[row].blind ? "If you do not return here after it, press " + keyName(menuKey) + "."
                       : n           ? "Back out of a mod to return here."
                                     : "Mods appear here once they load.";
  double inner = max(p.width(title, 30, true) + 32 + p.width(total, 17), min(560., p.width(about, 17)));
  for (int i = first; i < first + shown; i++) {
    auto &m = mods[i];
    bool ask = i == row && asking;
    double end = ask ? 0 : 36 + (*chip(m) ? p.width(chip(m), 15, true) + 24 + 12 : 0);
    inner = max(inner, lead + max(p.width(m.name, 21, true), ask ? p.width(press, 16) : look.files ? p.width(m.file, 16) : 0) + end);
  }
  inner = max(inner, max(p.width(customLabel, 18), p.width(addLabel, 18)) + 24 + 28 * k + 60);
  vector<pair<string, string>> hints;
  if (padHints)
    hints = {{"D-pad", "Move"}, {pad::name(pad::A), "Open"}, {pad::name(pad::B), asking ? "Cancel" : "Close"}};
  else if (asking)
    hints = {{"Esc", "Cancel"}};
  else if (row >= n)
    hints = {{"Arrows", "Move"}, {"Enter", "Open"}, {"Esc", "Close"}};
  else if (mods[row].kind == Added || !mods[row].vk)
    hints = {{"Arrows", "Move"}, {"Enter", "Open"}, {"K", mods[row].kind == Added ? "Edit" : "Set key"}, {"Esc", "Close"}};
  else
    hints = {{"Arrows", "Move"}, {"Enter", "Open"}, {"K", "Set key"}, {"F", "Turn " + keyName(mods[row].vk) + (only.count(mods[row].file) ? " on" : " off")}, {"Esc", "Close"}};
  for (auto &h : hints)
    inner = max(inner, p.hint(0, 0, h.first, h.second, false));
  double want = min(widest, inner + 2 * Pad);
  sheetW = sheetW ? ease(sheetW, want, dt, 20) : want;
  double W = sheetW;
  inner = want - 2 * Pad;

  auto lines = p.split(about, 17, inner);
  int hintRows = 1;
  double at = 0;
  for (auto &h : hints) {
    double w = p.hint(0, 0, h.first, h.second, false);
    if (at > 0 && at + w > inner + .5)
      hintRows++, at = 0;
    at += w + 20;
  }
  double foot = RowsTop + shown * RowH + 8;
  double H = foot + 8 + 2 * SetH + 12 + lines.size() * LineH + 12 + hintRows * HintH + 12;

  sheet(p, W, H);
  bool clip = d->size >= offsetof(vise_draw_api_v1, pop_clip_rect) + sizeof(void *) &&
              d->push_clip_rect && d->pop_clip_rect;
  if (clip) // text waits for the sheet to grow around it
    d->push_clip_rect(d->ctx, p.ox, p.oy, W * u, H * u);

  p.text(Pad, 28 + 22 * k, title, 30, ink::onSurface, true);
  p.text(W - Pad, 31 + 22 * k, total, 17, ink::onVariant, false, 2);

  if (row >= n)
    marker = -1;
  else {
    double to = row - first;
    marker = marker < 0 || abs(marker - to) > 3 ? to : ease(marker, to, dt, 28);
    p.rect(Inset, RowsTop + marker * RowH, W - 2 * Inset, RowH - 4, ink::selected, 1, rowRound());
  }
  for (int i = first; i < first + shown; i++) {
    auto &m = mods[i];
    double y = RowsTop + (i - first) * RowH, x = Inset, w = W - 2 * Inset, h = RowH - 4;
    if (moved && !asking && p.over(x, y, w, RowH))
      row = i;
    bool focus = row == i, ask = focus && asking;
    double cy = y + h / 2, tx = Pad + lead;
    if (look.icons) {
      p.rect(Pad, cy - Icon / 2, Icon, Icon, focus ? ink::primary : ink::tonal, 1, Icon / 2);
      p.text(Pad + Icon / 2, cy, monogram(m.name), 20, focus ? ink::onPrimary : ink::onTonal, true, 1);
    }
    if (look.files) {
      p.text(tx, cy - 13 * k, m.name, 21, focus ? ink::onSelected : ink::onSurface, true);
      p.text(tx, cy + 14 * k, ask ? press : m.file, 16, focus ? ink::onSelectedVariant : ink::onVariant);
    } else if (ask)
      p.text(tx, cy, press, 16, ink::onSelected);
    else
      p.text(tx, cy, m.name, 21, focus ? ink::onSelected : ink::onSurface, true);
    bool onChip = false;
    if (!ask) {
      p.chevron(W - Pad - 6, cy, focus ? ink::onSelected : ink::onVariant);
      if (const string label = chip(m); !label.empty()) {
        const Tint c = m.vk ? ink::accentText : ink::notice;
        double w = p.width(label, 15, true) + 24;
        p.rect(W - Pad - 24 - w, cy - 15 * k, w, 30 * k, focus && m.vk ? ink::onSelected : c, .16, 15);
        p.text(W - Pad - 24 - w / 2, cy, label, 15, focus ? ink::onSelected : c, true, 1);
        onChip = m.kind == Added && p.over(W - Pad - 24 - w, cy - 15 * k, w, 30 * k);
      }
    }
    if (p.clicked(x, y, w, h) && !asking) {
      if (onChip)
        entry::open(m.slot);
      else
        pick(i);
    }
  }
  if (n > shown) { // more rows than fit
    double track = shown * RowH - 12, thumb = track * shown / n;
    p.rect(W - 8, RowsTop + 4 + (track - thumb) * first / (n - shown), 4, thumb, ink::onVariant, .6, 2);
  }

  p.rect(Pad, foot, W - 2 * Pad, 1, ink::outline);
  for (int i : {addRow(), lookRow()}) {
    const bool add = i == addRow();
    double top = foot + 8 + (add ? 0 : SetH), cy = top + SetH / 2;
    if (moved && !asking && p.over(Inset, top, W - 2 * Inset, SetH))
      row = i;
    bool focus = row == i;
    if (focus)
      p.rect(Inset, top, W - 2 * Inset, SetH, ink::selected, 1, rowRound());
    p.text(Pad, cy, add ? addLabel : customLabel, 18, focus ? ink::onSelected : ink::onSurface);
    p.chevron(W - Pad - 6, cy, focus ? ink::onSelected : ink::onVariant);
    if (!padHints && !asking) {
      const char *key = add ? "A" : "C";
      double w = max(28 * k, p.width(key, 15, true) + 18);
      p.rect(W - Pad - 24 - w, cy - 14 * k, w, 28 * k, ink::raised, 1, 8);
      p.text(W - Pad - 24 - w / 2, cy, key, 15, ink::onSurface, true, 1);
    }
    if (p.clicked(Inset, top, W - 2 * Inset, SetH) && !asking)
      pick(i);
  }
  double y = foot + 8 + 2 * SetH + 12 + LineH / 2;
  for (auto &l : lines) {
    p.text(Pad, y, l, 17, note.empty() ? ink::onVariant : ink::notice);
    y += LineH;
  }
  y += 12 + (HintH - LineH) / 2;
  at = 0;
  for (auto &h : hints) {
    double w = p.hint(0, 0, h.first, h.second, false);
    if (at > 0 && at + w > inner + .5)
      at = 0, y += HintH;
    p.hint(Pad + at, y, h.first, h.second, true);
    at += w + 20;
  }
  if (clip)
    d->pop_clip_rect(d->ctx);
  p.mouse = page == ListPage || opened != page ? Mouse{} : mouse;
  custom::draw(d, p, W, dt, stirred);
  entry::draw(d, p, W, dt);
  type.finish(d);
}

// A newer version exists: say so once, at the right edge, for about ten seconds.
void drawToast(const vise_draw_api_v1 *d, double dt) {
  static bool settled = false;
  static double shown = 0;
  static string change;
  static update::Place place;
  constexpr double Lasts = 10, Fade = .25, H = 96, Top = 150, In = 24;
  static auto spot = canvasapi::toast("onebind_update", "OneBind update"); // lines up with others if CanvasAPI is there
  if (settled || !checkUpdates) {
    if (toastUp)
      place.release(), spot.hide();
    settled = settled || toastUp;
    toastUp = false;
    return;
  }
  if (!toastUp) {
    if (update::result == update::Looking)
      return;
    update::Number mine{};
    update::parse(Version, mine);
    bool newer = update::result == update::Done && update::newest > mine;
    say(update::result == update::Failed ? "could not look for a newer version"
        : newer ? "version " + update::text(update::newest) + " is out: " + update::Page
                : "up to date (newest release: " + update::text(update::newest) + ")");
    if (!newer) {
      settled = true;
      return;
    }
    change = update::text(mine) + " -> " + update::text(update::newest);
    place.take();
    toastUp = true;
    shown = 0;
  }
  if (openness <= 0) // else the list has done it this frame
    type.open(d);
  double u = max(.5, d->viewport_height / 1080.);
  double a = sat(min(shown, Lasts - shown) / Fade);
  Panel p{d, 0, 0, u, a};
  const string from = string("Get updates @ ") + update::Page;
  double w = max({p.width("OneBind", 20, true), p.width(change, 18), p.width(from, 16)}) + 2 * In;
  auto at = spot.place(d->viewport_width - (w + Margin) * u, (Top + place.index * (H + 12)) * u, w * u, H * u);
  p.ox = at.x + (1 - a) * 48 * u;
  p.oy = at.y;
  p.alpha *= at.alpha;
  for (int i = 4; i; i--) // soft shadow
    p.rect(-i * 2, 3 - i * 2, w + i * 4, H + i * 4, 0, .07, 20 + i * 2);
  p.rect(0, 0, w, H, ink::surface, .98, min(20, look.corners));
  p.text(In, 24, "OneBind", 20, ink::onSurface, true);
  p.text(In, 49, change, 18, ink::accentText);
  p.text(In, 74, from, 16, ink::onVariant);
  type.finish(d);
  shown += dt; // time on screen, so a loading pause does not use it up
  if (shown >= Lasts) {
    place.release();
    spot.hide();
    settled = true;
    toastUp = false;
  }
}

void VISE_CALL onHud(void *, const vise_draw_api_v1 *d) {
  static double last = clockNow();
  double t = clockNow(), dt = clamp(t - last, 0., .1);
  last = t;
  scripts.frame();
  if (quietStale && state == Closed && !only.empty() && t - quietAt > 1) { // mods have loaded: learn their keys
    quietAt = t;
    lock_guard<recursive_mutex> lock(nav);
    findMods();
  }
  for (int i = 0, n = used; i < n; i++) {
    auto &s = slots[i];
    s.meter.frame();
    // Someone opened it with its own key: remember that key if we had none.
    bool busy = s.meter.busy();
    if (busy && !s.wasBusy && t - s.lastAt < .7 && state == Closed && s.lastVk >= VK_PRIOR &&
        !(s.lastVk >= 'A' && s.lastVk <= 'Z')) {
      Mod m{Plugin, i, s.file, s.name};
      lock_guard<recursive_mutex> lock(nav);
      if (!keyOf(m)) {
        taught[s.file] = s.lastVk;
        save();
      }
    }
    s.wasBusy = busy;
  }
  vector<Stroke> pressed;
  {
    lock_guard<mutex> lock(queueGate);
    pressed.swap(queue);
  }
  for (auto &k : pressed) {
    const int vk = k.vk;
    if (state != Closed)
      padHints = false;
    if (state == Inside && !seenOpen && (vk == VK_ESCAPE || vk == VK_BACK))
      backAt = t + .3;
    if (vk == menuKey && !(state == Listing && entry::wants(k)))
      toggleList();
    else
      listPress(k);
  }
  pad::step();
  follow();
  comeBack(dt);
  passAway();
  drawList(d, dt);
  drawToast(d, dt);
  custom::flush(state != Listing);
  guard::tick();
  guard::menu(state == Listing || state == Waiting);
}

// While OneBind shows, the game sees neither the keys nor the mouse buttons
// (padguard.hpp does the same for the controller).
void VISE_CALL onTick(void *, double) {
  pressTick();
  int s = state;
  bool hold = s == Listing || s == Waiting;
  if (!hold && s == Closed && clockNow() < escapeUntil) // Esc would open the pause menu
    hold = GetAsyncKeyState(VK_ESCAPE) & 0x8000;
  static bool told = false;
  static double toldAt = 0;
  double t = clockNow();
  if (api.emit_event && (hold != told || (hold && t - toldAt > .2))) {
    told = hold;
    toldAt = t;
    api.emit_event(api.ctx, view("onebind.v1.menu"), view(hold ? "1" : "0"), 0);
  }
  if (!hold)
    return;
  if (auto hook = GetModuleHandleW(L"ViceHook.dll"))
    if (auto block = (void(__cdecl *)(unsigned))GetProcAddress(hook, "blockGameInput"))
      block(1 | (pad::family ? 2 : 0) | 4);
}
vise_handle_t hKey{}, hHud{}, hTick{}, hPad{};
} // namespace

BOOL WINAPI DllMain(HINSTANCE self, DWORD why, void *) {
  if (why == DLL_PROCESS_ATTACH) {
    DisableThreadLibraryCalls(self);
    HMODULE pinned; // our functions stay in other mods' tables
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                       (LPCWSTR)self, &pinned);
    realProc = GetProcAddress;
    if (auto core = GetModuleHandleW(L"vise_core.dll"))
      caught = swapImport(core, "GetProcAddress", (void *)procWrap, (void **)&realProc);
  }
  return TRUE;
}
VISE_PLUGIN_ENTRY(const vise_host_api_v1 *host, vise_plugin_info_v1 *info) {
  if (!info || !host || host->abi_major != 1 || host->abi_minor < 6 ||
      host->size < offsetof(vise_host_api_v1, unregister_key) + sizeof(void *))
    return VISE_ERR_ABI_MISMATCH;
  memcpy(&api, host, min<size_t>(sizeof api, host->size));
  *info = {sizeof(*info), 1, 6, view("OneBind"), view(Version), view("OneBind")};
  if (!api.register_hud || !api.register_key || !api.register_tick)
    return VISE_ERR_NOT_SUPPORTED;
  try {
    iniPath = pathOf((HMODULE)&__ImageBase).replace_extension(L".ini");
    plugins = iniPath.parent_path();
    load();
  } catch (...) {
    return VISE_ERR_INTERNAL;
  }
  if (api.register_key(api.ctx, onKey, nullptr, &hKey) ||
      api.register_hud(api.ctx, onHud, nullptr, &hHud) ||
      api.register_tick(api.ctx, onTick, nullptr, &hTick))
    return VISE_ERR_UNAVAILABLE;
  if (api.subscribe_event)
    api.subscribe_event(api.ctx, view("onebind.v1.pad"), pad::receive, nullptr, &hPad);
  scripts.margin = 6;
  guard::install();
  type.look = look.font;
  type.start();
  applyLook();
  if (checkUpdates)
    update::start();
  if (!unreadKey.empty())
    say("MenuKey = " + unreadKey + " is not a key OneBind knows, so " + keyName(menuKey) + " opens it. Try a name such as Delete, or a Windows key code such as 0x2E.");
  say(caught ? "ready; press " + keyName(menuKey)
             : string("cannot see other mods: this VISE build looks plugins up differently"));
  return VISE_OK;
}
VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1 *) {
  state = Closed;
  if (pressing.stage && pressing.mod.kind == Added)
    deliver(pressing.mod, false);
  custom::flush(true);
  if (vise_handle_valid(hPad)) api.unsubscribe_event(api.ctx, hPad);
  if (vise_handle_valid(hTick)) api.unregister_tick(api.ctx, hTick);
  if (vise_handle_valid(hHud)) api.unregister_hud(api.ctx, hHud);
  if (vise_handle_valid(hKey)) api.unregister_key(api.ctx, hKey);
  hPad = hTick = hHud = hKey = {};
}
