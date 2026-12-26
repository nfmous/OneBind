// The editor for menus the player adds by hand: a sheet beside the list, like Customize.
#pragma once
namespace entry {
enum Item { Name, Key, Close, Return, Save, Remove };
constexpr size_t Longest = 40;
int at = Name, editing = -1; // editing: which of the added menus, -1 for a new one
wstring name;
int vk = 0, mods = 0, closeVk = 0, closeMods = 0;
bool returns = true;
bool listening = false, sure = false; // sure: Remove was pressed once
string problem;
double shown = 0;

void open(int i) {
  editing = i;
  name = i < 0 ? L"" : Type::wide(added[i].name);
  vk = i < 0 ? 0 : added[i].vk;
  mods = i < 0 ? 0 : added[i].mods;
  closeVk = i < 0 ? 0 : added[i].closeVk;
  closeMods = i < 0 ? 0 : added[i].closeMods;
  returns = i < 0 || added[i].comeBack;
  at = Name;
  listening = sure = false;
  problem.clear();
  page = EntryPage;
}
void back() {
  listening = sure = false;
  page = ListPage;
}
int items() { return editing < 0 ? Remove : Remove + 1; }
void move(int to) {
  at = to;
  listening = sure = false;
  problem.clear();
}
void done(int show) { // the list changed: write it and go to that entry
  save();
  findMods();
  row = clamp(row, 0, int(::mods.size()));
  for (int i = 0; i < int(::mods.size()); i++)
    if (::mods[i].kind == Added && ::mods[i].slot == show)
      row = i;
  back();
}
void store() {
  while (!name.empty() && name.back() == L' ')
    name.pop_back();
  if (name.empty() || !vk) {
    const bool noName = name.empty();
    move(noName ? Name : Key);
    listening = !noName;
    problem = noName ? "Type a name first." : "Choose the key that opens this menu.";
    return;
  }
  AddedMenu m{Type::narrow(name), vk, mods, closeVk, closeMods, returns};
  if (closeVk == vk && closeMods == mods)
    m.closeVk = m.closeMods = 0;
  int i = editing;
  if (i < 0)
    i = int(added.size()), added.push_back(m);
  else
    added[i] = m;
  done(i);
}
void activate(int i) {
  at = i;
  problem.clear();
  if (i == Key || i == Close)
    listening = true;
  else if (i == Return)
    returns = !returns;
  else if (i == Save)
    store();
  else if (i == Remove) {
    if (sure) {
      added.erase(added.begin() + editing);
      done(-1);
    } else
      sure = true;
  }
}
bool typing() { return at == Name && !listening; }
// Whether a key belongs to the editor even if it is also the one that closes OneBind.
bool wants(const Stroke &k) { return page == EntryPage && (listening || (typing() && k.letter)); }
void press(const Stroke &k) {
  const bool repeat = k.mods & VISE_KEY_MOD_REPEAT;
  if (listening) {
    if (repeat)
      return;
    if (k.vk == VK_ESCAPE && (k.pad || at != Close)) { // Esc can be the key that closes a menu
      listening = false;
      return;
    }
    if (k.vk != VK_UP && k.vk != VK_DOWN) {
      const bool half = k.vk <= VK_XBUTTON2 || k.vk == VK_RETURN || (k.vk >= VK_SHIFT && k.vk <= VK_MENU) ||
                        k.vk == VK_CAPITAL || k.vk == VK_LWIN || k.vk == VK_RWIN ||
                        (k.vk >= VK_LSHIFT && k.vk <= VK_RMENU) || k.vk == VK_PROCESSKEY;
      if (half) // Ctrl, Shift and Alt only count together with another key
        return;
      if (k.vk == menuKey) {
        problem = keyName(menuKey) + " opens OneBind. Choose another key.";
        return;
      }
      const int with = k.mods & (VISE_KEY_MOD_SHIFT | VISE_KEY_MOD_CTRL | VISE_KEY_MOD_ALT);
      if (at == Close)
        closeVk = k.vk, closeMods = with;
      else
        vk = k.vk, mods = with;
      move(Save);
      return;
    }
    listening = false;
  }
  if (k.vk == VK_ESCAPE)
    return back();
  if (k.vk == VK_UP || k.vk == VK_DOWN || k.vk == VK_TAB)
    return move((at + (k.vk == VK_UP ? items() - 1 : 1)) % items());
  if (typing()) {
    if (k.vk == VK_BACK) {
      if (!name.empty())
        name.pop_back();
    } else if (k.vk == VK_RETURN && !repeat) {
      move(Key);
      listening = !vk;
    } else if (k.letter && name.size() < Longest &&
               !(name.empty() && (k.letter == L' ' || k.letter == L';' || k.letter == L'['))) { // those mean something in the INI
      name += k.letter;
      problem.clear();
    }
    return;
  }
  if (repeat)
    return;
  if (k.vk == VK_BACK)
    back();
  else if (k.vk == VK_RETURN || k.vk == VK_SPACE)
    activate(at);
}
string clash() { // a real key press reaches every mod that listens for it
  for (auto &m : ::mods)
    if (vk && m.vk == vk && m.mods == mods && !(m.kind == Added && m.slot == editing))
      return m.name + " uses " + chordName(vk, mods) + " too, so both may open.";
  if (returns && (closeVk == VK_ESCAPE || closeVk == VK_BACK))
    return "If " + keyName(closeVk) + " also goes back a page in that menu, OneBind may return too early.";
  return "";
}

void draw(const vise_draw_api_v1 *d, Panel p, double listRight, double dt) {
  static double blink = 0;
  const bool on = page == EntryPage && state == Listing;
  shown = ease(shown, on ? 1 : 0, dt, 20);
  if (shown <= 0)
    return;
  if (!on)
    p.mouse = {};
  blink = fmod(blink + dt, 1);
  p.k = min(p.k, 1.2);
  const double k = p.k, H1 = 50 * k, LineH = 23 * k, HintH = 12 + 28 * k, inner = 470 * k, Field = 270 * k;
  const double W = inner + 2 * Pad, right = W - Pad;
  const char *labels[] = {"Name", "Menu key", "Close key", "Return here after it", editing < 0 ? "Add to the list" : "Save", "Remove from the list"};
  const auto about = p.split("For a menu OneBind did not find by itself. It can be from a mod that does not use VISE.", 16, inner);
  const auto warning = p.split(returns ? "OneBind often can't tell if a menu added here is open or closed. It tries to return when you close it. If it doesn't, press " +
                                             keyName(menuKey) + "."
                                       : "OneBind will not return by itself. After you close this menu, press " + keyName(menuKey) + " to open OneBind again.", 16, inner - 32);
  const string said = !problem.empty() ? problem : sure ? "Press Enter again to remove it." : clash();
  const auto trouble = p.split(said, 16, inner);
  const double Top = 36 + 44 * k + about.size() * LineH + 12;
  const double warnTop = Top + items() * H1 + (trouble.empty() ? 8 : 16 + trouble.size() * LineH), warnH = 24 + warning.size() * LineH;
  const double H = warnTop + warnH + 10 + HintH + 10;
  const double lx = p.ox;
  p.ox = max(0., min(lx + (listRight + 12) * p.u, d->viewport_width - (W + Margin) * p.u)) - (1 - shown) * 32 * p.u;
  p.mouse.x -= (p.ox - lx) / p.u;
  p.alpha *= shown;
  sheet(p, W, H);
  p.text(Pad, 20 + 22 * k, editing < 0 ? "Add a mod menu" : "Edit this entry", 26, ink::onSurface, true);
  double y = 36 + 44 * k + LineH / 2;
  for (auto &l : about)
    p.text(Pad, y, l, 16, ink::onVariant), y += LineH;

  int hit = -1;
  for (int i = 0; i < items(); i++) {
    const double top = Top + i * H1, cy = top + (H1 - 2) / 2;
    const bool f = at == i, over = p.over(Inset, top, W - 2 * Inset, H1 - 2);
    if (p.clicked(Inset, top, W - 2 * Inset, H1 - 2))
      hit = i;
    if (f || over)
      p.rect(Inset, top, W - 2 * Inset, H1 - 2, f ? ink::selected : ink::raised, 1, rowRound());
    p.text(Pad, cy, labels[i], 18, f ? ink::onSelected : i == Save ? ink::accentText : ink::onSurface, i == Save);
    if (i == Remove && sure)
      p.text(right, cy, "Sure?", 17, ink::onSelected, true, 2);
    if (i == Return) {
      const Tint track = f ? mix(ink::selected, ink::onSelected, .3) : ink::outline;
      const double sx = right - 44, knob = returns ? 16 : 12;
      p.rect(sx, cy - 12, 44, 24, returns ? ink::primary : track, 1, 12);
      p.rect(returns ? sx + 24 : sx + 6, cy - knob / 2, knob, knob, returns ? ink::onPrimary : ink::onVariant, 1, knob / 2);
    }
    if (i > Close)
      continue;
    const bool ask = f && listening;
    const double x = right - Field, h = 36 * k;
    p.rect(x, cy - h / 2, Field, h, f ? ink::primary : ink::outline, 1, 9);
    p.rect(x + 2, cy - h / 2 + 2, Field - 4, h - 4, ink::surface, 1, 7);
    string value = i == Name ? Type::narrow(name) : ask ? "Press the key now"
                   : i == Close ? closeVk ? chordName(closeVk, closeMods) : "Same key"
                   : vk ? chordName(vk, mods) : "Choose a key";
    if (i == Name && name.empty())
      value = "Type a name";
    const bool faint = i == Name ? name.empty() : ask || (i == Close ? !closeVk : !vk);
    double w = p.width(value, 17);
    if (i == Name)
      for (auto rest = name; w > Field - 28 && rest.size() > 1; w = p.width(value, 17)) // the end is what is being typed
        rest.erase(0, 1), value = Type::narrow(rest);
    p.text(x + 12, cy, value, 17, faint ? mix(ink::onVariant, ink::surface, .25) : ink::onSurface);
    if (f && (i == Name || ask) && blink < .55)
      p.rect(x + 12 + (i == Name && name.empty() ? -4 : w + 2), cy - 11 * k, 2, 22 * k, ink::accentText);
  }
  y = Top + items() * H1 + 8 + LineH / 2;
  for (auto &l : trouble)
    p.text(Pad, y, l, 16, ink::notice), y += LineH;
  p.rect(Pad, warnTop, inner, warnH, ink::notice, .13, min(12., rowRound()));
  y = warnTop + 12 + LineH / 2;
  for (auto &l : warning)
    p.text(Pad + 16, y, l, 16, ink::notice), y += LineH;

  vector<pair<string, string>> hints;
  if (!listening)
    hints = {{padHints ? "D-pad" : "Arrows", "Move"},
             {padHints ? pad::name(pad::A) : "Enter", at == Name ? "Next" : at <= Return ? "Change" : at == Save ? "Save" : "Remove"}};
  hints.push_back({padHints ? pad::name(pad::B) : listening && at == Close ? "Arrows" : "Esc", listening ? "Cancel" : "Back"});
  double x = Pad;
  for (auto &h : hints)
    x += p.hint(x, warnTop + warnH + 10 + HintH / 2, h.first, h.second, true) + 20;
  if (hit >= 0) {
    if (hit != at)
      move(hit);
    if (hit != Name)
      activate(hit);
  }
}
} // namespace entry
