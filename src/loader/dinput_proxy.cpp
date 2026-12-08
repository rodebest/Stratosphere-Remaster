// Loader: this DLL is named dinput.dll and sits next to strat.exe. Windows loads it instead of
// the system DirectInput when the game starts; we forward the real DirectInput API and, before
// the game's own code runs, install all rebuilt functions into the process.
#include "../core/re.h"
#include "../debug/headless_sim.h"

static HMODULE g_real = 0;

static FARPROC real(const char *name)
{
    if (!g_real) {
        char path[MAX_PATH];
        GetSystemDirectoryA(path, MAX_PATH); // SysWOW64 for this 32-bit process
        lstrcatA(path, "\\dinput.dll");
        g_real = LoadLibraryA(path);
        if (!g_real)
            re_log("FATAL: cannot load system dinput.dll (%lu)", GetLastError());
    }
    return g_real ? GetProcAddress(g_real, name) : 0;
}

// When the system dinput.dll (or the export) cannot be found, the exports fail with
// an error HRESULT instead of calling a null pointer (review 2.10): DIERR_GENERIC
// (= E_FAIL) for the create functions, CLASS_E_CLASSNOTAVAILABLE for
// DllGetClassObject, and the out pointer is cleared as COM expects.
static const HRESULT kDiErrGeneric = E_FAIL; // DIERR_GENERIC in dinput.h

static FARPROC real_or_log(const char *name)
{
    FARPROC f = real(name);
    if (!f)
        re_log("dinput proxy: %s not available, returning an error", name);
    return f;
}

extern "C" {
__declspec(dllexport) HRESULT WINAPI DirectInputCreateA(HINSTANCE a, DWORD b, void **c, void *d)
{
    if (HeadlessSim_IsEnabled())
        return HeadlessSim_DirectInputCreateA(a, b, c, (LPUNKNOWN)d);
    typedef HRESULT(WINAPI * fn_t)(HINSTANCE, DWORD, void **, void *);
    fn_t f = (fn_t)real_or_log("DirectInputCreateA");
    if (!f) {
        if (c)
            *c = 0;
        return kDiErrGeneric;
    }
    return f(a, b, c, d);
}
__declspec(dllexport) HRESULT WINAPI DirectInputCreateW(HINSTANCE a, DWORD b, void **c, void *d)
{
    typedef HRESULT(WINAPI * fn_t)(HINSTANCE, DWORD, void **, void *);
    fn_t f = (fn_t)real_or_log("DirectInputCreateW");
    if (!f) {
        if (c)
            *c = 0;
        return kDiErrGeneric;
    }
    return f(a, b, c, d);
}
__declspec(dllexport) HRESULT WINAPI DirectInputCreateEx(HINSTANCE a, DWORD b, const GUID *r, void **c, void *d)
{
    typedef HRESULT(WINAPI * fn_t)(HINSTANCE, DWORD, const GUID *, void **, void *);
    fn_t f = (fn_t)real_or_log("DirectInputCreateEx");
    if (!f) {
        if (c)
            *c = 0;
        return kDiErrGeneric;
    }
    return f(a, b, r, c, d);
}
__declspec(dllexport) HRESULT WINAPI DllCanUnloadNow(void)
{
    return S_FALSE;
}
__declspec(dllexport) HRESULT WINAPI DllGetClassObject(REFCLSID a, REFIID b, LPVOID *c)
{
    typedef HRESULT(WINAPI * fn_t)(REFCLSID, REFIID, LPVOID *);
    fn_t f = (fn_t)real_or_log("DllGetClassObject");
    if (!f) {
        if (c)
            *c = 0;
        return CLASS_E_CLASSNOTAVAILABLE;
    }
    return f(a, b, c);
}
}

void re_startup(void);  // in core/startup.cpp
void re_shutdown(void); // in core/startup.cpp: removes the run marker on a clean exit

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(inst);
        crt_compat_set_lib_live(1); // M124i: the original SmartHeap/CRT image is live
                                    // here; every compat bridge forwards to it.
        re_log_init(); // the log lock, before the first re_log (review 4.3)
        re_startup();
    } else if (reason == DLL_PROCESS_DETACH) {
        re_shutdown();
    }
    return TRUE;
}
