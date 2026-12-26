// Drawing helpers: Material 3 dark colours, shapes and text.
#pragma once
double sat(double x) { return clamp(x, 0., 1.); }
struct Tint {
  float r, g, b;
  Tint(int c)
      : r((c >> 16) / 255.f), g((c >> 8 & 255) / 255.f), b((c & 255) / 255.f) {}
};
Tint mix(Tint a, Tint b, double f) {
  float t = float(sat(f));
  a.r += (b.r - a.r) * t;
  a.g += (b.g - a.g) * t;
  a.b += (b.b - a.b) * t;
  return a;
}
double ease(double from, double to, double dt, double rate) {
  double x = to + (from - to) * exp(-dt * rate);
  return abs(x - to) < 1e-3 ? to : x;
}
namespace ink { // Material roles; look.hpp sets them from the player's colours
Tint surface = 0, raised = 0, onSurface = 0, onVariant = 0, outline = 0, primary = 0, accentText = 0,
     onPrimary = 0, selected = 0, onSelected = 0, onSelectedVariant = 0, tonal = 0, onTonal = 0, notice = 0;
}
#include "type.hpp"
struct Mouse {
  double x = -1, y = -1, wheel = 0;
  bool live = false, down = false, click = false;
};
struct Panel {
  const vise_draw_api_v1 *d;
  double ox, oy, u, alpha;
  Mouse mouse;
  double k = 1; // text size, times this

  void rect(double x, double y, double w, double h, Tint c, double a = 1,
            double r = 0) {
    if (w > 0 && h > 0)
      d->draw_rect(d->ctx, ox + x * u, oy + y * u, w * u, h * u, c.r, c.g, c.b,
                   a * alpha, min({r, w / 2, h / 2}) * u);
  }
  bool px() {
    return d->size >= offsetof(vise_draw_api_v1, measure_text_px) + sizeof(void *) &&
           d->draw_text_px && d->measure_text_px;
  }
  double width(const string &s, double size, bool strong = false) {
    size *= k;
    if (type.usable(d))
      return type.width(s, size, strong);
    float w = 0, h = 0;
    if (px())
      d->measure_text_px(d->ctx, {s.data(), s.size()}, size * u, strong, &w, &h);
    else
      d->measure_text(d->ctx, {s.data(), s.size()}, size * u / 16, &w, &h);
    return w / u;
  }
  // Vertically centred on cy. align: 0 left, 1 centre, 2 right.
  void text(double x, double cy, const string &s, double size, Tint c,
            bool strong = false, int align = 0) {
    x -= align * width(s, size, strong) / 2;
    size *= k;
    if (type.usable(d) && type.draw(d, ox + x * u, oy + cy * u, s, size * u, strong, c, alpha))
      return;
    double top = oy + (cy - size * .5) * u;
    if (px())
      d->draw_text_px(d->ctx, ox + x * u, top, {s.data(), s.size()}, size * u,
                      strong, c.r, c.g, c.b, alpha, 0);
    else
      d->draw_text(d->ctx, ox + x * u, top, {s.data(), s.size()}, size * u / 16,
                   c.r, c.g, c.b, alpha, 0);
  }
  vector<string> split(const string &s, double size, double w) {
    vector<string> rows;
    istringstream in(s);
    for (string word; in >> word;)
      if (rows.empty() || width(rows.back() + " " + word, size) > w + .5)
        rows.push_back(word);
      else
        rows.back() += " " + word;
    return rows;
  }
  bool over(double x, double y, double w, double h) {
    return mouse.live && mouse.x >= x && mouse.x < x + w && mouse.y >= y &&
           mouse.y < y + h;
  }
  bool clicked(double x, double y, double w, double h) {
    return mouse.click && over(x, y, w, h);
  }
  // Of dots, not lines: some overlays stretch draw_line right across the screen.
  void chevron(double x, double cy, Tint c, bool left = false) {
    constexpr int Dots = 8; // on each arm
    constexpr double Thick = 2.2;
    for (int i = -Dots; i <= Dots; i++) {
      double in = 3 - 6. * abs(i) / Dots; // 3 at the tip, -3 at both ends
      rect(x + (left ? -in : in) - Thick / 2, cy + 6. * i / Dots - Thick / 2, Thick, Thick, c, 1, Thick / 2);
    }
  }
  // A key and what it does. Returns its width; draws only when asked to.
  double hint(double x, double cy, const string &key, const string &what, bool draw) {
    double w = max(28 * k, width(key, 15, true) + 18);
    if (draw) {
      rect(x, cy - 14 * k, w, 28 * k, ink::raised, 1, 8);
      text(x + w / 2, cy, key, 15, ink::onSurface, true, 1);
      text(x + w + 8, cy, what, 15, ink::onVariant);
    }
    return w + 8 + width(what, 15);
  }
};
Mouse readMouse(const vise_draw_api_v1 *d, double ox, double oy, double u) {
  static bool held = false;
  static int wheel = 0;
  static bool wheelKnown = false;
  Mouse m;
  HWND window = GetForegroundWindow();
  DWORD pid = 0;
  GetWindowThreadProcessId(window, &pid);
  POINT pt;
  RECT rc, clip;
  // LarpMoreBetter pins the pointer to one pixel while it steers the camera.
  bool pinned = GetClipCursor(&clip) && clip.right - clip.left <= 2;
  bool down = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
  if (pid == GetCurrentProcessId() && !pinned && GetCursorPos(&pt) &&
      ScreenToClient(window, &pt) && GetClientRect(window, &rc) && rc.right &&
      rc.bottom) {
    m.live = true;
    m.x = (pt.x * d->viewport_width / rc.right - ox) / u;
    m.y = (pt.y * d->viewport_height / rc.bottom - oy) / u;
    m.down = down;
    m.click = down && !held;
  }
  held = down;
  // Wheel total from ViceHook, when present.
  struct {
    uint32_t size = 24;
    float x = 0, y = 0;
    int32_t inside = 0;
    uint32_t buttons = 0;
    int32_t wheel = 0;
  } state;
  static_assert(sizeof state == 24);
  if (auto module = GetModuleHandleW(L"ViceHook.dll"))
    if (auto get = (int(__cdecl *)(void *))GetProcAddress(module, "getMouseState")) {
      get(&state);
      if (wheelKnown && m.live)
        m.wheel = (state.wheel - wheel) / 120.;
      wheel = state.wheel;
      wheelKnown = true;
    }
  return m;
}
