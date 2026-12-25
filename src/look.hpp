// How OneBind looks: what the player can change, and the colours that follow from it.
#pragma once
struct Theme {
  const char *name;
  int panel, text, select, accent;
};
constexpr Theme themes[] = {
    {"Midnight", 0x1b1c1f, 0xe6e7ea, 0x1f4876, 0xa8c7fa}, {"Vice", 0x1d1328, 0xf6e9ff, 0x7a1f63, 0xff8fd0},
    {"Sunset", 0x261613, 0xffeee6, 0x8a3a1c, 0xffb38a},   {"Mint", 0x12201c, 0xe6f5ef, 0x1c5c4a, 0x8fe0c2},
    {"Ocean", 0x0f1e29, 0xe6f3fa, 0x14597a, 0x8fd3f5},    {"Crimson", 0x211314, 0xf8e9ea, 0x7c1f2a, 0xffa3ad},
    {"Mono", 0x161616, 0xf0f0f0, 0x4a4a4a, 0xd8d8d8},     {"Light", 0xf4f5f8, 0x1b1c1f, 0xc9dcf8, 0x1f5fbf}};
struct Look {
  int font = 0, size = 100, files = 1, icons = 1, panel = themes[0].panel, text = themes[0].text,
      select = themes[0].select, accent = themes[0].accent, opacity = 98, corners = 28;
} look;
const struct Field {
  const char *key;
  int Look::*at;
  int lo, hi;
  const char *about; // for the INI
} fields[] = {
    {"Font", &Look::font, 0, Type::Looks - 1,
     "0 Inter 1 Vice Script 2 Neon Tube 3 Comic Book 4 Executive 5 Autobahn 6 Supercar 7 Muscle 8 Grand Tourer"},
    {"FontSize", &Look::size, 80, 150, "percent, 80 to 150"},
    {"ShowFileNames", &Look::files, 0, 1, nullptr},
    {"ShowIcons", &Look::icons, 0, 1, nullptr},
    {"PanelColor", &Look::panel, 0, 0xffffff, "colors are RRGGBB"},
    {"TextColor", &Look::text, 0, 0xffffff, nullptr},
    {"HighlightColor", &Look::select, 0, 0xffffff, nullptr},
    {"AccentColor", &Look::accent, 0, 0xffffff, nullptr},
    {"PanelOpacity", &Look::opacity, 30, 100, "percent, 30 to 100"},
    {"Corners", &Look::corners, 0, 28, "0 square to 28 round"}};
string hex(int c) {
  char s[8];
  snprintf(s, sizeof s, "%06X", c & 0xffffff);
  return s;
}
bool readLook(const string &k, const string &v) {
  for (auto &f : fields)
    if (k == f.key) {
      char *end = nullptr;
      long n = strtol(v.c_str(), &end, f.hi == 0xffffff ? 16 : 10);
      if (end != v.c_str() && !*end)
        look.*f.at = int(clamp<long>(n, f.lo, f.hi));
      return true;
    }
  return false;
}
void writeLook(ostream &out) {
  for (auto &f : fields) {
    if (f.about)
      out << "; " << f.about << "\r\n";
    out << f.key << " = " << (f.hi == 0xffffff ? hex(look.*f.at) : to_string(look.*f.at)) << "\r\n";
  }
}
double light(Tint c) { return .2126 * pow(c.r, 2.2) + .7152 * pow(c.g, 2.2) + .0722 * pow(c.b, 2.2); }
double contrast(Tint a, Tint b) {
  double x = light(a) + .05, y = light(b) + .05;
  return max(x, y) / min(x, y);
}
Tint readable(Tint on) { return contrast(0xffffff, on) > contrast(0x101114, on) ? 0xffffff : 0x101114; }
void applyLook() {
  Tint panel = look.panel, text = look.text, select = look.select, accent = look.accent;
  if (contrast(text, panel) < 2) // whatever is picked, the menu stays legible enough to undo it
    text = readable(panel);
  ink::surface = panel;
  ink::onSurface = text;
  ink::onVariant = mix(text, panel, .17);
  ink::raised = mix(panel, text, .11);
  ink::outline = mix(panel, text, .2);
  ink::primary = accent;
  ink::accentText = contrast(accent, panel) < 2 ? text : accent;
  ink::onPrimary = mix(readable(accent), accent, .15);
  ink::selected = select;
  ink::onSelected = mix(readable(select), select, .1);
  ink::onSelectedVariant = mix(readable(select), select, .25);
  ink::tonal = mix(panel, accent, .18);
  ink::onTonal = mix(accent, readable(ink::tonal), .5);
  ink::notice = light(panel) > .3 ? 0x8a5200 : 0xffd08a;
  if (type.look != look.font)
    type.look = look.font, type.stale = true;
}
