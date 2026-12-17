// GLBThumbnail.dll - Explorer thumbnail provider for .glb files.
// Runs out-of-process in dllhost.exe (Windows default isolation), so a bad
// file can only kill the surrogate, never Explorer.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <thumbcache.h>

#include <algorithm>
#include <atomic>
#include <new>
#include <string>
#include <vector>

#include "model.h"
#include "thumb_render.h"

// {52637F6C-903F-425D-83E8-A478629A122F}
static const CLSID CLSID_GLBThumbnail = {
    0x52637f6c, 0x903f, 0x425d, {0x83, 0xe8, 0xa4, 0x78, 0x62, 0x9a, 0x12, 0x2f}};
static const wchar_t kClsidStr[] = L"{52637F6C-903F-425D-83E8-A478629A122F}";
static const wchar_t kThumbHandlerKey[] = L"{e357fccd-a995-4576-b01f-234630154e96}";
// mingw's uuid lib lacks IID_IThumbnailProvider; define it ourselves
// (same GUID as the ShellEx handler key above).
static const IID kIID_IThumbnailProvider = {
    0xe357fccd, 0xa995, 0x4576, {0xb0, 0x1f, 0x23, 0x46, 0x30, 0x15, 0x4e, 0x96}};

// Files above this are not rendered: Explorer falls back to the icon.
static const ULONGLONG kMaxFileBytes = 256ull * 1024 * 1024;

static HMODULE g_module = nullptr;
static std::atomic<long> g_refModule{0};

class ThumbProvider : public IInitializeWithStream, public IThumbnailProvider {
 public:
  ThumbProvider() { g_refModule++; }
  ~ThumbProvider() {
    if (stream_) stream_->Release();
    g_refModule--;
  }

  // IUnknown
  IFACEMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
    if (!ppv) return E_POINTER;
    *ppv = nullptr;
    if (riid == IID_IUnknown || riid == IID_IInitializeWithStream)
      *ppv = static_cast<IInitializeWithStream*>(this);
    else if (riid == kIID_IThumbnailProvider)
      *ppv = static_cast<IThumbnailProvider*>(this);
    else
      return E_NOINTERFACE;
    AddRef();
    return S_OK;
  }
  IFACEMETHODIMP_(ULONG) AddRef() override { return ++ref_; }
  IFACEMETHODIMP_(ULONG) Release() override {
    long r = --ref_;
    if (r == 0) delete this;
    return r;
  }

  // IInitializeWithStream
  IFACEMETHODIMP Initialize(IStream* stream, DWORD) override {
    if (!stream) return E_INVALIDARG;
    if (stream_) return HRESULT_FROM_WIN32(ERROR_ALREADY_INITIALIZED);
    stream_ = stream;
    stream_->AddRef();
    return S_OK;
  }

  // IThumbnailProvider
  IFACEMETHODIMP GetThumbnail(UINT cx, HBITMAP* phbmp, WTS_ALPHATYPE* alpha) override {
    if (!phbmp || !alpha) return E_POINTER;
    *phbmp = nullptr;
    *alpha = WTSAT_UNKNOWN;
    if (!stream_) return E_UNEXPECTED;
    try {
      std::vector<unsigned char> data;
      HRESULT hr = ReadAll(data);
      if (FAILED(hr)) return hr;

      glbv::LoadOptions lo;
      lo.decodeImages = true;
      glbv::LoadResult r = glbv::LoadModelFromMemory(data.data(), data.size(), lo);
      data.clear();
      data.shrink_to_fit();
      if (!r.ok) return E_FAIL;

      glbv::ThumbOptions to;
      to.size = (int)(cx < 16 ? 16 : (cx > 1024 ? 1024 : cx));
      to.supersample = to.size > 512 ? 1 : 2;
      std::vector<uint32_t> px;
      if (!glbv::RenderThumbnail(r.model, to, px)) return E_FAIL;

      BITMAPINFO bmi = {};
      bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
      bmi.bmiHeader.biWidth = to.size;
      bmi.bmiHeader.biHeight = -to.size;  // top-down
      bmi.bmiHeader.biPlanes = 1;
      bmi.bmiHeader.biBitCount = 32;
      bmi.bmiHeader.biCompression = BI_RGB;
      void* bits = nullptr;
      HBITMAP bmp = CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
      if (!bmp || !bits) return E_OUTOFMEMORY;
      // BGRA in memory == 0xAARRGGBB little-endian: copy as is.
      memcpy(bits, px.data(), px.size() * sizeof(uint32_t));
      *phbmp = bmp;
      *alpha = WTSAT_ARGB;
      return S_OK;
    } catch (const std::bad_alloc&) {
      return E_OUTOFMEMORY;
    } catch (...) {
      return E_FAIL;
    }
  }

 private:
  HRESULT ReadAll(std::vector<unsigned char>& out) {
    STATSTG st = {};
    HRESULT hr = stream_->Stat(&st, STATFLAG_NONAME);
    if (FAILED(hr)) return hr;
    if (st.cbSize.QuadPart == 0 || st.cbSize.QuadPart > kMaxFileBytes) return E_FAIL;
    out.resize((size_t)st.cbSize.QuadPart);
    LARGE_INTEGER zero = {};
    stream_->Seek(zero, STREAM_SEEK_SET, nullptr);
    size_t got = 0;
    while (got < out.size()) {
      ULONG chunk = (ULONG)std::min<size_t>(out.size() - got, 16u * 1024 * 1024);
      ULONG n = 0;
      hr = stream_->Read(out.data() + got, chunk, &n);
      if (FAILED(hr)) return hr;
      if (n == 0) break;
      got += n;
    }
    if (got != out.size()) return E_FAIL;
    return S_OK;
  }

  std::atomic<long> ref_{1};
  IStream* stream_ = nullptr;
};

class ClassFactory : public IClassFactory {
 public:
  IFACEMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
    if (!ppv) return E_POINTER;
    if (riid == IID_IUnknown || riid == IID_IClassFactory) {
      *ppv = static_cast<IClassFactory*>(this);
      AddRef();
      return S_OK;
    }
    *ppv = nullptr;
    return E_NOINTERFACE;
  }
  IFACEMETHODIMP_(ULONG) AddRef() override { g_refModule++; return 2; }
  IFACEMETHODIMP_(ULONG) Release() override { g_refModule--; return 1; }
  IFACEMETHODIMP CreateInstance(IUnknown* outer, REFIID riid, void** ppv) override {
    if (!ppv) return E_POINTER;
    *ppv = nullptr;
    if (outer) return CLASS_E_NOAGGREGATION;
    ThumbProvider* p = new (std::nothrow) ThumbProvider();
    if (!p) return E_OUTOFMEMORY;
    HRESULT hr = p->QueryInterface(riid, ppv);
    p->Release();
    return hr;
  }
  IFACEMETHODIMP LockServer(BOOL lock) override {
    if (lock) g_refModule++; else g_refModule--;
    return S_OK;
  }
};
static ClassFactory g_factory;

// ---------- registration (per-user, HKCU: no admin needed) ----------
static HRESULT SetKey(const std::wstring& sub, const wchar_t* name, const std::wstring& val) {
  HKEY k;
  LONG e = RegCreateKeyExW(HKEY_CURRENT_USER, sub.c_str(), 0, nullptr, 0,
                           KEY_SET_VALUE, nullptr, &k, nullptr);
  if (e != ERROR_SUCCESS) return HRESULT_FROM_WIN32(e);
  e = RegSetValueExW(k, name, 0, REG_SZ, (const BYTE*)val.c_str(),
                     (DWORD)((val.size() + 1) * sizeof(wchar_t)));
  RegCloseKey(k);
  return HRESULT_FROM_WIN32(e);
}

static const wchar_t* kHandlerParents[] = {
    L"Software\\Classes\\.glb\\ShellEx\\",
    L"Software\\Classes\\SystemFileAssociations\\.glb\\ShellEx\\",
};

extern "C" {

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID) {
  if (reason == DLL_PROCESS_ATTACH) {
    g_module = inst;
    DisableThreadLibraryCalls(inst);
  }
  return TRUE;
}

STDAPI DllGetClassObject(REFCLSID clsid, REFIID riid, void** ppv) {
  if (!ppv) return E_POINTER;
  *ppv = nullptr;
  if (clsid != CLSID_GLBThumbnail) return CLASS_E_CLASSNOTAVAILABLE;
  return g_factory.QueryInterface(riid, ppv);
}

STDAPI DllCanUnloadNow() { return g_refModule == 0 ? S_OK : S_FALSE; }

STDAPI DllRegisterServer() {
  wchar_t path[MAX_PATH];
  DWORD n = GetModuleFileNameW(g_module, path, MAX_PATH);
  if (n == 0 || n >= MAX_PATH) return HRESULT_FROM_WIN32(GetLastError());
  std::wstring clsidKey = std::wstring(L"Software\\Classes\\CLSID\\") + kClsidStr;
  HRESULT hr = SetKey(clsidKey, nullptr, L"GLBViewer Thumbnail Provider");
  if (SUCCEEDED(hr)) hr = SetKey(clsidKey + L"\\InprocServer32", nullptr, path);
  if (SUCCEEDED(hr)) hr = SetKey(clsidKey + L"\\InprocServer32", L"ThreadingModel", L"Apartment");
  for (const wchar_t* parent : kHandlerParents)
    if (SUCCEEDED(hr)) hr = SetKey(std::wstring(parent) + kThumbHandlerKey, nullptr, kClsidStr);
  if (SUCCEEDED(hr)) SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
  return hr;
}

STDAPI DllUnregisterServer() {
  for (const wchar_t* parent : kHandlerParents) {
    std::wstring key = std::wstring(parent) + kThumbHandlerKey;
    // Only remove the handler entry if it still points at us.
    wchar_t cur[64] = {};
    DWORD sz = sizeof(cur);
    if (RegGetValueW(HKEY_CURRENT_USER, key.c_str(), nullptr, RRF_RT_REG_SZ,
                     nullptr, cur, &sz) == ERROR_SUCCESS &&
        _wcsicmp(cur, kClsidStr) == 0)
      RegDeleteTreeW(HKEY_CURRENT_USER, key.c_str());
  }
  RegDeleteTreeW(HKEY_CURRENT_USER,
                 (std::wstring(L"Software\\Classes\\CLSID\\") + kClsidStr).c_str());
  SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
  return S_OK;
}

}  // extern "C"
