// Which script is asking for a key. VISE gives every script an object of its own that holds its
// file name ("@name.luau"), and asks for the script's keys from inside that object's functions.
// So the object is in one of the registers those functions keep, and unwinding the stack shows
// them. Where exactly differs between VISE builds, so it is learned here: a place counts once it
// has shown two different scripts. Memory is only read, and in a way that cannot fault.
// Until something is learned the answer is "", and the caller treats all scripts alike.
#pragma once
namespace caller {
struct Place {
  uintptr_t function;
  int reg;
  size_t offset;
  bool operator<(const Place &o) const { return tie(function, reg, offset) < tie(o.function, o.reg, o.offset); }
};
mutex door;
map<Place, set<string>> seen;   // while learning
map<pair<uintptr_t, int>, size_t> known;
atomic<bool> learned{false};
int tries = 4000; // learning costs a little, so it ends some day even without a result

bool read(uintptr_t at, void *to, size_t n) {
  SIZE_T got = 0;
  return ReadProcessMemory(GetCurrentProcess(), (void *)at, to, n, &got) && got == n;
}
string nameIn(const unsigned char *s) { // a std::string as Microsoft's library lays it out
  uint64_t size, most, at;
  memcpy(&at, s, 8), memcpy(&size, s + 16, 8), memcpy(&most, s + 24, 8);
  if (size < 6 || size > 200 || most < size || most < 15 || most > 4096 || (most > 15 && at < 0x10000))
    return "";
  char text[201];
  if (most == 15)
    memcpy(text, s, size);
  else if (!read(at, text, size))
    return "";
  string name(text, size);
  if (name[0] != '@')
    return "";
  const string end = lower(name.substr(name.rfind('.') == string::npos ? 0 : name.rfind('.')));
  return end == ".luau" || end == ".lua" ? name.substr(1) : "";
}
void learn(uintptr_t function, int reg, uintptr_t p) {
  static vector<unsigned char> copy(48 << 10);
  MEMORY_BASIC_INFORMATION m;
  if (p < 0x10000 || p % 8 || !VirtualQuery((void *)p, &m, sizeof m) || m.State != MEM_COMMIT || m.Type != MEM_PRIVATE ||
      (m.Protect & 0xff) != PAGE_READWRITE)
    return;
  const size_t n = min<size_t>(copy.size(), uintptr_t(m.BaseAddress) + m.RegionSize - p);
  if (n < 32 || !read(p, copy.data(), n))
    return;
  for (size_t at = 0; at + 32 <= n; at += 8)
    if (auto name = nameIn(&copy[at]); !name.empty()) {
      auto &names = seen[{function, reg, at}];
      names.insert(name);
      if (names.size() > 1 && known.emplace(make_pair(function, reg), at).second)
        learned = true;
      return;
    }
}
__declspec(noinline) string walk(HMODULE runtime, bool learning) {
  CONTEXT c;
  RtlCaptureContext(&c);
  bool inside = false;
  for (int i = 0; i < 80 && c.Rip; i++) {
    DWORD64 base = 0;
    auto f = RtlLookupFunctionEntry(c.Rip, &base, nullptr);
    if (base == DWORD64(runtime) && f) {
      inside = true;
      const DWORD64 kept[] = {c.Rbx, c.Rbp, c.Rsi, c.Rdi, c.R12, c.R13, c.R14, c.R15};
      const uintptr_t function = uintptr_t(base + f->BeginAddress);
      for (int r = 0; r < 8; r++) {
        if (learning)
          learn(function, r, kept[r]);
        else if (auto it = known.find({function, r}); it != known.end()) {
          unsigned char s[32];
          if (read(kept[r] + it->second, s, sizeof s))
            if (auto name = nameIn(s); !name.empty())
              return name;
        }
      }
    } else if (inside && f)
      break; // back in whatever runs the scripts
    if (f) {
      void *data;
      DWORD64 frame;
      RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, f, &c, &data, &frame, nullptr);
    } else if (!read(c.Rsp, &c.Rip, 8))
      break;
    else
      c.Rsp += 8;
  }
  return "";
}
string script(HMODULE runtime) {
  lock_guard<mutex> lock(door);
  string name = walk(runtime, false);
  if (name.empty() && tries > 0) { // only calls that nothing known explains teach anything
    tries--;
    walk(runtime, true);
    name = walk(runtime, false);
  }
  return name;
}
} // namespace caller
