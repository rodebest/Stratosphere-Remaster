#pragma once

#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

// Installs the headless null-backend mission simulation harness if the
// STRAT_RE_HEADLESS_SIM environment variable is set to a positive tick count.
// Safe to call in both proxy (dinput.dll) and standalone (strat_re.exe) startup;
// complete no-op when STRAT_RE_HEADLESS_SIM is unset or <= 0.
void HeadlessSim_InitIfEnabled(void);

// Returns non-zero when STRAT_RE_HEADLESS_SIM is active.
int HeadlessSim_IsEnabled(void);

// Returns the current frame index in headless frame mode (0 before launch / non-frame).
int HeadlessSim_GetFrameCount(void);

// Deferred snaprec arming hook called at each headless frame.
void Snaprec_OnFrame(int frame);

// Null-backend DirectInputCreateA entry point used by dinput_proxy.cpp when
// headless mode is active so real C:\Windows\System32\dinput.dll is not needed.
HRESULT WINAPI HeadlessSim_DirectInputCreateA(
    HINSTANCE hinst, DWORD dwVersion, void **ppDI, LPUNKNOWN punkOuter);

#ifdef __cplusplus
}
#endif
