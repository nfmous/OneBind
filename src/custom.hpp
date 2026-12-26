// The customization menu: a second sheet beside the list, which shows every change at once.
#pragma once
namespace custom {
enum Item { Font, Size, Files, Icons, Colours, PanelC, TextC, SelectC, AccentC, Opacity, Corners, Updates, Reset, Items };
const struct {
  const char *name, *about;
} items[] = {{"Font", "The font of all text in OneBind."},
             {"Font size", "How large all text is."},
             {"File names", "Shows each mod's file under its name."},
             {"Letter icons", "Shows a round icon in front of each mod."},
             {"Theme", "Sets all four colors below."},
             {"Panel color", "The background."},
             {"Text color", "Names, file names and hints."},
             {"Highlight color", "The bar behind the selected row."},
             {"Accent color", "Icons, switches and sliders."},
             {"Panel opacity", "Lower lets the game show through."},
             {"Round corners", "0 makes every corner square."},
             {"Check for updates", "Looks for a newer OneBind when the game starts."},
             {"Reset the look", "Puts all of the above back, except the update check."}};
constexpr int swatches[] = {0x1b1c1f, 0x000000, 0xf4f4f5, 0x888888, 0xff4d5e, 0xff7f3e,
                            0xffc24b, 0x5ddb7e, 0x35d0ba, 0x3f9cff, 0x7a5cff, 0xff69b4};
constexpr int Swatches = int(size(swatches));
int at = 0, part = 0, editing = PanelC; // part: hue, saturation, brightness, presets
double hsv[3] = {};
bool sure = false; // Reset was pressed once
double dirtyAt = 0;
double shown = 0;

int &colour(int i) {
  return i == PanelC ? look.panel : i == TextC ? look.text : i == SelectC ? look.select : look.accent;
}
bool isColour(int i) { return i >= PanelC && i <= AccentC; }
void changed() {
  applyLook();
  dirtyAt = clockNow();
}
void flush(bool now) { // a slider passes many values: write once it rests
  if (dirtyAt && (now || clockNow() - dirtyAt > 1)) {
    dirtyAt = 0;
    save();
  }
}
void toHsv(int c) {
  Tint t = c;
  double hi = max({t.r, t.g, t.b}), lo = min({t.r, t.g, t.b}), d = hi - lo;
  if (d > 0) // greys keep the old hue, so the slider does not jump
    hsv[0] = hi == t.r ? fmod((t.g - t.b) / d + 6, 6) / 6 : hi == t.g ? ((t.b - t.r) / d + 2) / 6 : ((t.r - t.g) / d + 4) / 6;
  if (hi > 0)
    hsv[1] = d / hi;
  hsv[2] = hi;
}
int fromHsv(double h, double s, double v) {
  auto c = [&](double n) {
    double k = fmod(n + h * 6, 6);
    return int(lround(255 * v * (1 - s * clamp(min(k, 4 - k), 0., 1.))));
  };
  return c(5) << 16 | c(3) << 8 | c(1);
}
void setPart(int i, double v) {
  hsv[i] = sat(v);
  colour(editing) = fromHsv(hsv[0], hsv[1], hsv[2]);
  changed();
}
void setSwatch(int i) {
  colour(editing) = swatches[(i + Swatches) % Swatches];
  toHsv(colour(editing));
  changed();
}
int themeNow() {
  for (int i = 0; i < int(size(themes)); i++)
    if (auto &t = themes[i]; look.panel == t.panel && look.text == t.text && look.select == t.select && look.accent == t.accent)
      return i;
  return -1;
}
struct Range {
  int *v, lo, hi, step;
};
Range range(int i) {
  return i == Size      ? Range{&look.size, 80, 150, 5}
         : i == Opacity ? Range{&look.opacity, 30, 100, 2}
         : i == Corners ? Range{&look.corners, 0, 28, 2}
                        : Range{};
}
int *flag(int i) { return i == Files ? &look.files : i == Icons ? &look.icons : nullptr; }
void adjust(int i, int dir) {
  if (auto r = range(i); r.v) {
    int to = clamp(*r.v + dir * r.step, r.lo, r.hi);
    if (to == *r.v)
      return;
    *r.v = to;
    if (i == Size)
      type.stale = true;
  } else if (auto f = flag(i))
    *f = !*f;
  else if (i == Updates)
    checkUpdates = !checkUpdates;
  else if (i == Font)
    look.font = (look.font + dir + Type::Looks) % Type::Looks;
  else if (i == Colours) {
    int n = int(size(themes)), now = themeNow();
    auto &t = themes[now < 0 ? 0 : (now + dir + n) % n];
    look.panel = t.panel, look.text = t.text, look.select = t.select, look.accent = t.accent;
  } else
    return;
  changed();
}
void activate(int i) {
  if (isColour(i)) {
    editing = i;
    part = 0;
    toHsv(colour(i));
    page = ColourPage;
  } else if (i == Reset) {
    if (sure) {
      look = {};
      type.stale = true;
      changed();
    }
    sure = !sure;
  } else if (!range(i).v)
    adjust(i, 1);
}
void open() {
  at = 0;
  sure = false;
  page = LookPage;
}
void back() {
  sure = false;
  flush(true);
  page = page == ColourPage ? LookPage : ListPage;
}
void press(int vk) {
  int dir = vk == VK_LEFT ? -1 : vk == VK_RIGHT ? 1 : 0, step = vk == VK_UP ? -1 : vk == VK_DOWN ? 1 : 0;
  if (vk == VK_ESCAPE || vk == VK_BACK)
    return back();
  if (page == ColourPage) {
    if (step)
      part = (part + step + 4) % 4;
    else if (vk == VK_RETURN || vk == VK_SPACE)
      back();
    else if (dir && part < 3)
      setPart(part, hsv[part] + dir * (part ? .02 : 1 / 72.));
    else if (dir) {
      int now = dir > 0 ? -1 : 0;
      for (int i = 0; i < Swatches; i++)
        if (swatches[i] == colour(editing))
          now = i;
      setSwatch(now + dir);
    }
    return;
  }
  if (step || vk == VK_HOME || vk == VK_END) {
    at = vk == VK_HOME ? 0 : vk == VK_END ? Items - 1 : (at + step + Items) % Items;
    sure = false;
  } else if (vk == VK_RETURN || vk == VK_SPACE)
    activate(at);
  else if (dir && at != Reset && !isColour(at))
    adjust(at, dir);
}

// A slider; true while the mouse sets it, with the new value (0 to 1) in v.
bool slider(Panel &p, double x, double cy, double w, double &v, int id, Tint track, bool hue) {
  static int held = -1;
  if (!p.mouse.down)
    held = -1;
  if (p.mouse.click && p.over(x - 10, cy - 16, w + 20, 32))
    held = id;
  if (hue) {
    for (int i = 0; i < 36; i++)
      p.rect(x + w * i / 36, cy - 3, w / 36 + .5, 6, fromHsv((i + .5) / 36, 1, 1));
  } else {
    p.rect(x, cy - 3, w, 6, track, 1, 3);
    p.rect(x, cy - 3, max(6., w * v), 6, ink::primary, 1, 3);
  }
  p.rect(x + w * v - 9, cy - 9, 18, 18, ink::surface, 1, 9);
  p.rect(x + w * v - 7, cy - 7, 14, 14, ink::primary, 1, 7);
  if (held != id)
    return false;
  v = sat((p.mouse.x - x) / w);
  return true;
}
void draw(const vise_draw_api_v1 *d, Panel p, double listRight, double dt, bool moved) {
  static int drawn = LookPage;
  bool on = (page == LookPage || page == ColourPage) && state == Listing;
  shown = ease(shown, on ? 1 : 0, dt, 20);
  if (shown <= 0)
    return;
  if (on)
    drawn = page;
  const bool colours = drawn == ColourPage;
  if (!on)
    p.mouse = {};
  p.k = min(p.k, 1.2);
  const double k = p.k, H1 = 46 * k, Top = 36 + 44 * k, LineH = 24 * k, HintH = 12 + 28 * k, Track = 170;
  const string title = colours ? items[editing].name : "Customize";
  const string about = colours ? "Pick a color or mix your own." : sure ? "Press Enter again to reset." : items[at].about;
  vector<pair<string, string>> hints;
  const char *enter = colours || range(at).v || at == Font || at == Colours ? nullptr
                      : isColour(at) ? "Edit" : at == Reset ? "Reset" : "Change";
  hints.push_back({padHints ? "D-pad" : "Arrows", "Adjust"});
  if (enter)
    hints.push_back({padHints ? pad::name(pad::A) : "Enter", enter});
  hints.push_back({padHints ? pad::name(pad::B) : "Esc", "Back"});

  const char *parts[] = {"Hue", "Saturation", "Brightness", "Presets"};
  double names = 0, control = Track + 16 + p.width("100%", 17);
  for (auto &i : items)
    names = max(names, p.width(i.name, 18));
  for (auto n : Type::names)
    control = max(control, p.width(n, 17) + 56);
  constexpr double Dot = 24, DotGap = 8;
  const double inner = max(names + 32 + control, p.width("Presets", 18) + 32 + Swatches * (Dot + DotGap) - DotGap);
  const double W = inner + 2 * Pad, right = W - Pad;
  const int rows = colours ? 4 : Items;
  auto lines = p.split(about, 16, inner);
  const double foot = Top + rows * H1 + 8, H = foot + 16 + lines.size() * LineH + 8 + HintH + 10;
  const double lx = p.ox;
  p.ox = max(0., min(lx + (listRight + 12) * p.u, d->viewport_width - (W + Margin) * p.u)) - (1 - shown) * 32 * p.u;
  p.mouse.x -= (p.ox - lx) / p.u;
  p.alpha *= shown;
  sheet(p, W, H);
  p.text(Pad, 20 + 22 * k, title, 26, ink::onSurface, true);
  if (colours) {
    p.rect(right - 64, 20 + 22 * k - 15, 64, 30, ink::outline, 1, 8);
    p.rect(right - 62, 20 + 22 * k - 13, 60, 26, colour(editing), 1, 7);
    p.text(right - 76, 20 + 22 * k, "#" + hex(colour(editing)), 17, ink::onVariant, false, 2);
  }
  int &focus = colours ? part : at;
  for (int i = 0; i < rows; i++) {
    const double y = Top + i * H1, cy = y + H1 / 2;
    if (moved && !p.mouse.down && p.over(Inset, y, W - 2 * Inset, H1) && focus != i)
      focus = i, sure = false;
    const bool f = focus == i, hit = p.clicked(Inset, y, W - 2 * Inset, H1);
    if (hit)
      focus = i;
    if (f)
      p.rect(Inset, y, W - 2 * Inset, H1 - 2, ink::selected, 1, rowRound());
    const Tint text = f ? ink::onSelected : ink::onSurface, faint = f ? ink::onSelectedVariant : ink::onVariant,
               track = f ? mix(ink::selected, ink::onSelected, .3) : ink::outline;
    p.text(Pad, cy, colours ? parts[i] : items[i].name, 18, text);
    if (colours) {
      if (i < 3) {
        double v = hsv[i];
        if (slider(p, right - control + 8, cy, control - 16, v, 100 + i, track, !i))
          setPart(i, v);
      } else
        for (int j = 0; j < Swatches; j++) {
          double x = right - (Swatches - j) * (Dot + DotGap) + DotGap;
          bool now = swatches[j] == colour(editing);
          p.rect(x - 2, cy - Dot / 2 - 2, Dot + 4, Dot + 4, now ? text : track, 1, Dot);
          p.rect(x, cy - Dot / 2, Dot, Dot, swatches[j], 1, Dot);
          if (p.clicked(x - 4, cy - 18, Dot + 8, 36))
            setSwatch(j);
        }
      continue;
    }
    if (auto r = range(i); r.v) {
      // The text size waits until the mouse lets go: it moves this sheet, and the slider with it.
      static int waiting = 0;
      const int now = i == Size && waiting ? waiting : *r.v;
      double x = right - control + 8, w = Track - 8, v = double(now - r.lo) / (r.hi - r.lo);
      p.text(right, cy, to_string(now) + (i == Corners ? "" : "%"), 17, faint, false, 2);
      const bool held = slider(p, x, cy, w, v, i, track, false);
      int to = held ? min(r.hi, r.lo + int(lround(v * (r.hi - r.lo) / r.step)) * r.step) : now;
      if (i == Size)
        waiting = held ? to : 0;
      if (to != *r.v && !(held && i == Size)) {
        *r.v = to;
        if (i == Size)
          type.stale = true;
        changed();
      }
    } else if (i == Font || i == Colours) {
      int t = themeNow();
      p.chevron(right - control + 8, cy, faint, true);
      p.chevron(right - 6, cy, faint);
      p.text(right - control / 2, cy, i == Font ? Type::names[look.font] : t < 0 ? "Custom" : themes[t].name, 17, text, false, 1);
      if (hit)
        adjust(i, p.mouse.x > right - control && p.mouse.x < right - control / 2 ? -1 : 1);
    } else if (isColour(i)) {
      p.chevron(right - 6, cy, faint);
      p.rect(right - 54, cy - 13, 26, 26, track, 1, 13);
      p.rect(right - 52, cy - 11, 22, 22, colour(i), 1, 11);
      p.text(right - 66, cy, "#" + hex(colour(i)), 16, faint, false, 2);
      if (hit)
        activate(i);
    } else if (i == Reset) {
      if (sure)
        p.text(right, cy, "Sure?", 17, f ? ink::onSelected : ink::notice, true, 2);
      if (hit)
        activate(i);
    } else {
      bool yes = i == Updates ? checkUpdates : *flag(i);
      double sx = right - 44, knob = yes ? 16 : 12;
      p.rect(sx, cy - 12, 44, 24, yes ? ink::primary : track, 1, 12);
      p.rect(yes ? sx + 24 : sx + 6, cy - knob / 2, knob, knob, yes ? ink::onPrimary : faint, 1, knob / 2);
      if (hit)
        adjust(i, 1);
    }
  }
  p.rect(Pad, foot, W - 2 * Pad, 1, ink::outline);
  double y = foot + 16 + LineH / 2;
  for (auto &l : lines) {
    p.text(Pad, y, l, 16, sure ? ink::notice : ink::onVariant);
    y += LineH;
  }
  y += 8 + (HintH - LineH) / 2;
  double x = Pad;
  for (auto &h : hints)
    x += p.hint(x, y, h.first, h.second, true) + 20;
}
} // namespace custom
