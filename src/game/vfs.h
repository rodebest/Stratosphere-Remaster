// Stratosphere rebuild - Milestone I2: the shared VFS (file/archive) structs.
//
// One canonical definition per class, merged from the local copies in the rebuild
// replies M025, M030, M031, M039, M042, M043, M044, M050, M056, M057, M060, M105c,
// M105d, M105e (CVirtualFile also appears in M037, M038, M041, M055, M058,
// M062, M065, M107, M111, M116). All copies agreed on the LAYOUTS; only member and
// vtable names differed (e.g. M031 called CVirtualFile "CFileBase"), so the names
// below are canonical - replies whose code used other names get their references
// renamed during the merge step (tools/scripts/apply_merge.py), not by aliases here.
//
// The concrete vftables were decoded from original/strat.exe .rdata (0x0053d4d8 ..
// 0x0053d664) and cross-checked against the `MOV [reg],0x53d5xx` store sites in
// decomp/strat_all.asm; slot OFFSETS (isOpen 0x04, Tell 0x0c, Seek 0x10, Read 0x20,
// writeString 0x24, Write 0x2c) match the call sites in VFS_Open/Close/NotifyRead
// (src/game/vfs.cpp), M025/M039/M056/M105e reply code and their static_asserts.
//
// Verification labels per struct below follow the repo convention: "asm-checked"
// = a field/slot seen written or read in decomp/strat_all.asm (or the live Ghidra
// decompiler of the same binary) in the session that stamped the label.
#pragma once
// The RE structs here are polymorphic; static_assert(offsetof(...)) on them is
// the point, and GCC warns about it in every TU.  Silence just that warning.
#pragma GCC diagnostic ignored "-Winvalid-offsetof"
#include <stdint.h>
#include <stddef.h>
#include "../core/re.h"
#include "../data/globals.h"   // the original globals these structs point at (D2)

#pragma pack(push, 1)

// ============================================================================
// CVirtualFile - abstract file stream base, 0x18 bytes. Every object opened
// through the CFileManager is a CVirtualFile subclass (CDiskFile on disk,
// CMemMappedFile for memory-mapped reads, CArchiveFile for .ZPR entries).
//
// asm-checked (this session): the vftable stores at 0x004dbad6, 0x004dbef1,
// 0x004dc1c2, 0x004dc3d8, 0x004dc5ab, 0x004ddbde, 0x004ddcab and the base-field
// stores of CArchiveFile_Construct (0x004dc3c0): +0x04 filename strdup, +0x08
// mode strdup (strcmp'd against the literal at 0x00567cb0 at 0x004dc475), +0x0c
// second strdup of the mode, +0x10 source-file strdup and +0x14 source-line from
// the 3rd/4th stack args of VFS_Open (call sites pass e.g. "pedit.cpp", 0x10b9).
// Reply naming variants: M031 "CFileBase" (filename/mode/sub_mode/source_file/
// source_line - kept), M030 "m_pNameStr/m_pModeStr/m_pBuffer" (+0x10 name was
// wrong; +0x10 is the source-file string), M025/M105c/d/e/M056 header-only
// {vtable} uses.
struct CVirtualFile;

// The file-stream vtable, 13 slots on the abstract base (0x0053d508) and 14 on
// the three concrete classes. Pure slots in the base are 0x00528770 (_purecall).
// The THREE concrete vftables (all 14 slots, from original/strat.exe):
//   0x0053d5c0 CDiskFile:        4dbed0 4dbf40 530b70 4dbf50 4dbfc0 4dbf70 4dbb80
//                                4dbb20 4dc000 4dbe00 4dbb50 4dc060 4dc320 530b70
//   0x0053d5f8 CMemMappedFile:   4dc180 4dc210 530b70 4dc220 4dc230 4dbf70 4dbb80
//                                4dc2f0 4dc280 4dbbe0 4dbb50 4dc060 4dc320 530b70
//   0x0053d630 CArchiveFile:     4dc570 4dc500 4dc520 4dc530 4dc600 4dc540 4dbb80
//                                4dbb20 4dc660 4dc560 4dc560 4dc550 4dc730 4dc520
//   0x0053d508 abstract base:    4dbad0 pure pure pure pure pure 4dbb80 4dbb20
//                                pure 4dbbe0 4dbb50 pure pure  (13 slots)
// (0x00530b70 is a shared 3-byte stub, not a class method; duplicate entries are
// COMDAT-folded identical functions.)
struct CVirtualFileVtbl {
    void    *slot_00;        // +0x00 scalar deleting dtor (CDiskFile 0x004dbed0,
                             //       CMemMappedFile 0x004dc180, CArchiveFile 0x004dc570)
    int32_t (__attribute__((thiscall)) *isOpen)(CVirtualFile *self); // +0x04
                             // asm-checked: CDiskFile 0x004dbf40 returns (this[0x18]!=0),
                             // CMemMappedFile 0x004dc210 returns (this[0x28]!=0)
    void    *slot_08;        // +0x08 (0x00530b70 stub; CArchiveFile 0x004dc520)
    int32_t (__attribute__((thiscall)) *Tell)(CVirtualFile *self); // +0x0c
                             // (CDiskFile 0x004dbf50, CMemMappedFile 0x004dc220,
                             //  CArchiveFile 0x004dc530; M025 naming. asm-checked:
                             //  CMemMappedFile Tell = MOV EAX,[ECX+0x30]; RET)
    int32_t (__attribute__((thiscall)) *Seek)(CVirtualFile *self, int32_t offset,
                                             int32_t origin);      // +0x10, RET 0x8
                             // (CDiskFile 0x004dbfc0, CMemMappedFile 0x004dc230,
                             //  CArchiveFile 0x004dc600. asm-checked 0x004dc230:
                             //  clears eof +0x1c, sets the position +0x30 for
                             //  origin 0 SET / 1 CUR / 2 END(+0x2c), returns 0)
    void    *slot_14;        // +0x14 (0x004dbf70 in CDiskFile/CMemMappedFile; pure in base)
    void    *slot_18;        // +0x18 (0x004dbb80, concrete in the base too)
    void    *slot_1c;        // +0x1c GetChar (0x004dbb20; CMemMappedFile 0x004dc2f0:
                             //       byte at mapView[+0x30], +0x30++, sets +0x1c = 1
                             //       and returns -1 at +0x2c end - asm-checked)
    int32_t (__attribute__((thiscall)) *Read)(CVirtualFile *self, void *buf,
                                              int32_t elemSize,
                                              int32_t count);      // +0x20, RET 0xc
                             // asm-checked: CDiskFile::Read 0x004dc000 (EOF store at
                             // 0x004dc041), CMemMappedFile 0x004dc280, CArchiveFile
                             // 0x004dc660; PURE in the abstract base
    void    *writeString;    // +0x24 virtual "write string" slot: base impl
                             // 0x004dbbe0 (digest: CVirtualFile::WriteString, RET 0x4),
                             // CDiskFile overrides with 0x004dbe00, CArchiveFile 0x004dc560
    void    *slot_28;        // +0x28 (0x004dbb50 in base/CDiskFile/CMemMappedFile)
    int32_t (__attribute__((thiscall)) *Write)(CVirtualFile *self, const void *buf,
                                               int32_t elemSize,
                                               int32_t count);     // +0x2c, RET 0xc
                             // (CDiskFile/CMemMappedFile 0x004dc060, CArchiveFile
                             //  0x004dc550; pure in base; call shape confirmed by
                             //  CSaveGameManager_WriteHeaderChunk via M056 reply)
    void    *isEOF;          // +0x30 (CDiskFile AND CMemMappedFile share 0x004dc320:
                             //       MOV EAX,[ECX+0x1c]; RET - asm-checked, returns
                             //       the eof flag; CArchiveFile 0x004dc730; pure in
                             //       the 13-slot abstract table)
    void    *slot_34;        // +0x34 (0x00530b70; CArchiveFile 0x004dc520) - only in
                             // the three concrete tables, base table ends at +0x30
};
static_assert(offsetof(CVirtualFileVtbl, isOpen) == 0x04, "CVirtualFileVtbl::isOpen");
static_assert(offsetof(CVirtualFileVtbl, Tell) == 0x0c, "CVirtualFileVtbl::Tell");
static_assert(offsetof(CVirtualFileVtbl, Seek) == 0x10, "CVirtualFileVtbl::Seek");
static_assert(offsetof(CVirtualFileVtbl, Read) == 0x20, "CVirtualFileVtbl::Read");
static_assert(offsetof(CVirtualFileVtbl, writeString) == 0x24, "CVirtualFileVtbl::writeString");
static_assert(offsetof(CVirtualFileVtbl, Write) == 0x2c, "CVirtualFileVtbl::Write");

struct CVirtualFile {
    CVirtualFileVtbl *vtable; // +0x00
    char  *filename;          // +0x04
    char  *mode;              // +0x08
    char  *subMode;           // +0x0c (M031 name; ctor stores a second strdup'd copy of
                              //        the mode - semantics of the split not proven; the
                              //        concrete dtors 0x004dbed0/0x004dc180 free the
                              //        +0x04/+0x08/+0x10 strings via 0x00523220 but
                              //        NEVER +0x0c - asm-checked this session)
    char  *sourceFile;        // +0x10 (debug origin: which .cpp opened the file)
    int32_t sourceLine;       // +0x14
};
static_assert(sizeof(CVirtualFile) == 0x18, "CVirtualFile size must be 0x18");

// ============================================================================
// CDiskFile - loose file on disk via a Win32 handle, 0x24 bytes.
// vftable 0x0053d5c0. asm-checked (this session): +0x18 read by isOpen 0x004dbf40;
// dtor 0x004dbed0 (Ghidra-named CloseHandle via IAT [0x00600584]) closes +0x18 and
// zeroes it, frees the +0x04/+0x08/+0x10 strings via 0x00523220 but NOT +0x0c.
// +0x1c written by CDiskFile::Read at 0x004dc041 (`MOV dword ptr [EDI + 0x1c],0x1`
// only when 0 bytes were read - NOT on a short read, see digest M030); also cleared
// at CDiskFile_OpenWin32Handle 0x004dc0cb and by the CMemMappedFile methods at
// 0x004dc234/0x004dc2d0/0x004dc30b.
// CDiskFile_OpenWin32Handle 0x004dc0c0 (thiscall, RET 0xc; mode@[ESP+0x10],
// share-flag@[ESP+0x14] mapped to a CreateFile share mode, filename@[ESP+0x20]):
// _strchr (0x005291f0, Ghidra-named) on the mode - 'w'(0x77) -> access 0x40000000
// + creation 2, 'a'(0x61) -> access 0x40000000 + creation 4 AND +0x20 = 1
// (0x004dc100), '+'(0x2b) -> access 0xc0000000 + creation 3, else 0x80000000 +
// creation 3; 7-arg CreateFile-shaped call via IAT [0x00600590] (attrs 0x80);
// INVALID_HANDLE_VALUE mapped to 0 (0x004dc170). RETURNS the handle in EAX - the
// +0x18 store happens in the caller, not inside 0x004dc0c0.
// Reply naming: M030 m_hFile/m_bEof/m_bAppend; M031 hFile/unk_1c/unk_20.
struct CDiskFile : public CVirtualFile {
    void   *hFile;    // +0x18 Win32 HANDLE (NULL = closed; isOpen reads it)
    int32_t eof;      // +0x1c set to 1 by Read on a zero-byte read; cleared on open
    int32_t append;   // +0x20 append flag: 0 at open (0x004dc0d2), 1 iff mode has
                      //       'a' (0x004dc100); Write 0x004dc060 tests it at
                      //       0x004dc065 and calls Seek(this,0,2) via vtable+0x10
                      //       before the write (asm-checked this session)
};
static_assert(sizeof(CDiskFile) == 0x24, "CDiskFile size must be 0x24");
static_assert(offsetof(CDiskFile, hFile) == 0x18, "CDiskFile::hFile offset");
static_assert(offsetof(CDiskFile, eof) == 0x1c, "CDiskFile::eof offset");
static_assert(offsetof(CDiskFile, append) == 0x20, "CDiskFile::append offset");

// ============================================================================
// CMemMappedFile - file read through CreateFileMapping, 0x34 bytes.
// vftable 0x0053d5f8. Layout asm-checked in full THIS session (M031 reply layout
// confirmed): isOpen +0x28 (0x004dc210); CMemMappedFile_CreateMapping 0x004dc330
// (thiscall) zeroes +0x24/+0x28/+0x2c (0x004dc338/40/47), requires mode(+0x08) to
// contain 'r' and NOT '+' (_strchr 0x005291f0), SetFilePointer(+0x18,0,0,2) size
// -> +0x2c (0x004dc388, Ghidra-named import), vtable+0x10 Seek(this,0,0),
// CreateFileMappingA(+0x18,0,PAGE_READONLY,0,0,0) -> +0x24 (0x004dc3a2),
// MapViewOfFile(+0x24,FILE_MAP_READ,0,0,0) -> +0x28 (0x004dc3bb).
// Tell 0x004dc220 = [+0x30]; Seek 0x004dc230 clears eof +0x1c and sets +0x30
// (SET / CURRENT / END via +0x2c); Read 0x004dc280 copies min(n, +0x2c - +0x30)
// from +0x28+pos, advances +0x30, sets +0x1c = 1 on a zero-byte read (0x004dc2d0);
// GetChar 0x004dc2f0 (vtable +0x1c) = mapView[+0x30]++ with eof; isEOF 0x004dc320
// = +0x1c. Dtor 0x004dc180: UnmapViewOfFile(+0x28) via IAT [0x00600520],
// CloseHandle(+0x24) and CloseHandle(+0x18) via IAT [0x00600584], then base
// teardown (frees +0x04/+0x08/+0x10 strings, not +0x0c).
struct CMemMappedFile : public CDiskFile {
    void    *hMapping;  // +0x24 CreateFileMappingA handle
    void    *mapView;   // +0x28 MapViewOfFile base address
    uint32_t fileSize;  // +0x2c size from SetFilePointer(hFile,0,0,FILE_END)
    int32_t  position;  // +0x30 read cursor into mapView (Tell/Seek/Read/GetChar)
};
static_assert(sizeof(CMemMappedFile) == 0x34, "CMemMappedFile size must be 0x34");
static_assert(offsetof(CMemMappedFile, hMapping) == 0x24, "CMemMappedFile::hMapping offset");
static_assert(offsetof(CMemMappedFile, mapView) == 0x28, "CMemMappedFile::mapView offset");
static_assert(offsetof(CMemMappedFile, fileSize) == 0x2c, "CMemMappedFile::fileSize offset");
static_assert(offsetof(CMemMappedFile, position) == 0x30, "CMemMappedFile::position offset");

// ============================================================================
// CZprArchiveHeader - one mounted .ZPR archive file, 0x0c bytes, heap object
// (Mem_Alloc(0xc) at 0x004dde07/0x004ddebf/0x004ddefa/0x004ddf81 inside
// CFileManager_MountZprArchivesPass 0x004ddd90). asm-checked THIS session
// (2026-10-28, mount pass dump): +0x00 FILE* from the CRT fopen thunk
// (0x00529f40, mode literal 0x005414a4) at 0x004dde25; +0x04 int16 version and
// +0x06 int16 entry count via two 2-byte freads (0x004dde34/0x004dde47); +0x08
// data_start_ofs = ftell(stream) after the header read (0x004de10c
// `MOV [EDI + 0x8],EAX` after CALL 0x00529a10). Consumers verified the same
// session: CArchiveFile_FillBufferOrDecompress reads +0x00 (stream for
// fseek/fread) and +0x08 (seek base, 0x004dd687-0x004dd69e), and
// CFileManager_Destruct fclose's +0x00 then Mem_Free's the object
// (0x004dd986-0x004dd99b).
struct CZprArchiveHeader {
    void    *stream;          // +0x00 FILE*
    int16_t  version;         // +0x04
    int16_t  numEntries;      // +0x06 (2-byte fread at 0x004dde47)
    int32_t  data_start_ofs;  // +0x08 ftell() after the header read
};
static_assert(sizeof(CZprArchiveHeader) == 0x0c, "CZprArchiveHeader size must be 0x0c");
static_assert(offsetof(CZprArchiveHeader, stream) == 0x00, "CZprArchiveHeader::stream");
static_assert(offsetof(CZprArchiveHeader, numEntries) == 0x06, "CZprArchiveHeader::numEntries");
static_assert(offsetof(CZprArchiveHeader, data_start_ofs) == 0x08, "CZprArchiveHeader::data_start_ofs");

// ============================================================================
// CZprArchiveEntry - one file entry of a mounted .ZPR archive, 0x28 bytes.
// asm-checked (CArchiveFile_Construct 0x004dc3c0): +0x04 filename read at
// 0x004dc3cf, +0x10 method byte MOVSX'd at 0x004dc4ba (0/1/2), +0x1c used as the
// decompression buffer size at 0x004dc4c5, +0x20 ref_count INC'd at 0x004dc4ae,
// +0x24 rejected when 0x10 or 0x30 at 0x004dc48e/0x004dc493.
// +0x00 (archive), +0x14 (dataOffset) and +0x18 (compressedSize) additionally
// proven by CZprArchiveEntry_Construct 0x004dda80 (dumped this session: zeroes
// +0x00..+0x24 with +0x10 as a BYTE store) and by FillBufferOrDecompress'
// header/seek math (0x004dd736-0x004dd769). The mount pass also stores the
// strdup'd name at +0x04 (0x004de098/0x004de09b CALL 0x00536e60).
// 0x004dda80 "CZprArchiveEntry_Construct" is a pure zero-init (XOR EAX; nine
// dword stores, one byte store; RET, EAX=0) called from the CFileManager
// destructor loop at 0x004dd9e4.
// Reply naming: M031 names kept; M030 called the type "ZprArchiveEntry".
struct CZprArchiveEntry {
    CZprArchiveHeader *archive;   // +0x00 owning mounted-archive header
    char   *filename;         // +0x04
    int32_t  unk_08;          // +0x08
    int32_t  unk_0c;          // +0x0c
    int8_t   compressionType; // +0x10 "method" byte: MOVSX'd at 0x004dc4ba; value 1 makes
                              //        CArchiveFile use +0x1c as buffer size (0x004dc4c5).
                              //        (Digest: 0 = stored, 1/2 LZH variants - not checked
                              //        in asm this session. The 3 bytes at +0x11..0x13 are
                              //        never addressed, but M031 puts the next field at +0x14.)
    uint8_t  pad_11[3];       // +0x11..0x13
    int32_t  dataOffset;      // +0x14
    int32_t  compressedSize;  // +0x18
    int32_t  uncompressedSize;// +0x1c
    int32_t  refCount;        // +0x20 open-count (INC on CArchiveFile create)
    int32_t  shareFlags;      // +0x24 (0x10/0x30 = deny-open, rejected by CArchiveFile)
};
static_assert(sizeof(CZprArchiveEntry) == 0x28, "CZprArchiveEntry size must be 0x28");
static_assert(offsetof(CZprArchiveEntry, compressionType) == 0x10, "CZprArchiveEntry::compressionType");
static_assert(offsetof(CZprArchiveEntry, refCount) == 0x20, "CZprArchiveEntry::refCount");

// ============================================================================
// CZprDiskEntry - the on-disk .ZPR directory record, 0x95 bytes. asm-checked THIS
// session (I11 chunk 2): CFileManager_MountZprArchivesPass pass 3 freads exactly
// 0x95 bytes (PUSH 0x95 at 0x004de086) into a stack record at ESP+0x14 and maps
// name[0x00] (strdup -> entry+0x04, 0x004de094/0x004de09b), compressionType +0x80
// (BYTE -> entry+0x10, 0x004de0b1/0x004de0b8), unk_81 +0x81 (-> entry+0x0c,
// 0x004de0a7/0x004de0cc), compressedSize +0x85 (-> +0x18, 0x004de0cf/0x004de0de),
// uncompressedSize +0x89 (-> +0x1c, 0x004de0bb/0x004de0d6), unk_8d +0x8d (-> +0x08,
// 0x004de0a0/0x004de0c2) and dataOffset +0x91 (-> +0x14, 0x004de0c5/0x004de0db);
// entry refCount/shareFlags are forced 0 (0x004de0e1/0x004de0e4).
struct CZprDiskEntry {
    char     filename[0x80];        // +0x00
    uint8_t  compressionType;       // +0x80
    uint32_t unk_81;                // +0x81 -> entry.unk_0c (sort key)
    int32_t  compressedSize;        // +0x85
    int32_t  uncompressedSize;      // +0x89
    int32_t  unk_8d;                // +0x8d -> entry.unk_08 (secondary sort key)
    int32_t  dataOffset;            // +0x91
};
static_assert(offsetof(CZprDiskEntry, compressionType) == 0x80, "CZprDiskEntry::compressionType");
static_assert(offsetof(CZprDiskEntry, unk_81) == 0x81, "CZprDiskEntry::unk_81");
static_assert(offsetof(CZprDiskEntry, compressedSize) == 0x85, "CZprDiskEntry::compressedSize");
static_assert(offsetof(CZprDiskEntry, dataOffset) == 0x91, "CZprDiskEntry::dataOffset");
static_assert(sizeof(CZprDiskEntry) == 0x95, "CZprDiskEntry size must be 0x95");

// ============================================================================
// CZprMountSpec - one row of the .ZPR mount search table (the table itself is
// static .rdata at 0x00567b50, passed to CFileManager_MountZprArchivesPass as its
// 2nd thiscall arg). asm-checked THIS session: path +0x00 (NULL terminates the
// walk, 0x004dddc6; then read by access 0x00529190 / fopen 0x00529f40 / findfirst
// 0x00529bf0), type +0x04 (switched 0 = glob findfirst, 1 = direct access(4),
// 2 = direct else CD-ROM "%c:\setup\%s" fallback; other values do nothing), and
// the walk advances `ADD EDI,0x8` (0x004de011) - stride 0x08, no padding.
struct CZprMountSpec {
    const char *path; // +0x00
    int32_t     type; // +0x04
};
static_assert(offsetof(CZprMountSpec, path) == 0x00, "CZprMountSpec::path");
static_assert(offsetof(CZprMountSpec, type) == 0x04, "CZprMountSpec::type");
static_assert(sizeof(CZprMountSpec) == 0x08, "CZprMountSpec size must be 0x08");

// ============================================================================
// CArchiveFile - an entry of a mounted .ZPR as a CVirtualFile stream, 0x2c bytes.
// vftable 0x0053d630. asm-checked (ctor 0x004dc3c0): +0x18 = entry at 0x004dc4a7,
// +0x1c/+0x24 zeroed at 0x004dc455/0x004dc45b, +0x20 = new(+0x28) at 0x004dc4e2,
// +0x28 = entry->+0x1c or 0x2000 at 0x004dc4c5/0x004dc4cd; FillBufferOrDecompress
// 0x004dd660 called at 0x004dc4e7. M031 names kept (position/bufferPos semantics
// for +0x1c/+0x24 are the reply's reading, not proven here).
struct CArchiveFile : public CVirtualFile {
    CZprArchiveEntry *entry;      // +0x18
    int32_t  position;            // +0x1c
    void    *buffer;              // +0x20 decompressed/decompressed-window buffer
    int32_t  bufferPos;           // +0x24
    uint32_t bufferSize;          // +0x28 (0x2000 default)
};
static_assert(sizeof(CArchiveFile) == 0x2c, "CArchiveFile size must be 0x2c");
static_assert(offsetof(CArchiveFile, entry) == 0x18, "CArchiveFile::entry offset");

// ============================================================================
// Observer list used for the CFileManager.openFiles registry (owner milestone:
// M031 found it, M032 rebuilds its methods; also documented in digest M031/32).
// asm-checked: the hooks in src/game/vfs.cpp (VFS_Close 0x004dbd80, VFS_IterReset
// 0x004dea60, VFS_NodeInit 0x004dec60) use exactly these fields. Vftables decoded
// from .rdata with Ghidra read_memory THIS session (I11 chunk 2):
//   0x0053d540 plain CObserverList: +0x00 = 0x004de920 (default ctor), ALL other
//     slots purecall 0x00528770 - PushFront/PushBack exist only on the
//     specialised table 0x0053d4f0 (+0x04 = 0x004de340 PushFront, +0x0c =
//     0x004de430 PushBack; the Insert* iterator methods call those slots).
//   0x0053d558 unregistered iterator: +0x04 = 0x004de520 (plain dtor, the target
//     of CFileManager_Destruct's 0x004de520 calls), +0x08 = 0x004de590
//     RewindToHead, +0x10 = 0x004de6b0 RewindToTail, +0x14 = 0x004de6f0
//     InsertBeforeCurrent, +0x18 = 0x004de7c0 InsertAfterCurrent, rest purecall.
//   0x0053d580 registered iterator: same +0x14/+0x18 insert slots (their asm
//     dispatches self->vtable +0x04 / +0x10 to the rewind pair).
//   0x0053d5a8 M031's second iterator context: +0x00 = 0x004de590 RewindToHead,
//     +0x08 = 0x004de920, +0x0c = 0x004dbd70.
struct CObserverList;

struct CObserverListNode {
    void              *data; // +0x00 (VFS_Close compares it against *pp)
    CObserverListNode *prev; // +0x04
    CObserverListNode *next; // +0x08
};
static_assert(sizeof(CObserverListNode) == 0x0c, "CObserverListNode size");

struct CObserverListIterator;

struct CObserverChainNode {           // registered-iterator chain node (0x0c)
    CObserverChainNode   *prev;       // +0x00 (NULL for the fresh head push)
    CObserverListIterator *iterator;  // +0x04 (VFS_NodeInit arg a)
    CObserverChainNode   *next;       // +0x08 (old iterators_head; VFS_Close arg b)
};
static_assert(sizeof(CObserverChainNode) == 0x0c, "CObserverChainNode size");

struct CObserverList {
    void              *vtable;        // +0x00 (0x0053d540 plain / 0x0053d4f0 specialised)
    int32_t            unk_04;        // +0x04 nonzero iff iterators may register:
                                      //       CFileManager ctor sets [mgr+0x08] = 1
                                      //       (0x004db943..0x004db94d); VFS_Close gates
                                      //       registration on this field
    int32_t            count;         // +0x08 element count (VFS_IterReset: index = count-1)
    CObserverChainNode *iteratorsHead;// +0x0c registered-iterator chain (VFS_Close push/unlink)
    CObserverListNode  *head;         // +0x10 forward iteration start (VFS_IterReset mode 1)
    CObserverListNode  *tail;         // +0x14 backward iteration start (mode 0)
};
static_assert(sizeof(CObserverList) == 0x18, "CObserverList size must be 0x18");
static_assert(offsetof(CObserverList, count) == 0x08, "CObserverList::count offset");
static_assert(offsetof(CObserverList, head) == 0x10, "CObserverList::head offset");
static_assert(offsetof(CObserverList, tail) == 0x14, "CObserverList::tail offset");

struct CObserverListIterator {        // 0x20 = the 32-byte stack object of VFS_Close
    void             *vtable;         // +0x00 (0x0053d558 unregistered / 0x0053d580 registered)
    int32_t           isRegistered;   // +0x04
    CObserverList    *list;           // +0x08
    CObserverListNode *current;       // +0x0c (VFS_IterReset: head or tail)
    int32_t           index;          // +0x10 (-1 when empty)
    int32_t           atBol;          // +0x14
    int32_t           atEol;          // +0x18 (loop end flag in VFS_Close)
    int32_t           direction;      // +0x1c (mode: 1 forward, 0 backward)
};
static_assert(sizeof(CObserverListIterator) == 0x20, "CObserverListIterator size must be 0x20");

// ============================================================================
// CFileManager - the global file manager, 0x2c bytes, singleton at 0x005eaec0
// (g_pFileManager below). vftable 0x0053d4d8 (6 slots):
//   +0x00 0x004dba90 scalar deleting dtor  +0x04 0x004dc560 dtor/COMDAT-folded fn
//   +0x08 0x004dc540                      +0x0c 0x004db9d0 "FileExistsInArchives" (digest)
//   +0x10 0x004ddaa0 OpenFile5 (called by VFS_Open5 0x004dbd30, 5 stack args, RET 0x14)
//   +0x14 0x004dba70 OpenFile4 (called by VFS_Open  0x004dbcf0, 4 stack args, RET 0x10)
// asm-checked: ctor 0x004db930 (PUSH 0x2c, field stores 0x004db943..0x004db974,
// MountZpr 0x004ddd90 x5, global store at 0x004db9b7). openFiles.add =
// 0x0053d4f0 slot +0x0c = 0x004de430 (called by VFS_Open/VFS_Open5 after a
// successful open).
// Reply naming: M030 (m_pArchiveEntries/m_nArchiveEntryCount + opaque +0x04..+0x20)
// vs M031 (open_files/archives/num_archives/entries/num_entries - kept).
// (CZprArchiveHeader is defined above with CZprArchiveEntry.)

struct CFileManagerVtbl {
    void    *slot_00;      // +0x00 scalar deleting dtor (0x004dba90)
    void    *slot_04;      // +0x04 (0x004dc560)
    void    *slot_08;      // +0x08 (0x004dc540)
    void    *fileExists;   // +0x0c (0x004db9d0, digest name CFileManager_FileExistsInArchives)
    void    *openFile5;    // +0x10 (0x004ddaa0, digest name CFileManager_OpenFileInternal)
    void    *openFile4;    // +0x14 (0x004dba70)
};

struct CFileManager {
    CFileManagerVtbl *vtable;    // +0x00 (0x0053d4d8)
    CObserverList     openFiles; // +0x04 (0x18 bytes; vtable 0x0053d4f0)
    CZprArchiveHeader **archives; // +0x1c (M031; header type unresolved, kept forward)
    int32_t            numArchives; // +0x20
    CZprArchiveEntry  *entries;     // +0x24 (directory table, sorted/deduped at startup)
    int32_t            numEntries;  // +0x28
};
static_assert(sizeof(CFileManager) == 0x2c, "CFileManager size must be 0x2c");
static_assert(offsetof(CFileManager, openFiles) == 0x04, "CFileManager::openFiles offset");
static_assert(offsetof(CFileManager, archives) == 0x1c, "CFileManager::archives offset");
static_assert(offsetof(CFileManager, entries) == 0x24, "CFileManager::entries offset");

// The singleton created by 0x004db930 (MOV [0x005eaec0],ESI at 0x004db9b7).
// globals.h has the slot as `void *` (g_pFileManager_5eaec0); the typed view of the
// same address is spelled out here so `g_pFileManager->field` and assignments work.
#define g_pFileManager (*(CFileManager **)&g_pFileManager_5eaec0)

// ============================================================================
// CDaveChunkHeader - normalized in-memory DAVE (.DAV) chunk header, 0x56 bytes.
// asm-checked at CDaveArchive::UnpackChunkHeader 0x004fd580 (this session): it
// zero-fills exactly 0x56 bytes (15x STOSD + STOSW at 0x004fd590..0x004fd599),
// switches on chunk type 0..7 (jump table 0x004fd810) into the caller's raw
// header and writes: +0x00 type, +0x01 chunkType (arg in CL), +0x22 redirect
// (-1 default, or value for type 3), +0x26 width, +0x28 height, +0x2a/0x2c
// offsetX/offsetY (types 3/7), +0x2e flags (compression: 0 raw, 2 RLE, 3
// Skip-RLE, 4 LZSS - digest M043/M044), +0x2f bpp, +0x38 dataSize (= w*h for
// images), +0x3c (type 5), +0x40 (image cases), +0x46..+0x4e (type 6),
// +0x52/+0x54 (type 7); name copied for type 5. +0x42/+0x44/+0x50 are only
// ever seen zeroed. Reply naming: M044 kept (offsetX/offsetY/paletteChunkIdx);
// M043 had the same layout with unk_ names.
struct CDaveChunkHeader {
    uint8_t  type;            // +0x00 record kind (switch input to UnpackChunkHeader)
    uint8_t  chunkType;       // +0x01 DAVE chunk kind 1..7
    char     name[0x20];      // +0x02..+0x21
    int32_t  redirectIndex;   // +0x22 -1, or index of the chunk to redirect to
    int16_t  width;           // +0x26
    int16_t  height;          // +0x28
    int16_t  offsetX;         // +0x2a
    int16_t  offsetY;         // +0x2c
    uint8_t  flags;           // +0x2e compression mode (0 raw, 2 RLE, 3 Skip-RLE, 4 LZSS)
    uint8_t  bpp;             // +0x2f bits per pixel (8, 16, 24)
    uint8_t  pad_30[8];       // +0x30..+0x37
    uint32_t dataSize;        // +0x38 payload size in bytes (w*h for images)
    uint32_t unk_3c;          // +0x3c (type 5 only)
    int16_t  paletteChunkIdx; // +0x40 (M044 name; not proven in asm)
    int16_t  unk_42;          // +0x42
    int16_t  unk_44;          // +0x44
    int16_t  unk_46;          // +0x46 (type 6)
    int16_t  unk_48;          // +0x48 (type 6)
    int16_t  unk_4a;          // +0x4a (type 6)
    int16_t  unk_4c;          // +0x4c (type 6)
    int16_t  unk_4e;          // +0x4e (type 6)
    int16_t  unk_50;          // +0x50 (never written by UnpackChunkHeader)
    int16_t  unk_52;          // +0x52 (type 7)
    int16_t  unk_54;          // +0x54 (type 7)
};
static_assert(sizeof(CDaveChunkHeader) == 0x56, "CDaveChunkHeader size must be 0x56");
static_assert(offsetof(CDaveChunkHeader, redirectIndex) == 0x22, "CDaveChunkHeader::redirectIndex");
static_assert(offsetof(CDaveChunkHeader, flags) == 0x2e, "CDaveChunkHeader::flags");
static_assert(offsetof(CDaveChunkHeader, bpp) == 0x2f, "CDaveChunkHeader::bpp");
static_assert(offsetof(CDaveChunkHeader, dataSize) == 0x38, "CDaveChunkHeader::dataSize");

// ============================================================================
// CDaveDirEntry - one in-memory DAVE (.DAV) directory record, 0x1e bytes.
// The ON-DISK record is the first 0x12 bytes verbatim: OpenAndReadDirectory
// 0x004fda0e-0x004fda2a stores four dwords and one word from the 0x12-byte Read
// buffer into entry+0x00/+0x04/+0x08/+0x0c/+0x10 - a contiguous 0x12 copy.
// All offsets asm-checked THIS session (2026-10-29, I27 chunk 2):
//   +0x00 word chunkType; 0x000a = "sub-chunk" redirect marker (0x004fdb42
//        CMP word ptr [EAX],0xa; the parent index is then the SIGNED word at
//        +0x06, 0x004fdb56).
//   +0x02 dword nameHash, compared against the raw CRC32 of a font name at
//        0x004fe41f (CMP EDX,dword ptr [EAX+0x2]).
//   +0x06 dword fileOffset into the data section (0x004fdd08).
//   +0x0a dword payloadSize (0x004fdb9a, 0x004fde79, 0x004fded9).
//   +0x0e DOUBLE PURPOSE: word = sub-chunk index inside the parent payload
//        (0x004fdb4c MOV DI,word ptr [EAX+0xe]); dword (0x0e..0x11) = load tag
//        stamped by LoadChunkFromDisk from the global counter 0x005efb54
//        (0x004fde9d MOV [EDX+0xe],EAX) - the tag also overwrites +0x10.
//   +0x12 dataBlock, NULL = not loaded (0x004fd4a1/0x004fde8d; initialised NULL
//        at 0x004fda36).
//   +0x16 payloadPtr (init NULL 0x004fda3f; written by LoadChunkFromDisk
//        callers, e.g. 0x004fdb7d).
//   +0x1a int32 freeGate: -1 at directory build (0x004fda48); == -1 gates the
//        free loops (0x004fe5a5 CMP [ESI+8],EBP(-1) in FreeAllLoadedChunks,
//        0x004fe318-ish in ReleaseFontChunks); LoadChunkFromDisk stores the
//        chunk-header redirectIndex here for redirected entries (0x004fddcf).
// Reply naming (M042): allocId = freeGate, data_ptr = payloadPtr kept.
struct CDaveDirTag0e {                    // +0x0e..+0x11
    uint16_t subChunkIndex;               // +0x0e word view (0x004fdb4c)
    uint16_t unk_10;                      // +0x10 word; clobbered by the load tag
};
union CDaveDirTag {
    CDaveDirTag0e s;                      // word view
    uint32_t      loadTag;                // 0x0e..0x11 dword view (0x004fde9d)
};
struct CDaveDirEntry {
    uint16_t   chunkType;                 // +0x00
    uint32_t   nameHash;                  // +0x02
    uint32_t   fileOffset;                // +0x06 (low word doubles as parent index
                                          //        for type-0x0a entries, 0x004fdb56)
    uint32_t   payloadSize;               // +0x0a
    CDaveDirTag tag;                      // +0x0e
    void      *dataBlock;                 // +0x12 header+payload block (CRT_malloc
                                          //        payloadSize+hdrSize, 0x004fde73):
                                          //        first hdrSize bytes = the raw header
                                          //        copied from the frame buffer START
                                          //        (LEA ESI,[ESP+0x11c] at 0x004fdeb5,
                                          //        REP MOVSD 0x004fdec4 - NOT buffer+0xc,
                                          //        which is what the M042 reply claimed),
                                          //        then the payload read into block+hdrSize
                                          //        at 0x004fdedf; freed by Mem_Free 0x523220
                                          //        in the free loops (0x004fe.../0x004fe5e0)
    void      *payloadPtr;                // +0x16 dataBlock+hdrSize, or the sub/redirect
                                          //        entry's payloadPtr
    int32_t    freeGate;                  // +0x1a
};
static_assert(offsetof(CDaveDirEntry, nameHash) == 0x02, "CDaveDirEntry::nameHash");
static_assert(offsetof(CDaveDirEntry, fileOffset) == 0x06, "CDaveDirEntry::fileOffset");
static_assert(offsetof(CDaveDirEntry, payloadSize) == 0x0a, "CDaveDirEntry::payloadSize");
static_assert(offsetof(CDaveDirEntry, tag) == 0x0e, "CDaveDirEntry::tag");
static_assert(offsetof(CDaveDirEntry, dataBlock) == 0x12, "CDaveDirEntry::dataBlock");
static_assert(offsetof(CDaveDirEntry, payloadPtr) == 0x16, "CDaveDirEntry::payloadPtr");
static_assert(offsetof(CDaveDirEntry, freeGate) == 0x1a, "CDaveDirEntry::freeGate");
static_assert(sizeof(CDaveDirEntry) == 0x1e, "CDaveDirEntry size must be 0x1e");

// ============================================================================
// CDaveArchive - a DAVE archive object; instances live in .data
// (g_daveArchive 0x005bb2b8, the screens.cpp yard/unitArt/library archives).
// Layout asm-checked THIS session at CDaveArchive_OpenAndReadDirectory
// 0x004fd830 / LoadChunkFromDisk 0x004fdb30 / FreeAllLoadedChunks 0x004fe570:
//   +0x00 path buffer, >= 0x24 bytes: the ctor passes it through memcpy
//        (strlen bytes, NO NUL written, 0x004fd852-0x004fd860); the global-path
//        refresh scans it with a 0x24 NUL-search cap (0x004fd910 PUSH 0x24).
//        (The objects sit 0x140/0x158 bytes apart in .data, so the real object
//        size is >= 0x13e and at least 0x158 for the 0x5bb2b8 instance - the
//        sizeof below is only the proven extent of the fields.)
//   +0x80 10-byte on-file header block, read via Read(file, this+0x80, 0xa, 1)
//        at 0x004fd983-0x004fd98e; never interpreted in this chunk.
//   +0x86 entry count: WORD view (MOV BX at 0x004fe587, signed JLE gate) but a
//        DWORD view (bytes +0x86..+0x89, including +0x88) for the calloc count
//        (0x004fd99a), the directory loop bound (0x004fd9db/0x004fda55) and the
//        FindFontEntry hash loop (0x004fe40b) - modelled as two overlapping
//        members below.
//   +0x8a chunkHeader (0x56, ends exactly at +0xe0; 0x004fdae3/0x004fdd00 use
//        it; archive+0xac == header+0x22 redirectIndex at 0x004fddb6,
//        archive+0xd8 == header+0x4e sub-offset count at 0x004fdb87).
//   +0xe0 entries table (calloc(count,0x1e) 0x004fd9a0-0x004fd9b4; freed +
//        NULLed 0x004fe5f1-0x004fe608).
//   +0xe4 currentEntry cursor (set by the directory loop 0x004fd9ba, and by
//        GetOrLoadChunkData 0x004fe49b etc).
//   +0xe8 sub-chunk header (0x56): UnpackChunkHeader dst when following a
//        type-0x0a entry (0x004fdbb6 LEA ECX,[EBP+0xe8]).
struct CDaveArchive {
    char             path[0x80];          // +0x00
    uint16_t         magic;               // +0x80 first word of the 10-byte block read
                                          //        at 0x004fd983; never interpreted in
                                          //        this chunk (a DWORD view here would
                                          //        overlap baseDataOffset, which sits at
                                          //        +0x82, 2 bytes into that block)
    int32_t          baseDataOffset;      // +0x82 (seek base, 0x004fdd00)
    int16_t          entryCount;          // +0x86 word view
    int16_t          unk_88;              // +0x88 (part of the DWORD count reads)
    CDaveChunkHeader chunkHeader;         // +0x8a
    CDaveDirEntry   *entries;             // +0xe0
    CDaveDirEntry   *currentEntry;        // +0xe4
    CDaveChunkHeader subChunkHeader;      // +0xe8
};
static_assert(offsetof(CDaveArchive, path) == 0x00, "CDaveArchive::path");
static_assert(offsetof(CDaveArchive, magic) == 0x80, "CDaveArchive::magic");
static_assert(offsetof(CDaveArchive, baseDataOffset) == 0x82, "CDaveArchive::baseDataOffset");
static_assert(offsetof(CDaveArchive, entryCount) == 0x86, "CDaveArchive::entryCount");
static_assert(offsetof(CDaveArchive, chunkHeader) == 0x8a, "CDaveArchive::chunkHeader");
static_assert(offsetof(CDaveArchive, entries) == 0xe0, "CDaveArchive::entries");
static_assert(offsetof(CDaveArchive, currentEntry) == 0xe4, "CDaveArchive::currentEntry");
static_assert(offsetof(CDaveArchive, subChunkHeader) == 0xe8, "CDaveArchive::subChunkHeader");
static_assert(sizeof(CDaveArchive) == 0x13e, "CDaveArchive extent (see comment)");

// The entry-count value as the code reads it: DWORD at +0x86 for the file-path
// consumers (calloc count 0x004fd99a, loop bounds 0x004fd9db/0x004fe40b), WORD
// at +0x86 for the free loops (0x004fe587).
#define DAVE_COUNT_DWORD(ar) (*(int32_t *)&(ar)->entryCount)   // 0x004fd99a
#define DAVE_COUNT_WORD(ar)  ((ar)->entryCount)                // 0x004fe587

// ============================================================================
// CDaveFont - a DAVE font: the 0x22c-byte on-chunk font descriptor is copied
// straight into the front of the object (LoadFontDescriptorChunk 0x004fdf80
// `MOV ECX,0x8b` + REP MOVSD = 0x22c bytes, exactly up to fontChunkIdx), so
// name/atlasChunkIdx ARE the first bytes of the descriptor.
// asm-checked THIS session: +0x22c fontChunkIdx (0x004fdf39, 0x004fe3d1),
// +0x232 archive (0x004fdf40, 0x004fe3c9), +0x2a atlasChunkIdx (0x004fdf92,
// 0x004fe264), +0x22e fontDirEntry (set from archive->currentEntry at the end
// of FindFontEntryByNameOrIndex). sizeof 0x236 consistent with the reply's
// descriptor size; not re-proven this session beyond the fields cited.
struct CDaveFont {
    char          name[0x2a];             // +0x00 (FindFontEntryByNameOrIndex
                                          //        memcpy(self, fontName, strlen+1))
    int16_t       atlasChunkIdx;          // +0x2a
    uint8_t       descriptor[0x22c - 0x2c]; // +0x2c..+0x22b glyph data, unpacked by
                                          //        later milestones (M043/M044)
    int16_t       fontChunkIdx;           // +0x22c (0x004fdf39)
    CDaveDirEntry *fontDirEntry;          // +0x22e
    CDaveArchive  *archive;               // +0x232 (0x004fdf40)
};
static_assert(offsetof(CDaveFont, atlasChunkIdx) == 0x2a, "CDaveFont::atlasChunkIdx");
static_assert(offsetof(CDaveFont, fontChunkIdx) == 0x22c, "CDaveFont::fontChunkIdx");
static_assert(offsetof(CDaveFont, fontDirEntry) == 0x22e, "CDaveFont::fontDirEntry");
static_assert(offsetof(CDaveFont, archive) == 0x232, "CDaveFont::archive");
static_assert(sizeof(CDaveFont) == 0x236, "CDaveFont size must be 0x236");

#pragma pack(pop)

// ---------------------------------------------------------------------------
// DAVE globals (all touched in 0x004fd830/0x004fdb30/0x004fd500 asm seen THIS
// session): one shared read FILE plus its path/mode, and the load-tag counter.
// ---------------------------------------------------------------------------
// g_daveFileHandle (0x005efa34), g_daveGlobalPath (0x005efa38), g_daveGlobalMode
// (0x005efb40), g_daveLoadCounter (0x005efb54), g_daveSrcFile (0x0056e250) and
// g_daveCrc32Table (0x0056de50) are in src/data/globals.h; the "rb" literal this
// file used to call g_daveModeRb is g_StrModeRb_5414a4 there.
#define kDaveSrcLine      0x24                                  // PUSH 0x24 at
                                                                // 0x004fd910/0x4fdc8a

// ---------------------------------------------------------------------------
// Rebuilt CDaveArchive/CDaveFont/CDaveDirEntry methods (I27 chunks 2-3,
// src/game/font.cpp).
// Conventions proven against decomp/strat_all.asm THIS session: see the comment
// blocks in font.cpp for RET n and register evidence per function.
// ---------------------------------------------------------------------------
void    CDaveArchive_CloseGlobalFile(void);                         // cdecl, RET 0
int     __attribute__((fastcall)) CDaveArchive_GetHeaderSizeByChunkType(
            signed char chunkType);                                 // CL, RET 0
void    __attribute__((fastcall)) CDaveArchive_UnpackChunkHeader(
            signed char chunkType, const uint8_t *src,
            CDaveChunkHeader *dst);                                 // RET 4
uint8_t __attribute__((fastcall)) CDaveArchive_OpenAndReadDirectory(
            char *path, CDaveArchive *self);                        // ECX/EDX, RET 0
uint8_t __attribute__((thiscall)) CDaveArchive_LoadCachedChunkHeader(
            CDaveArchive *self);                                    // RET 0
void   *__attribute__((thiscall)) CDaveArchive_LoadChunkFromDisk(
            CDaveArchive *self);                                    // RET 0
void   *__attribute__((fastcall)) CDaveFont_LoadFontDescriptorChunk(
            CDaveFont *self);                                       // ECX, RET 0
void    __attribute__((fastcall)) CDaveArchive_LoadPaletteChunk(
            uint8_t *outRgb, int16_t chunkIdx,
            CDaveArchive *self);                                    // RET 4
int     __attribute__((thiscall)) CDaveFont_ReleaseFontChunks(
            CDaveFont *self);                                       // RET 0
uint8_t __attribute__((fastcall)) CDaveFont_FindFontEntryByNameOrIndex(
            char *fontName, int16_t chunkIdx, CDaveFont *self,
            CDaveArchive *archive);                                 // RET 8
void   *__attribute__((fastcall)) CDaveArchive_GetOrLoadChunkData(
            int16_t chunkIdx, CDaveArchive *self);                   // CX/EDX, RET 0
void    __attribute__((thiscall)) CDaveArchive_FreeAllLoadedChunks(
            CDaveArchive *self);                                    // RET 0
void    __attribute__((thiscall)) CDaveDirEntry_FreeChunk(
            CDaveDirEntry *self);                                   // RET 0
uint32_t __attribute__((fastcall)) CDaveArchive_DecompressImageChunk(
            CDaveChunkHeader *header, uint8_t *dst,
            const uint8_t *src);                                    // RET 4 (font.cpp:679)
