#pragma once
// Ask the game to repaint the whole in-mission 2D HUD on the next frame. Safe to call from the
// Present/flip path (only sets a flag); no-op outside a mission. See docs/hud_redraw_research.md.
void Hud_RequestFullRedraw();

// Take a pending full-repaint request and, if one was set, call the original HUD
// "redraw all" (CHudManager_InvalidateAll 0x00477fb0, thiscall ECX=hud). Exactly what the retired
// RE_WRAP at 0x004d0350 used to do at the mission-frame entry; the rebuilt
// Render_MasterFrameUpdate (renderqueue.cpp section 5) calls it at its entry now.
void Hud_ApplyPendingFullRedraw(void);
