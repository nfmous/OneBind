// Text for the menu, in Inter (built into the plugin) at its exact pixel size.
// The overlay's own text is stretched from cached glyphs, which looks soft. Each
// string is drawn once, in white, into one shared sheet; showing it means drawing the
// sheet clipped to that string, tinted. VISE has only 16 canvases for all mods
// together, so this uses a single one, and only while the menu is open.
#pragma once
struct Type {
  struct Face {
    HFONT font = nullptr; // 1000 units per em, for measuring
    double ascent = 0, height = 0, cap = 0;
  };
  struct Ink { // where a string is on the sheet
    int x = 0, y = 0, w = 0, h = 0;
    double ascent = 0, cap = 0;
  };
  struct Shelf {
    int y, h, x;
  };
  static constexpr int Pad = 2, Side = 1024; // the largest canvas VISE allows
  HDC dc = nullptr;
  Face faces[4]; // Inter regular, semibold; Segoe UI regular, semibold
  bool ready = false, broken = false;
  map<string, Ink> inks;
  map<string, double> widths; // per em
  vector<uint8_t> sheet;
  vector<Shelf> shelves;
  uint32_t canvas = 0;
  bool changed = false, refused = false, full = false;
  int misses = 0;
  uint64_t frame = 0, wiped = 0;

  static const wchar_t *family(int f) {
    static const wchar_t *n[] = {L"Inter", L"Inter SemiBold", L"Segoe UI", L"Segoe UI Semibold"};
    return n[f];
  }
  static HFONT make(int f, int em) {
    return CreateFontW(-em, 0, 0, 0, f & 1 ? FW_SEMIBOLD : FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                       OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, family(f));
  }
  static wstring wide(const string &s) {
    wstring w(MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0), 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), int(w.size()));
    return w;
  }
  // Slow, so it is done while the game loads.
  void start() {
    ready = true;
    for (int id : {101, 102})
      if (auto r = FindResourceW((HMODULE)&__ImageBase, MAKEINTRESOURCEW(id), (LPCWSTR)RT_RCDATA)) {
        DWORD n = 0;
        AddFontMemResourceEx(LockResource(LoadResource((HMODULE)&__ImageBase, r)),
                             SizeofResource((HMODULE)&__ImageBase, r), nullptr, &n);
      }
    HDC at = CreateCompatibleDC(nullptr);
    for (int f = 0; f < 4 && at; f++) {
      auto &a = faces[f];
      a.font = make(f, 1000);
      TEXTMETRICW t{};
      GLYPHMETRICS g{};
      MAT2 one{{0, 1}, {0, 0}, {0, 0}, {0, 1}};
      auto old = SelectObject(at, a.font);
      GetTextMetricsW(at, &t);
      GetGlyphOutlineW(at, L'H', GGO_METRICS, &g, 0, nullptr, &one);
      SelectObject(at, old);
      a.ascent = t.tmAscent / 1000.;
      a.height = t.tmHeight / 1000.;
      a.cap = g.gmptGlyphOrigin.y > 0 ? g.gmptGlyphOrigin.y / 1000. : .72;
    }
    broken = !at || !faces[0].font;
    if (at)
      DeleteDC(at);
  }
  bool prepared() { // on the overlay's thread, which must own the DC
    if (!ready)
      start();
    if (!dc && !broken)
      broken = !(dc = CreateCompatibleDC(nullptr));
    return !broken;
  }
  bool usable(const vise_draw_api_v1 *) { return canvas != 0; }

  // Every frame the menu shows, before anything is measured.
  void open(const vise_draw_api_v1 *d) {
    frame++;
    if (full && (!wiped || frame - wiped > 600)) { // make room, at most now and then
      inks.clear();
      shelves.clear();
      sheet.clear();
      full = false;
      wiped = frame;
    }
    if (canvas || refused)
      return;
    if (d->size < offsetof(vise_draw_api_v1, destroy_canvas) + sizeof(void *) || !d->create_canvas ||
        !d->update_canvas || !d->draw_canvas || !d->destroy_canvas || !d->push_clip_rect ||
        !d->pop_clip_rect || !prepared())
      refused = true;
    else if (!(canvas = d->create_canvas(d->ctx, Side, Side)))
      refused = true; // other mods use them all: the overlay's text until the menu opens again
    changed = true;
    misses = 0;
  }
  // After drawing: hand over what was added.
  void finish(const vise_draw_api_v1 *d) {
    if (!canvas || !changed || sheet.empty())
      return;
    changed = false;
    // The header does not name the success value, so compare with a canvas that cannot exist.
    if (d->update_canvas(d->ctx, canvas, sheet.data(), sheet.size(), Side * 4) ==
        d->update_canvas(d->ctx, UINT32_MAX, sheet.data(), sheet.size(), Side * 4))
      close(d), refused = true;
  }
  void close(const vise_draw_api_v1 *d) {
    if (canvas)
      d->destroy_canvas(d->ctx, canvas);
    canvas = 0;
    refused = false;
  }

  // Inter, or Segoe UI for a name with letters Inter lacks (Windows fills in the rest).
  int faceFor(const wstring &w, bool strong) {
    vector<WORD> g(w.size());
    SelectObject(dc, faces[strong].font);
    GetGlyphIndicesW(dc, w.data(), int(w.size()), g.data(), GGI_MARK_NONEXISTING_GLYPHS);
    return strong + (count(g.begin(), g.end(), WORD(0xffff)) ? 2 : 0);
  }
  double width(const string &s, double px, bool strong) {
    string key = (strong ? "b" : "r") + s;
    auto it = widths.find(key);
    if (it == widths.end()) {
      if (widths.size() > 1000)
        widths.clear();
      auto w = wide(s);
      SelectObject(dc, faces[faceFor(w, strong)].font);
      SIZE z{};
      GetTextExtentPoint32W(dc, w.data(), int(w.size()), &z);
      it = widths.emplace(key, z.cx / 1000.).first;
    }
    return it->second * px;
  }
  bool place(Ink &k) {
    Shelf *best = nullptr;
    for (auto &s : shelves)
      if (s.h >= k.h && s.h <= k.h * 1.3 + 2 && s.x + k.w <= Side && (!best || s.h < best->h))
        best = &s;
    if (!best) {
      int y = shelves.empty() ? 0 : shelves.back().y + shelves.back().h;
      if (y + k.h > Side || k.w > Side)
        return false;
      shelves.push_back({y, k.h, 0});
      best = &shelves.back();
    }
    k.x = best->x;
    k.y = best->y;
    best->x += k.w;
    return true;
  }
  // The string on the sheet, drawn there first if it is new. Drawn four times larger,
  // then averaged down.
  const Ink *ink(const string &s, double px, bool strong) {
    string key = (strong ? "b" : "r") + to_string(lround(px * 16)) + ":" + s;
    if (auto it = inks.find(key); it != inks.end())
      return &it->second;
    if (full || !prepared())
      return nullptr;
    constexpr int ss = 4;
    auto text = wide(s);
    int f = faceFor(text, strong);
    Ink k;
    k.w = int(ceil(width(s, px, strong))) + 2 * Pad;
    k.h = int(ceil(faces[f].height * px)) + 2 * Pad;
    k.ascent = faces[f].ascent * px + Pad;
    k.cap = faces[f].cap * px;
    if (!place(k)) {
      full = true;
      return nullptr;
    }
    if (sheet.empty()) {
      sheet.assign(size_t(Side) * Side * 4, 255);
      for (size_t i = 3; i < sheet.size(); i += 4)
        sheet[i] = 0;
    }
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), k.w * ss, -k.h * ss, 1, 32, BI_RGB};
    void *bits = nullptr;
    HDC to = CreateCompatibleDC(nullptr);
    HBITMAP bmp = to ? CreateDIBSection(to, &info, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
    HFONT font = make(f, int(lround(px * ss)));
    bool ok = bmp && bits && font;
    if (ok) {
      auto oldBmp = SelectObject(to, bmp), oldFont = SelectObject(to, font);
      SetBkMode(to, TRANSPARENT);
      SetTextColor(to, RGB(255, 255, 255));
      ok = TextOutW(to, Pad * ss, Pad * ss, text.data(), int(text.size()));
      GdiFlush();
      auto src = static_cast<const uint8_t *>(bits);
      for (int y = 0; y < k.h; y++)
        for (int x = 0; x < k.w; x++) {
          int sum = 0;
          for (int j = 0; j < ss; j++)
            for (int i = 0; i < ss; i++)
              sum += src[(size_t(y * ss + j) * k.w * ss + x * ss + i) * 4 + 1];
          sheet[(size_t(k.y + y) * Side + k.x + x) * 4 + 3] = uint8_t(sum / (ss * ss));
        }
      SelectObject(to, oldFont);
      SelectObject(to, oldBmp);
    }
    if (font)
      DeleteObject(font);
    if (bmp)
      DeleteObject(bmp);
    if (to)
      DeleteDC(to);
    if (!ok)
      return nullptr;
    changed = true;
    return &inks.emplace(key, k).first->second;
  }
  // x: left edge, cy: middle of the capitals, all in pixels. False: use the overlay's text.
  bool draw(const vise_draw_api_v1 *d, double x, double cy, const string &s, double px, bool strong,
            Tint c, double alpha) {
    if (s.empty())
      return true;
    if (s.size() > 1 && width(s, px, strong) + 2 * Pad > Side) { // too long for the sheet: in two parts
      size_t at = s.find(' ', s.size() / 2);
      at = at == string::npos ? s.size() / 2 : at + 1;
      while (at < s.size() && (s[at] & 0xC0) == 0x80)
        at++;
      if (at < s.size()) {
        auto left = s.substr(0, at);
        return draw(d, x, cy, left, px, strong, c, alpha) &&
               draw(d, x + width(left, px, strong), cy, s.substr(at), px, strong, c, alpha);
      }
    }
    auto k = ink(s, px, strong);
    if (!k)
      return false;
    float X = float(round(x) - Pad), Y = float(round(cy + k->cap / 2) - round(k->ascent));
    static const int missing = d->draw_canvas(d->ctx, UINT32_MAX, 0, 0, 1, 1, 0, 0, 0, 0);
    d->push_clip_rect(d->ctx, X, Y, float(k->w), float(k->h));
    bool shown = d->draw_canvas(d->ctx, canvas, X - k->x, Y - k->y, Side, Side, c.r, c.g, c.b,
                                float(alpha)) != missing;
    d->pop_clip_rect(d->ctx);
    if (shown)
      misses = 0;
    else if (++misses > 600) // the overlay lost it
      close(d);
    return shown;
  }
} type;
