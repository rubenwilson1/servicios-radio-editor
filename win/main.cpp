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

static void notify_focus() {
  if (!UiaClientsAreListening()) return;
  IRawElementProviderSimple* n = new Node(g_p.cur_track, g_p.cur_item);
  UiaRaiseAutomationEvent(n, UIA_AutomationFocusChangedEventId); n->Release();
}

static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  switch (m) {
    case WM_GETOBJECT:
      if ((LONG)l == UiaRootObjectId) { Node* r = new Node(-1, -1); LRESULT res = UiaReturnRawElementProvider(h, w, l, r); r->Release(); return res; }
      break;
    case WM_GETDLGCODE: return DLGC_WANTARROWS | DLGC_WANTCHARS;
    case WM_SETFOCUS: notify_focus(); return 0;
    case WM_KEYDOWN: {
      bool ch = false;
      if (w == VK_DOWN) ch = nav_next_track(g_p); else if (w == VK_UP) ch = nav_prev_track(g_p);
      else if (w == VK_RIGHT) ch = nav_next_item(g_p); else if (w == VK_LEFT) ch = nav_prev_item(g_p);
      if (ch) { InvalidateRect(h, 0, TRUE); notify_focus(); }
      return 0; }
    case WM_PAINT: {
      PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT cr; GetClientRect(h, &cr);
      AccNode tree = build_tree(g_p, g_v, cr.right);
      for (auto& t : tree.children) {
        RECT tr{t.rect.x, t.rect.y, t.rect.x + t.rect.w, t.rect.y + t.rect.h};
        FrameRect(dc, &tr, (HBRUSH)GetStockObject(t.focused ? BLACK_BRUSH : GRAY_BRUSH));
        for (auto& it : t.children) {
          RECT r{it.rect.x, it.rect.y, it.rect.x + it.rect.w, it.rect.y + it.rect.h};
          FillRect(dc, &r, (HBRUSH)GetStockObject(it.focused ? DKGRAY_BRUSH : LTGRAY_BRUSH));
          std::wstring nm = W(it.name); DrawTextW(dc, nm.c_str(), -1, &r, DT_SINGLELINE | DT_VCENTER);
        }
      }
      EndPaint(h, &ps); return 0; }
    case WM_DESTROY: PostQuitMessage(0); return 0;
  }
  return DefWindowProc(h, m, w, l);
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, PWSTR, int show) {
  g_p.tracks = {{"Voz", false, false, {{"Intro", 0, 12.5, false}, {"Entrevista", 15, 125.5, false}}}, {"Música", true, false, {{"Cortinilla", 2, 8, false}}}};
  WNDCLASSW wc{}; wc.lpfnWndProc = Proc; wc.hInstance = hi; wc.lpszClassName = L"TkTimeline"; wc.hCursor = LoadCursor(0, IDC_ARROW); RegisterClassW(&wc);
  g_hwnd = CreateWindowW(L"TkTimeline", L"Servicios Radio Editor", WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, 900, 300, 0, 0, hi, 0);
  SetFocus(g_hwnd); ShowWindow(g_hwnd, show);
  MSG m; while (GetMessage(&m, 0, 0, 0)) { TranslateMessage(&m); DispatchMessage(&m); }
  return 0;
}
