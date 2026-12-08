// Music Stream Loop / EOF Fix - MOVED, this file is intentionally empty of hooks.
//
// Until Milestone I6 this file RE_WRAPed 0x0051f6f0 (Sound_FillStream) and applied
// the fix around the original body (wrap write_offset >= buffer_size pre/post call,
// mirror the reset block at 0x0051fa97, and convert a lost-buffer -1 return into
// Restore()+Play(DSBPLAY_LOOPING)+0).
//
// I6 rebuilt 0x0051f6f0 as SoundStreamRefill in msound.cpp (RE_REPLACE_SIG), and the
// fix logic now lives INSIDE that function, behind Config_Bool("misc",
// "musicstreamfix", 1) -> g_musicStreamFix (msound.cpp, initialised lazily by
// Msound_StreamFixInit). Default 1 since 140-ini; 0 or strict-1998 = this hook's old
// (= 1998) behaviour.
//
// The R8 handoff log strings ("Sound_FillStream: pre-call write_offset wrapped...",
// "...post-call...", "...DirectSound buffer lost (status=0x%lx), Restore() -> ...")
// are preserved verbatim at msound.cpp:773/900/914 - do not duplicate them here.
//
// Root-cause notes (suspected path, never confirmed at runtime) are in
// RE_NOTES.md / docs/handoff; the asm evidence (0x0051f9df clears [0x005eff70],
// 0x0051fa8f skips the reset block, 0x0051fba0 destroys the stream on ret==-1)
// is re-confirmed in msound.cpp's SoundStreamRefill/SoundStreamPump comments.
