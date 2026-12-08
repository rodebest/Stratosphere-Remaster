// Differential self-tests for the resolution/HUD-layout code
// (src/game/resolution.cpp). See src/core/selftest.h.
#include "../core/selftest.h"

typedef void (__attribute__((fastcall)) *LayoutSelect_t)(int width);
// 0x00477b80: __fastcall with ECX = width, plain RET (no stack args). For width
// 0x140/0x280/0x320/0x400 it stores the four layout-table pointers into the
// globals 0x005b6e10 / 0x005b1a8c / 0x005b1a5c / 0x005b1a50 (0x00477b96-0x00477c49);
// any other width writes nothing. No return value is used (XOR/SET never touches
// EAX before RET). The whole .data/.bss is compared by the runner, so the four
// globals need no st.ret.
RE_SELFTEST(0x00477b80, "Res_LayoutSelect", 200)
{
    // M145-26: the old generator 0x140*(pick+1) produced {320,640,960,1280}: the
    // 0x320 (800) and 0x400 (1024) arms at 0x00477c21/0x00477bf8 were never entered.
    // Use the four stock widths, near-miss neighbours, and a random miss.
    static const int kW[8] = {0x140, 0x280, 0x320, 0x400,
                              0x13f, 0x141, 0x27f, 0x281};
    uint32_t pick = st.range(0, 9);
    int width;
    if (pick < 8)
        width = kW[pick];
    else if (pick == 8)
        width = (int)st.rand();                 // miss path (usually)
    else
        width = 0;                              // width 0 (menus force 640? still a miss)
    st.call<LayoutSelect_t>(width);
}
