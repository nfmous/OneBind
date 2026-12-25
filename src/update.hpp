// Looks once, while the game starts, whether GitHub has a newer release.
// github.com/<repo>/releases/latest redirects to the newest release, so the address it
// points to ends in the version. Only that address is read; nothing is downloaded.
#pragma once
#include <winhttp.h>
namespace update {
using Number = array<int, 3>;
constexpr const char *Page = "github.com/nfmous/OneBind";
enum { Looking, Failed, Done };
atomic<int> result{Looking};
Number newest{}; // set before result becomes Done

bool parse(string s, Number &out) { // "v1.1" or "1.1.0"; test releases such as "1.2-beta" are passed over
  static const regex form(R"(v?(\d{1,6})(?:\.(\d{1,6}))?(?:\.(\d{1,6}))?)");
  smatch m;
  if (!regex_match(s, m, form))
    return false;
  for (int i = 0; i < 3; i++)
    out[i] = m[i + 1].matched ? stoi(m[i + 1]) : 0;
  return true;
}
string text(const Number &n) {
  return to_string(n[0]) + "." + to_string(n[1]) + "." + to_string(n[2]);
}
bool ask(Number &out) {
  struct Handle {
    HINTERNET h;
    ~Handle() { if (h) WinHttpCloseHandle(h); }
  };
  Handle web{WinHttpOpen(L"OneBind", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0)};
  if (!web.h)
    return false;
  WinHttpSetTimeouts(web.h, 5000, 5000, 5000, 5000);
  Handle site{WinHttpConnect(web.h, L"github.com", INTERNET_DEFAULT_HTTPS_PORT, 0)};
  if (!site.h)
    return false;
  Handle call{WinHttpOpenRequest(site.h, L"HEAD", L"/nfmous/OneBind/releases/latest", nullptr,
                                 WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)};
  DWORD off = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES;
  wchar_t to[512];
  DWORD size = sizeof to;
  if (!call.h || !WinHttpSetOption(call.h, WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof off) ||
      !WinHttpSendRequest(call.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0) ||
      !WinHttpReceiveResponse(call.h, nullptr) ||
      !WinHttpQueryHeaders(call.h, WINHTTP_QUERY_LOCATION, nullptr, to, &size, nullptr))
    return false;
  wstring where(to, size / sizeof *to);
  const wstring mark = L"/releases/tag/";
  auto at = where.find(mark);
  if (at == wstring::npos)
    return false;
  string tag;
  for (wchar_t c : where.substr(at + mark.size()))
    tag += c < 128 ? char(c) : '?';
  return parse(tag, out);
}
DWORD WINAPI look(void *) {
  int r = Failed;
  try {
    if (ask(newest))
      r = Done;
  } catch (...) {
  }
  result = r;
  return 0;
}
void start() { // in the background: the game never waits for it
  if (HANDLE t = CreateThread(nullptr, 0, look, nullptr, 0, nullptr))
    CloseHandle(t);
  else
    result = Failed;
}

// Several mods may show such a message at once. Each takes the first free place by
// creating a mutex with that place's name, and gives it back when its message is gone.
struct Place {
  HANDLE held = nullptr;
  int index = 0;
  void take() {
    for (index = 0; index < 8; index++) {
      auto name = L"Local\\ModUpdateToast." + to_wstring(GetCurrentProcessId()) + L"." + to_wstring(index);
      held = CreateMutexW(nullptr, FALSE, name.c_str());
      if (held && GetLastError() != ERROR_ALREADY_EXISTS)
        return;
      release();
    }
    index = 0;
  }
  void release() {
    if (held)
      CloseHandle(held);
    held = nullptr;
  }
};
} // namespace update
