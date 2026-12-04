// M0 prototype: custom-drawn timeline (Win32) with a real UIA fragment tree.
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <uiautomation.h>
#include <string>
#include "../core/a11y_tree.h"
using namespace tk;
#ifdef _MSC_VER
#define IIDOF(x) __uuidof(x)
#else
#define IIDOF(x) IID_##x
#endif

static Project g_p; static View g_v; static HWND g_hwnd;
static std::wstring W(const std::string& s) { int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, 0, 0); std::wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n); w.resize(n ? n - 1 : 0); return w; }

class Node;
static IRawElementProviderFragmentRoot* g_root = nullptr;

// Node identity = (track, item) with -1 meaning "not that level"; resolved against the live model each call.
class Node : public IRawElementProviderSimple, public IRawElementProviderFragment, public IRawElementProviderFragmentRoot {
  LONG rc = 1; int t, i;  // t=-1: root; i=-1: track
  const AccNode* find(const AccNode& root) const { if (t < 0) return &root; if (i < 0) return &root.children[t]; return &root.children[t].children[i]; }
  bool valid() const { return t < 0 || (t < (int)g_p.tracks.size() && (i < 0 || i < (int)g_p.tracks[t].items.size())); }
public:
  Node(int t_, int i_) : t(t_), i(i_) {}
  STDMETHODIMP QueryInterface(REFIID r, void** o) override {
    if (r == IID_IUnknown || r == IIDOF(IRawElementProviderSimple)) *o = static_cast<IRawElementProviderSimple*>(this);
    else if (r == IIDOF(IRawElementProviderFragment)) *o = static_cast<IRawElementProviderFragment*>(this);
    else if (r == IIDOF(IRawElementProviderFragmentRoot) && t < 0) *o = static_cast<IRawElementProviderFragmentRoot*>(this);
    else { *o = nullptr; return E_NOINTERFACE; }
    AddRef(); return S_OK; }
  STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&rc); }
  STDMETHODIMP_(ULONG) Release() override { LONG r = InterlockedDecrement(&rc); if (!r) delete this; return r; }
  // Simple
  STDMETHODIMP get_ProviderOptions(ProviderOptions* o) override { *o = ProviderOptions_ServerSideProvider; return S_OK; }
  STDMETHODIMP GetPatternProvider(PATTERNID, IUnknown** o) override { *o = nullptr; return S_OK; }
  STDMETHODIMP GetPropertyValue(PROPERTYID id, VARIANT* v) override {
    VariantInit(v);
    if (!valid()) return UIA_E_ELEMENTNOTAVAILABLE;
    AccNode tree = build_tree(g_p, g_v, 1000); const AccNode* n = find(tree);
    switch (id) {
      case UIA_NamePropertyId: v->vt = VT_BSTR; v->bstrVal = SysAllocString(W(n->name).c_str()); break;
      case UIA_HelpTextPropertyId: if (!n->value.empty()) { v->vt = VT_BSTR; v->bstrVal = SysAllocString(W(n->value).c_str()); } break;
      case UIA_ControlTypePropertyId: v->vt = VT_I4; v->lVal = t < 0 ? UIA_ListControlTypeId : UIA_ListItemControlTypeId; break;
      case UIA_IsKeyboardFocusablePropertyId: case UIA_IsEnabledPropertyId: case UIA_IsContentElementPropertyId: case UIA_IsControlElementPropertyId:
        v->vt = VT_BOOL; v->boolVal = VARIANT_TRUE; break;
      case UIA_HasKeyboardFocusPropertyId: v->vt = VT_BOOL; v->boolVal = n->focused ? VARIANT_TRUE : VARIANT_FALSE; break;
      case UIA_AutomationIdPropertyId: { std::wstring s = L"tl" + std::to_wstring(t) + L"_" + std::to_wstring(i); v->vt = VT_BSTR; v->bstrVal = SysAllocString(s.c_str()); break; }
    }
    return S_OK; }
  STDMETHODIMP get_HostRawElementProvider(IRawElementProviderSimple** o) override {
    *o = nullptr; if (t < 0) return UiaHostProviderFromHwnd(g_hwnd, o); return S_OK; }
  // Fragment
  STDMETHODIMP Navigate(NavigateDirection d, IRawElementProviderFragment** o) override {
    *o = nullptr; if (!valid()) return UIA_E_ELEMENTNOTAVAILABLE;
    int nt = (int)g_p.tracks.size();
    auto make = [&](int a, int b) { *o = new Node(a, b); };
    if (t < 0) { if (d == NavigateDirection_FirstChild && nt) make(0, -1); else if (d == NavigateDirection_LastChild && nt) make(nt - 1, -1); }
    else if (i < 0) {
      int ni = (int)g_p.tracks[t].items.size();
      if (d == NavigateDirection_Parent) make(-1, -1);
      else if (d == NavigateDirection_NextSibling && t + 1 < nt) make(t + 1, -1);
      else if (d == NavigateDirection_PreviousSibling && t > 0) make(t - 1, -1);
      else if (d == NavigateDirection_FirstChild && ni) make(t, 0);
      else if (d == NavigateDirection_LastChild && ni) make(t, ni - 1);
    } else {
      int ni = (int)g_p.tracks[t].items.size();
      if (d == NavigateDirection_Parent) make(t, -1);
      else if (d == NavigateDirection_NextSibling && i + 1 < ni) make(t, i + 1);
      else if (d == NavigateDirection_PreviousSibling && i > 0) make(t, i - 1);
    }
    return S_OK; }
  STDMETHODIMP GetRuntimeId(SAFEARRAY** o) override {
    if (t < 0) { *o = nullptr; return S_OK; }  // root: UIA derives it from the HWND
    int ids[4] = {UiaAppendRuntimeId, 1000 + t, i + 1, 0};
    *o = SafeArrayCreateVector(VT_I4, 0, 3); for (LONG k = 0; k < 3; ++k) SafeArrayPutElement(*o, &k, &ids[k]); return S_OK; }
  STDMETHODIMP get_BoundingRectangle(UiaRect* r) override {
    if (!valid()) return UIA_E_ELEMENTNOTAVAILABLE;
    RECT cr; GetClientRect(g_hwnd, &cr);
    AccNode tree = build_tree(g_p, g_v, cr.right); const AccNode* n = find(tree);
    POINT p{n->rect.x, n->rect.y}; ClientToScreen(g_hwnd, &p);
    r->left = p.x; r->top = p.y; r->width = n->rect.w; r->height = n->rect.h; return S_OK; }
  STDMETHODIMP GetEmbeddedFragmentRoots(SAFEARRAY** o) override { *o = nullptr; return S_OK; }
  STDMETHODIMP SetFocus() override { if (valid()) { g_p.cur_track = t < 0 ? g_p.cur_track : t; g_p.cur_item = i; InvalidateRect(g_hwnd, 0, TRUE); } return S_OK; }
  STDMETHODIMP get_FragmentRoot(IRawElementProviderFragmentRoot** o) override { *o = new Node(-1, -1); return S_OK; }
  // FragmentRoot
  STDMETHODIMP ElementProviderFromPoint(double x, double y, IRawElementProviderFragment** o) override {
    POINT p{(LONG)x, (LONG)y}; ScreenToClient(g_hwnd, &p); AccNode tree = build_tree(g_p, g_v, 1000);
    for (int a = 0; a < (int)tree.children.size(); ++a) for (int b = 0; b < (int)tree.children[a].children.size(); ++b) {
      const Rect& r = tree.children[a].children[b].rect; if (p.x >= r.x && p.x < r.x + r.w && p.y >= r.y && p.y < r.y + r.h) { *o = new Node(a, b); return S_OK; } }
    *o = nullptr; return S_OK; }
  STDMETHODIMP GetFocus(IRawElementProviderFragment** o) override { *o = new Node(g_p.cur_track, g_p.cur_item); return S_OK; }
};

// Spoken announcement that does not depend on NVDA reading the UIA tree: a UIA notification event
// on the root element (NVDA reads these as speech). Used for every movement and action.
static void speak(const std::string& text) {
  if (text.empty() || !UiaClientsAreListening()) return;
  IRawElementProviderSimple* root = new Node(-1, -1);
  BSTR msg = SysAllocString(W(text).c_str()); BSTR act = SysAllocString(L"sre-announce");
  UiaRaiseNotificationEvent(root, NotificationKind_Other, NotificationProcessing_ImportantMostRecent, msg, act);
  SysFreeString(msg); SysFreeString(act); root->Release();
}
static void notify_focus() {
  if (UiaClientsAreListening()) {
    IRawElementProviderSimple* n = new Node(g_p.cur_track, g_p.cur_item);
    UiaRaiseAutomationEvent(n, UIA_AutomationFocusChangedEventId); n->Release();
  }
  speak(announce_focus(g_p));
}

// Standard controls with real keyboard focus: NVDA reads native list boxes reliably.
static HWND g_lt, g_li, g_lbl1, g_lbl2;
static std::wstring track_text(int i) {
  const Track& t = g_p.tracks[i];
  std::string s = "Pista " + std::to_string(i + 1) + " de " + std::to_string(g_p.tracks.size()) + ": " + t.name +
    (t.mute ? ", silenciada" : ", activa") + (t.solo ? ", solo" : "") + ", " + std::to_string(t.items.size()) + (t.items.size() == 1 ? " elemento" : " elementos");
  return W(s);
}
static std::wstring item_text(int i) {
  const Track& t = g_p.tracks[g_p.cur_track]; const Item& it = t.items[i];
  std::string s = "Elemento " + std::to_string(i + 1) + " de " + std::to_string(t.items.size()) + ": " + it.name +
    ", inicio " + fmt_time(it.start) + ", duración " + fmt_time(it.length);
  return W(s);
}
static void fill_items() {
  SendMessageW(g_li, LB_RESETCONTENT, 0, 0);
  if (g_p.tracks.empty()) return;
  for (int i = 0; i < (int)g_p.tracks[g_p.cur_track].items.size(); ++i) SendMessageW(g_li, LB_ADDSTRING, 0, (LPARAM)item_text(i).c_str());
  if (!g_p.tracks[g_p.cur_track].items.empty()) SendMessageW(g_li, LB_SETCURSEL, 0, 0);
}
static void fill_tracks() {
  SendMessageW(g_lt, LB_RESETCONTENT, 0, 0);
  for (int i = 0; i < (int)g_p.tracks.size(); ++i) SendMessageW(g_lt, LB_ADDSTRING, 0, (LPARAM)track_text(i).c_str());
  SendMessageW(g_lt, LB_SETCURSEL, g_p.cur_track, 0);
}
static WNDPROC g_oldlb;
static LRESULT CALLBACK LbProc(HWND h, UINT m, WPARAM w, LPARAM l) {
  if (m == WM_KEYDOWN) {
    bool ctrl = GetKeyState(VK_CONTROL) & 0x8000;
    if (w == VK_RETURN && h == g_lt) { fill_items(); SetFocus(g_li); return 0; }
    if ((w == VK_ESCAPE || w == VK_BACK) && h == g_li) { SetFocus(g_lt); return 0; }
    if (ctrl && (w == VK_LEFT || w == VK_RIGHT)) {
      int n = (int)SendMessageW(g_li, LB_GETCOUNT, 0, 0); if (n <= 0) { MessageBeep(MB_OK); return 0; }
      int c = (int)SendMessageW(g_li, LB_GETCURSEL, 0, 0); if (c < 0) c = 0;
      int d = w == VK_RIGHT ? c + 1 : c - 1; if (d < 0 || d >= n) { MessageBeep(MB_OK); return 0; }
      SendMessageW(g_li, LB_SETCURSEL, d, 0); g_p.cur_item = d;
      if (h != g_li) SetFocus(g_li);
      return 0; }
  }
  if (m == WM_CHAR && (w == VK_RETURN || w == VK_ESCAPE || w == VK_BACK)) return 0;
  return CallWindowProcW(g_oldlb, h, m, w, l);
}
static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  switch (m) {
    case WM_SIZE: { int W_ = LOWORD(l), H_ = HIWORD(l), hh = (H_ - 60) / 2;
      MoveWindow(g_lbl1, 8, 4, W_ - 16, 20, TRUE); MoveWindow(g_lt, 8, 26, W_ - 16, hh, TRUE);
      MoveWindow(g_lbl2, 8, 30 + hh, W_ - 16, 20, TRUE); MoveWindow(g_li, 8, 52 + hh, W_ - 16, hh, TRUE); return 0; }
    case WM_SETFOCUS: SetFocus(g_lt); return 0;
    case WM_COMMAND:
      if (HIWORD(w) == LBN_SELCHANGE && (HWND)l == g_lt) { int s = (int)SendMessageW(g_lt, LB_GETCURSEL, 0, 0); if (s >= 0) { g_p.cur_track = s; fill_items(); } }
      return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
  }
  return DefWindowProc(h, m, w, l);
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, PWSTR, int show) {
  g_p.tracks = {{"Voz", false, false, {{"Intro", 0, 12.5, false}, {"Entrevista", 15, 125.5, false}}}, {"Música", true, false, {{"Cortinilla", 2, 8, false}}}};
  WNDCLASSW wc{}; wc.lpfnWndProc = Proc; wc.hInstance = hi; wc.lpszClassName = L"SreMain"; wc.hCursor = LoadCursor(0, IDC_ARROW); wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1); RegisterClassW(&wc);
  g_hwnd = CreateWindowExW(WS_EX_CONTROLPARENT, L"SreMain", L"Servicios Radio Editor", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, 800, 500, 0, 0, hi, 0);
  DWORD ls = WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT;
  g_lbl1 = CreateWindowW(L"STATIC", L"Pistas", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, g_hwnd, 0, hi, 0);
  g_lt = CreateWindowW(L"LISTBOX", L"Pistas", ls, 0, 0, 10, 10, g_hwnd, (HMENU)101, hi, 0);
  g_lbl2 = CreateWindowW(L"STATIC", L"Elementos de la pista", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, g_hwnd, 0, hi, 0);
  g_li = CreateWindowW(L"LISTBOX", L"Elementos", ls, 0, 0, 10, 10, g_hwnd, (HMENU)102, hi, 0);
  g_oldlb = (WNDPROC)SetWindowLongPtrW(g_lt, GWLP_WNDPROC, (LONG_PTR)LbProc); SetWindowLongPtrW(g_li, GWLP_WNDPROC, (LONG_PTR)LbProc);
  fill_tracks(); fill_items();
  ShowWindow(g_hwnd, show); SetFocus(g_lt);
  MSG m; while (GetMessage(&m, 0, 0, 0)) { if (!IsDialogMessageW(g_hwnd, &m)) { TranslateMessage(&m); DispatchMessage(&m); } }
  return 0;
}
