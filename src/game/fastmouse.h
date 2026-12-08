// The mouse records of the FastMouse / FastKey input code (0x004e0c90.., 0x004e12d0..).
// One definition for fastmouse.cpp, fastkey.cpp and the self-test (code review 4.1,
// work log 11.53); before, each file had its own copy in an anonymous namespace and
// fastkey.cpp spelled ClickSet as nine words.
#pragma once
#include <stddef.h>
#include <stdint.h>

// The types stay in an unnamed namespace, as they were in each .cpp: a function that
// takes one of them keeps internal linkage, and GCC compiles such functions otherwise
// (moving the types to file scope changed .text and .data of the DLL; with the unnamed
// namespace dll_hash.py --compare says "identical"). Each file that includes this gets
// its own copy of the type from this ONE text; do not pass them between files.
namespace {

#pragma pack(push, 1)
struct MouseRec {   // 6 bytes
    uint8_t type;   // 1 = down, 2 = up, 4 = double-click (in "last event" records)
    uint8_t mods;   // modifier/button byte (0x5ee771 for the live record)
    int16_t x, y;
};
struct MouseClick { // 6 bytes inside the per-button accumulators
    uint16_t mods;  // 0 = no event this frame
    int16_t x, y;
};
// Per-button click accumulator (and, identically laid out, its per-frame snapshot): 18 bytes.
struct ClickSet {
    MouseClick press, release, dbl;
};
#pragma pack(pop)
static_assert(sizeof(MouseRec) == 6 && sizeof(MouseClick) == 6, "layout");
static_assert(sizeof(ClickSet) == 18 && offsetof(ClickSet, release) == 6 && offsetof(ClickSet, dbl) == 12, "layout");
static_assert(offsetof(MouseRec, x) == 2 && offsetof(MouseRec, y) == 4, "layout");

} // namespace
