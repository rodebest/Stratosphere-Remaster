// DirectPlay connection wizard / registry / D3DApp / WinMain / cursor / .f01 fortress file
#include <windows.h>
#include <mmsystem.h>
#include <commctrl.h>
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <string.h>
#include <ddraw.h>
#include "../core/re.h"
#include "../core/runtime_image.h"
#include "containers.h"
#include "menu_widgets.h"
#include "mpsetup.h"
#include "net_transport.h" // CNetTransport (work log 11.56)
#include "component.h"   // CFortress / CFortressComponent / CProjectileOrEffect (I100 chunk 1)
#include "sky.h"         // PaletteEntryRGBA (0x005fcb80) + CSkyPalette_LoadWorldSkyPalette 0x004d68f0 (chunk 2 palette code)
#include "strat.h"       // DisplayMode (g_CurrentMode_5fe354) for D3DApp_WindowProcHandler
#include "shared_structs.h" // H2 (session 185): CBitStream - one definition there
#include <d3d.h>         // D3DINSTRUCTION/D3DSTATE/D3DEXECUTEDATA + d3dcaps.h D3DEXECUTEBUFFERDESC (0x00423b40)
#include "obb.h"         // D3DDev_/D3DBuf_ COM vtable typedefs, Com_Slot (0x00423b40)
#include "vfs.h"         // CVirtualFile / CVirtualFileVtbl for VFile_PrintfFormatted 0x00426940 (I103 chunk 1)
#include "../data/globals.h"
#include "x87.h"   // M142e: x87_ftol mirrors CALL 0x005283d0

#define CNetSessionDesc_Assign RE_FUNC(CNetSessionDesc *(__attribute__((thiscall)) *)(CNetSessionDesc *, const CNetSessionDesc *), 0x00405d60)
#define CNetSessionDesc_FreeStrings RE_FUNC(void (__attribute__((thiscall)) *)(CNetSessionDesc *), 0x00405c50)
#define CNetSessionDesc_CopyCtor RE_FUNC(CNetSessionDesc *(__attribute__((thiscall)) *)(CNetSessionDesc *, const void *), 0x00405b70)
#define CNetPacketDispatcher_Ctor RE_FUNC(CNetPacketDispatcher *(__attribute__((thiscall)) *)(void *), 0x004077e0)
#define CDynArray_InsertAt RE_FUNC(int (__fastcall *)(CDynArray *, const void *, int), 0x00409c40)
#define CNetTransport_Ctor RE_FUNC(void *(__attribute__((thiscall)) *)(void *, void *, CNetPacketDispatcher *, uint32_t), 0x0040f450)
#define CNetTransport_Dtor RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x0040f9f0)
#define CNetTransport_JoinSession RE_FUNC(int (__attribute__((thiscall)) *)(void *, CNetSessionDesc *, const char *, const char *), 0x00412370)
#define CRT_realloc crt_realloc  // M124i bridge (was RE_FUNC at 0x005231c0)
#define Mem_Free crt_free  // M124i bridge (was RE_FUNC at 0x00523220)
#define Mem_Alloc crt_operator_new  // M124i bridge (was RE_FUNC at 0x00523420)
#define CRT_memmove crt_memmove  // M124i bridge (was RE_FUNC at 0x00527ee0)

// DPGameSessionList: ONE definition in src/game/shared_structs.h (H2, session 186).

// The 12-byte handler record and the packet dispatcher are SNetHandlerEntry and
// CNetPacketDispatcher in mpsetup.h (one definition, work log 11.54). Old names here:
// opcode = uWireOpcode, pCallback = pfnFactory, pCachedData = pSortedTable,
// nCachedCount = nSortedCount, m_bInitialized = bNeedsRebuild, unk_10/unk_14 =
// bHasPreSendHooks/bHasPostSendHooks.
typedef SNetHandlerEntry CNetPacketHandlerEntry;

// CNetProviderFactory: ONE definition in src/game/shared_structs.h (H2, session 186).

// 0x00416910: __thiscall(void *this_ptr, DPGameSessionList *pList), RET 0x4.
// Returns the session count from a DPGameSessionList.
int __attribute__((thiscall)) DPGameSessionList_GetCount(void *this_ptr, DPGameSessionList *pList)
{
    (void)this_ptr;
    // 0x00416910
    if (pList != NULL && pList->pArray != NULL) {
        // 0x0041691e
        return pList->pArray->nCount;
    }
    // 0x00416924
    return 0;
}
RE_REPLACE_SIG(0x00416910, DPGameSessionList_GetCount, "d3dapp.cpp", "8b44240485");

// 0x00416930: __thiscall(void *this_ptr, DPGameSessionList *pList, int index, CNetSessionDesc *pOutDesc), RET 0xc.
// Copies session descriptor at index into pOutDesc.
int __attribute__((thiscall)) DPGameSessionList_GetSessionDesc(void *this_ptr, DPGameSessionList *pList, int index, CNetSessionDesc *pOutDesc)
{
    (void)this_ptr;
    // 0x00416930
    if (pList == NULL) {
        return 0;
    }
    CDynArray *pArr = pList->pArray;
    CNetSessionDesc **ppElem;
    // 0x0041693e
    if (pArr == NULL) {
        ppElem = NULL;
    } else {
        // 0x00416946
        if (index < 0) {
            index = pArr->nCount - 1;
        } else if (index >= pArr->nCount) {
            ppElem = NULL;
            goto check_elem;
        }
        // 0x0041694e
        ppElem = (CNetSessionDesc **)((char *)pArr->pData + pArr->nElemSize * index);
    }
check_elem:
    // 0x00416956: volatile dereference preserves original asm MOV EAX, [EAX]
    CNetSessionDesc *pElem = *(CNetSessionDesc * volatile *)ppElem;
    if (pElem == NULL) {
        return 0;
    }
    // 0x00416961
    CNetSessionDesc_Assign(pOutDesc, pElem);
    return 1;
}
RE_REPLACE_SIG(0x00416930, DPGameSessionList_GetSessionDesc, "d3dapp.cpp", "8b44240485");

// 0x00416980: __thiscall(void *this_ptr, uint32_t flags), RET 0x4.
// Scalar deleting destructor for CNetClientSession.
void *__attribute__((thiscall)) CNetClientSession_ScalarDeletingDtor(void *this_ptr, uint32_t flags)
{
    // 0x00416983
    *(uint32_t *)this_ptr = 0x0053b680;
    // 0x00416989
    CNetTransport_Dtor(this_ptr);
    // 0x0041698e
    if ((flags & 1) != 0) {
        Mem_Free(this_ptr);
    }
    // 0x0041699e
    return this_ptr;
}
RE_REPLACE_SIG(0x00416980, CNetClientSession_ScalarDeletingDtor, "d3dapp.cpp", "568bf1c706");

// 0x004169b0: __thiscall(CNetProviderFactory *this_ptr, DPGameSessionList *pSessionList, int sessionIndex, const char *pszShortName, const char *pszLongName), RET 0x10.
// Allocates CNetClientSession, registers custom packet handlers, and joins the selected DirectPlay session.
void *__attribute__((thiscall)) CNetProviderFactory_JoinGameSession(CNetProviderFactory *this_ptr, DPGameSessionList *pSessionList, int sessionIndex, const char *pszShortName, const char *pszLongName)
{
    // 0x004169b0
    if (pSessionList == NULL) {
        return NULL;
    }
    CDynArray *pSessionArr = pSessionList->pArray;
    CNetSessionDesc **ppSessionSlot;
    // 0x004169cb
    if (pSessionArr == NULL) {
        ppSessionSlot = NULL;
    } else {
        // 0x004169d3
        if (sessionIndex < 0) {
            sessionIndex = pSessionArr->nCount - 1;
        } else if (sessionIndex >= pSessionArr->nCount) {
            ppSessionSlot = NULL;
            goto check_session;
        }
        // 0x004169df
        ppSessionSlot = (CNetSessionDesc **)((char *)pSessionArr->pData + pSessionArr->nElemSize * sessionIndex);
    }
check_session:
    // 0x004169e7
    CNetSessionDesc *pSessionDesc = *(CNetSessionDesc * volatile *)ppSessionSlot;
    if (pSessionDesc == NULL) {
        return NULL;
    }

    // 0x004169f5
    void *pDispMem = Mem_Alloc(0x18);
    CNetPacketDispatcher *pDispatcher = (pDispMem != NULL) ? CNetPacketDispatcher_Ctor(pDispMem) : NULL;
    if (pDispatcher == NULL) {
        return NULL;
    }

    // 0x00416a18
    void *pTransport = Mem_Alloc(0x454);
    if (pTransport != NULL) {
        CNetTransport_Ctor(pTransport, this_ptr->m_pDPlay, pDispatcher, this_ptr->m_unk08);
        *(uint32_t *)pTransport = 0x0053b680;
    } else {
        pTransport = NULL;
    }

    // 0x00416a53
    if (pTransport != NULL) {
        int nHandlers = this_ptr->m_nCustomHandlers;
        // 0x00416a5e
        if (nHandlers != 0) {
            CNetPacketHandlerEntry *pSrcEntry = this_ptr->m_pCustomHandlers;
            pDispatcher->bNeedsRebuild = 1;
            // 0x00416a76
            for (int i = 0; i < nHandlers; ++i, ++pSrcEntry) {
                CDynArray *pArr = pDispatcher->pArray;
                int count = (pArr != NULL) ? pArr->nCount : 0;
                CNetPacketHandlerEntry *pData = (pArr != NULL) ? (CNetPacketHandlerEntry *)pArr->pData : NULL;
                int foundIdx = -1;
                // 0x00416aa1
                for (int j = 0; j < count; ++j) {
                    if (pData[j].uWireOpcode == pSrcEntry->uWireOpcode) {
                        foundIdx = j;
                        break;
                    }
                }

                // 0x00416abf
                if (foundIdx < 0) {
                    // 0x00416b56
                    if (CDynArray_InsertAt(pArr, pSrcEntry, -1) == 0) {
                        typedef void *(__attribute__((thiscall)) *DtorFn)(void *, uint32_t);
                        DtorFn pfnDtor = *(DtorFn *)(*(uintptr_t *)pTransport);
                        pfnDtor(pTransport, 1);
                        return NULL;
                    }
                } else {
                    // 0x00416acf
                    CNetPacketHandlerEntry *pBase = (pArr != NULL) ? (CNetPacketHandlerEntry *)pArr->pData : NULL;
                    pDispatcher->pSortedTable = pBase;
                    if (pBase != NULL && pBase[foundIdx].pHandlerObj != NULL) {
                        void *pObj = pBase[foundIdx].pHandlerObj;
                        typedef void *(__attribute__((thiscall)) *DtorFn)(void *, uint32_t);
                        DtorFn pfnDtor = *(DtorFn *)(*(uintptr_t *)pObj);
                        pfnDtor(pObj, 1);

                        pDispatcher->pSortedTable[foundIdx].pHandlerObj = NULL;
                        pDispatcher->nSortedCount = (pDispatcher->pArray != NULL) ? pDispatcher->pArray->nCount : 0;
                        // 0x00416b07
                        if (pDispatcher->nSortedCount > 0) {
                            for (int k = 0; k < pDispatcher->nSortedCount; ++k) {
                                CNetPacketHandlerEntry *pCurBase = pDispatcher->pSortedTable;
                                if (pCurBase[k].pfnFactory == pCurBase[foundIdx].pfnFactory) {
                                    pCurBase[k].pHandlerObj = NULL;
                                }
                            }
                        }
                    }
                    // 0x00416b2f
                    CDynArray *pCurArr = pDispatcher->pArray;
                    if (pCurArr != NULL && foundIdx < pCurArr->nCount) {
                        memcpy((char *)pCurArr->pData + foundIdx * pCurArr->nElemSize, pSrcEntry, (size_t)pCurArr->nElemSize);
                    }
                }
            }
        }

        // 0x00416b87
        if (CNetTransport_JoinSession(pTransport, pSessionDesc, pszShortName, pszLongName) == 0) {
            typedef void *(__attribute__((thiscall)) *DtorFn)(void *, uint32_t);
            DtorFn pfnDtor = *(DtorFn *)(*(uintptr_t *)pTransport);
            pfnDtor(pTransport, 1);
            return NULL;
        }
    }

    // 0x00416bc9
    return pTransport;
}
RE_REPLACE_SIG(0x004169b0, CNetProviderFactory_JoinGameSession, "d3dapp.cpp", "8b44240483");

// 0x00416c00: __thiscall(void *this_ptr, DPGameSessionList **ppList, int bFreePlayers), RET 0x8
void __attribute__((thiscall)) DPGameSessionList_Destroy(void *this_ptr, DPGameSessionList **ppList, int bFreePlayers)
{
    (void)this_ptr;
    // 0x00416c00 - 0x00416c0a: read ppList and check *ppList
    DPGameSessionList *pList = *ppList;
    if (pList != NULL) {
        // 0x00416c12 - 0x00416c18: check bFreePlayers
        if (bFreePlayers != 0) {
            // 0x00416c1a - 0x00416c2c: get element count
            CDynArray *pArr = pList->pArray;
            int count = (pArr != NULL) ? pArr->nCount : 0;
            // 0x00416c28 - 0x00416c77: loop over session descriptors and free nested player arrays
            for (int i = 0; i < count; ++i) {
                // 0x00416c2e - 0x00416c4f / 0x00416cf3 - 0x00416cfe: inlined dynarray element lookup
                CDynArray *pCurArr = pList->pArray;
                CNetSessionDesc **ppSlot;
                if (pCurArr == NULL) {
                    ppSlot = NULL;
                } else if (i < 0) {
                    int idx = pCurArr->nCount - 1;
                    ppSlot = (CNetSessionDesc **)((char *)pCurArr->pData + pCurArr->nElemSize * idx);
                } else if (i < pCurArr->nCount) {
                    ppSlot = (CNetSessionDesc **)((char *)pCurArr->pData + pCurArr->nElemSize * i);
                } else {
                    ppSlot = NULL;
                }

                // 0x00416c4f - 0x00416c71: free pPlayerArray if present
                CNetSessionDesc *pDesc = *ppSlot;
                if (pDesc != NULL) {
                    CDynArray *pPlayers = *(CDynArray **)((uint8_t *)pDesc + 0x50); // asm 0x00416c55: +0x50
                    if (pPlayers != NULL) {
                        if (pPlayers->pData != NULL) {
                            Mem_Free(pPlayers->pData); // 0x00416c63
                        }
                        Mem_Free(pPlayers); // 0x00416c6c
                    }
                }
            }
        }

        // 0x00416c79 - 0x00416c82: check bOwnsElements
        if (pList->bOwnsElements != 0) {
            // 0x00416c84 - 0x00416c98: get count and data pointer
            CDynArray *pArr = pList->pArray;
            int count = (pArr != NULL) ? pArr->nCount : 0;
            CNetSessionDesc **ppData = (pArr != NULL) ? (CNetSessionDesc **)pArr->pData : NULL;
            // 0x00416c9a - 0x00416cb8: free descriptors and strings
            if (count > 0) {
                do {
                    CNetSessionDesc *pDesc = *ppData;
                    if (pDesc != NULL) {
                        CNetSessionDesc_FreeStrings(pDesc); // 0x00416ca6
                        Mem_Free(pDesc);                   // 0x00416cac
                    }
                    ++ppData;
                    --count;
                } while (count != 0);
            }
        }

        // 0x00416cba - 0x00416cdf: free array buffer, array struct, and session list
        CDynArray *pArr = pList->pArray;
        if (pArr != NULL) {
            if (pArr->pData != NULL) {
                Mem_Free(pArr->pData); // 0x00416cc8
            }
            Mem_Free(pArr);            // 0x00416cd1
        }
        Mem_Free(pList);               // 0x00416cda
    }

    // 0x00416ce2 - 0x00416ce9: clear output pointer
    *ppList = NULL;
}
RE_REPLACE_SIG(0x00416c00, DPGameSessionList_Destroy, "d3dapp.cpp", "8b44240453");

// 0x00416e10: DirectPlay EnumSessions callback appending copied session descriptors
BOOL __stdcall DPGameSessionList_EnumSessionsCallback(const void *lpThisSD, uint32_t *lpdwTimeOut, uint32_t dwFlags, DPGameSessionList *lpContext)
{
    (void)lpdwTimeOut;
    // 0x00416e13 - 0x00416e25: check lpThisSD != NULL and dwFlags != 1
    if (lpThisSD != NULL && dwFlags != 1) {
        // 0x00416e2b - 0x00416e45: allocate 0x54 bytes and call copy ctor
        void *pMem = Mem_Alloc(0x54);
        CNetSessionDesc *pNewDesc = (pMem != NULL) ? CNetSessionDesc_CopyCtor((CNetSessionDesc *)pMem, lpThisSD) : NULL;
        if (pNewDesc != NULL) {
            // 0x00416e51: get lpContext->pArray
            CDynArray *pArr = lpContext->pArray;
            if (pArr != NULL) {
                int insertIdx = pArr->nCount;
                int cap = pArr->nCapacity;
                // 0x00416e65: grow buffer if full
                if (insertIdx == cap) {
                    size_t newByteSize = (size_t)((pArr->nGrowBy + cap) * pArr->nElemSize);
                    size_t oldByteSize = (size_t)(cap * pArr->nElemSize);
                    void *pNewData = CRT_realloc(pArr->pData, newByteSize);
                    if (pNewData == NULL) {
                        return FALSE;
                    }
                    pArr->pData = pNewData;
                    pArr->nCapacity += pArr->nGrowBy;
                    // 0x00416e93 - 0x00416eb3: zero new memory if bZeroInit is set
                    if (pArr->bZeroInit != 0) {
                        memset((char *)pNewData + oldByteSize, 0, newByteSize - oldByteSize);
                    }
                }
                int elemSize = pArr->nElemSize;
                char *pDest = (char *)pArr->pData + insertIdx * elemSize;
                // 0x00416ec1 - 0x00416ed8: shift existing elements if inserting before end
                if (pArr->nCount - insertIdx > 0) {
                    CRT_memmove(pDest + elemSize, pDest, (size_t)((pArr->nCount - insertIdx) * elemSize));
                }
                // 0x00416edb - 0x00416eee: store pointer into array
                memcpy(pDest, &pNewDesc, (size_t)elemSize);
                // 0x00416ef0 - 0x00416ef8: increment count
                pArr->nCount++;
                // 0x00416efb - 0x00416f00: return dwFlags != 1
                return (dwFlags != 1) ? TRUE : FALSE;
            }
        }
        // 0x00416f0a: return 0
        return FALSE;
    }
    // 0x00416f13 - 0x00416f23: return dwFlags != 1
    return (dwFlags != 1) ? TRUE : FALSE;
}
RE_REPLACE_SIG(0x00416e10, DPGameSessionList_EnumSessionsCallback, "d3dapp.cpp", "5355568b74");

// 0x00417100: Scalar deleting destructor for CDPGameSessionInfo / CNetSessionDesc
CNetSessionDesc *__attribute__((thiscall)) CDPGameSessionInfo_ScalarDeletingDtor(CNetSessionDesc *this_ptr, uint32_t flags)
{
    // 0x00417103: free session name and password strings
    CNetSessionDesc_FreeStrings(this_ptr);
    // 0x00417108 - 0x00417115: free object memory if bit 0 of flags is set
    if ((flags & 1) != 0) {
        Mem_Free(this_ptr);
    }
    // 0x00417118: return this_ptr
    return this_ptr;
}
RE_REPLACE_SIG(0x00417100, CDPGameSessionInfo_ScalarDeletingDtor, "d3dapp.cpp", "568bf1e848");

// DPProviderRecord and CNetConnectionWizard: ONE definition each in
// src/game/shared_structs.h (H2, session 186). The NetErrorCallbackFn typedef is
// there too; the copy below stays (identical typedef, legal C++).
typedef void (__fastcall *NetErrorCallbackFn)(const char *pszText, UINT uType);

// NEW TYPE
struct WizardPropSheetPage {
    uint32_t dwSize;
    uint32_t dwFlags;
    HINSTANCE hInstance;
    LPCSTR pszTemplate;
    LPCSTR pszIcon;
    LPCSTR pszTitle;
    DLGPROC pfnDlgProc;
    LPARAM lParam;
    void *pfnCallback;
    UINT *pcRefParent;
};
static_assert(offsetof(WizardPropSheetPage, dwSize) == 0x00, "WizardPropSheetPage::dwSize");
static_assert(offsetof(WizardPropSheetPage, dwFlags) == 0x04, "WizardPropSheetPage::dwFlags");
static_assert(offsetof(WizardPropSheetPage, hInstance) == 0x08, "WizardPropSheetPage::hInstance");
static_assert(offsetof(WizardPropSheetPage, pszTemplate) == 0x0C, "WizardPropSheetPage::pszTemplate");
static_assert(offsetof(WizardPropSheetPage, pszIcon) == 0x10, "WizardPropSheetPage::pszIcon");
static_assert(offsetof(WizardPropSheetPage, pszTitle) == 0x14, "WizardPropSheetPage::pszTitle");
static_assert(offsetof(WizardPropSheetPage, pfnDlgProc) == 0x18, "WizardPropSheetPage::pfnDlgProc");
static_assert(offsetof(WizardPropSheetPage, lParam) == 0x1C, "WizardPropSheetPage::lParam");
static_assert(offsetof(WizardPropSheetPage, pfnCallback) == 0x20, "WizardPropSheetPage::pfnCallback");
static_assert(offsetof(WizardPropSheetPage, pcRefParent) == 0x24, "WizardPropSheetPage::pcRefParent");
static_assert(sizeof(WizardPropSheetPage) == 0x28, "sizeof(WizardPropSheetPage)");

// NEW TYPE
struct WizardPropSheetHeader {
    uint32_t dwSize;
    uint32_t dwFlags;
    HWND hwndParent;
    HINSTANCE hInstance;
    LPCSTR pszIcon;
    LPCSTR pszCaption;
    UINT nPages;
    UINT nStartPage;
    const WizardPropSheetPage *ppsp;
    void *pfnCallback;
};
static_assert(offsetof(WizardPropSheetHeader, dwSize) == 0x00, "WizardPropSheetHeader::dwSize");
static_assert(offsetof(WizardPropSheetHeader, dwFlags) == 0x04, "WizardPropSheetHeader::dwFlags");
static_assert(offsetof(WizardPropSheetHeader, hwndParent) == 0x08, "WizardPropSheetHeader::hwndParent");
static_assert(offsetof(WizardPropSheetHeader, hInstance) == 0x0C, "WizardPropSheetHeader::hInstance");
static_assert(offsetof(WizardPropSheetHeader, pszIcon) == 0x10, "WizardPropSheetHeader::pszIcon");
static_assert(offsetof(WizardPropSheetHeader, pszCaption) == 0x14, "WizardPropSheetHeader::pszCaption");
static_assert(offsetof(WizardPropSheetHeader, nPages) == 0x18, "WizardPropSheetHeader::nPages");
static_assert(offsetof(WizardPropSheetHeader, nStartPage) == 0x1C, "WizardPropSheetHeader::nStartPage");
static_assert(offsetof(WizardPropSheetHeader, ppsp) == 0x20, "WizardPropSheetHeader::ppsp");
static_assert(offsetof(WizardPropSheetHeader, pfnCallback) == 0x24, "WizardPropSheetHeader::pfnCallback");
static_assert(sizeof(WizardPropSheetHeader) == 0x28, "sizeof(WizardPropSheetHeader)");

#define CDynArray_FreeAndNullPtr RE_FUNC(void (__attribute__((thiscall)) *)(void *, CDynArray **), 0x004162b0)
#define Hook_RegCreateKey RE_FUNC(void *(__attribute__((thiscall)) *)(void *, const char *, HKEY), 0x0041ab20)
#define CRegistryKey_Close RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x0041ab60)
#define CRT_strncpy crt_strncpy  // M124i bridge (was RE_FUNC at 0x00528220)

typedef int (__stdcall *IAT_PropertySheetA_t)(const void *lppsph);
// M127d-8 (standalone): IAT slot 0x0060049c = COMCTL32.dll `PropertySheetA` (scratch/scan.py
// over original/strat.exe). prsht.h (via <commctrl.h> at the top) already declares
// PropertySheetA(LPCPROPSHEETHEADERA) with the same _PropertySheetA@4 decoration, so a hand
// prototype is a conflicting declaration, not an overload; the call site below passes a
// WizardPropSheetHeader *, which no header type accepts, so route through this cast wrapper.
// The exe link then needs -lcomctl32 (HC8): _PropertySheetA@4 (nm libcomctl32.a).
#ifdef STRAT_STANDALONE
static inline int PropertySheetA_iat(const void *lppsph) { return PropertySheetA((LPCPROPSHEETHEADERA)lppsph); }
#define g_IAT_PropertySheetA PropertySheetA_iat
#else
#define g_IAT_PropertySheetA RE_GLOBAL(IAT_PropertySheetA_t, 0x0060049c)
#endif

typedef int (__stdcall *IAT_LoadStringA_t)(HINSTANCE hInstance, UINT uID, LPSTR lpBuffer, int cchBufferMax);
#define g_IAT_LoadStringA LoadStringA

// 0x004172c0: __thiscall(CNetConnectionWizard *this_ptr, CNetProviderFactory *pLobby, const GUID *pGuidApp, int bAllowHost, int nMaxPlayers, const char *pszPlayerName, uint32_t dwSessionFlags, const char *pszRegSubKey, NetErrorCallbackFn pfnErrorCallback), RET 0x20. Constructs CNetConnectionWizard.
CNetConnectionWizard *__attribute__((thiscall)) CNetConnectionWizard_Ctor(
    CNetConnectionWizard *this_ptr,
    CNetProviderFactory *pLobby,
    const GUID *pGuidApp,
    int bAllowHost,
    int nMaxPlayers,
    const char *pszPlayerName,
    uint32_t dwSessionFlags,
    const char *pszRegSubKey,
    NetErrorCallbackFn pfnErrorCallback)
{
    // 0x004172cf
    this_ptr->vtable = g_p_53b69c;
    // 0x004172d5
    this_ptr->m_pLobby = pLobby;
    // 0x004172d8..0x004172f1
    this_ptr->m_guidApplication = *pGuidApp;
    // 0x004172f4..0x00417301
    this_ptr->m_bJoinOnly = (bAllowHost == 0) ? 1 : 0;
    // 0x00417304..0x0041730a
    this_ptr->m_nMaxPlayers = nMaxPlayers;
    // 0x0041730d..0x00417327
    if (pszPlayerName != NULL && pszPlayerName[0] != '\0') {
        CRT_strncpy(this_ptr->m_szPlayerName, pszPlayerName, 0x3f);
        this_ptr->m_szPlayerName[0x3f] = '\0';
    } else {
        this_ptr->m_szPlayerName[0] = '\0';
    }
    // 0x0041732a..0x00417337
    this_ptr->m_dwSessionFlags = dwSessionFlags;
    this_ptr->m_pResultSession = NULL;
    // 0x0041733a..0x00417360
    if (pszRegSubKey == NULL) {
        this_ptr->m_pRegKey = NULL;
    } else {
        void *pKeyMem = Mem_Alloc(8);
        this_ptr->m_pRegKey = (pKeyMem != NULL) ? Hook_RegCreateKey(pKeyMem, pszRegSubKey, (HKEY)0x80000002) : NULL;
    }
    // 0x00417363..0x0041737f
    this_ptr->m_bIsIPXorTCP = 0;
    this_ptr->m_pfnErrorCallback = pfnErrorCallback;
    this_ptr->m_pProviderArray = NULL;
    this_ptr->m_pSessionList = NULL;
    this_ptr->m_ppTreeView = NULL;
    this_ptr->m_ppImageList = NULL;
    // 0x00417385
    return this_ptr;
}
RE_REPLACE_SIG(0x004172c0, CNetConnectionWizard_Ctor, "d3dapp.cpp", "8b4424048b");

// 0x00417390: __thiscall(CNetConnectionWizard *this_ptr, uint32_t flags), RET 0x4. Scalar deleting destructor for CNetConnectionWizard.
CNetConnectionWizard *__attribute__((thiscall)) CNetConnectionWizard_ScalarDeletingDtor(
    CNetConnectionWizard *this_ptr,
    uint32_t flags)
{
    // 0x0041739b
    this_ptr->vtable = g_p_53b69c;
    // 0x00417394..0x004173a1
    CDynArray_FreeAndNullPtr(this_ptr->m_pLobby, &this_ptr->m_pProviderArray);
    // 0x004173a6..0x004173b2
    DPGameSessionList_Destroy(this_ptr->m_pLobby, &this_ptr->m_pSessionList, 1);
    // 0x004173b7..0x004173cb
    if (this_ptr->m_pRegKey != NULL) {
        CRegistryKey_Close(this_ptr->m_pRegKey);
        Mem_Free(this_ptr->m_pRegKey);
    }
    // 0x004173ce..0x004173de
    if (this_ptr->m_ppTreeView != NULL) {
        Mem_Free(this_ptr->m_ppTreeView);
    }
    // 0x004173e1..0x004173f1
    if (this_ptr->m_ppImageList != NULL) {
        Mem_Free(this_ptr->m_ppImageList);
    }
    // 0x004173f4..0x00417401
    if ((flags & 1) != 0) {
        Mem_Free(this_ptr);
    }
    // 0x00417404
    return this_ptr;
}
RE_REPLACE_SIG(0x00417390, CNetConnectionWizard_ScalarDeletingDtor, "d3dapp.cpp", "568bf1578b");

// 128-fix-9a forward declarations (bodies of the page DLGPROCs and thunks live in
// the STRAT_STANDALONE block below; the proxy build uses the original code + RE_FUNC).
struct CRegistryKey;
int32_t __attribute__((thiscall)) CRegistryKey_SetValue(CRegistryKey *this_ptr, LPCSTR lpValueName, DWORD dwType, const BYTE *lpData, DWORD cbData);
int32_t __attribute__((thiscall)) CRegistryKey_QueryValue(CRegistryKey *this_ptr, LPCSTR lpValueName, DWORD dwType, void *lpData, DWORD cbData);
void __attribute__((thiscall)) CWnd_CenterWindowOnParent(HWND this_hwnd);


// ---- M128-fix-9a: standalone rebuilds of the five LAB callbacks of the net-session
// class (TASKS 128-fix-9a: 0x0041d260/650/670/690/0x0041d8e0). These VAs are `LAB_`
// entries; check_hooks.py rule (a) rejects RE_REPLACE there and extra_entries.tsv is
// owner-only (fix-7 note), so the proxy build KEEPS the original machine code and the
// call sites keep RE_FUNC (byte-identical #else). Bodies from decomp/strat_all.asm
// (asm.py 2026-11-16, session 309); they compile only in the standalone exe.
#ifdef STRAT_STANDALONE

// 0x0041d260 (size 0x18, RET 8): __thiscall(uint32_t *pStatusSlot, int32_t nStatus,
// uint32_t uResult): if nStatus < 0, *pStatusSlot = (uResult != 0)
// (0041d260-73: MOV EAX,[ESP+4] / TEST / JGE 0041d275 / XOR,TEST EDX,EDX / SETNZ AL /
// MOV [ECX],EAX; RET 0x8). Passed as the cb of CNetFileTransferManager_SendFile
// inside CNetWorldSyncManager_SendFileBlocking (0041d1e6-210).
static void __attribute__((thiscall)) CNetWorldSyncManager_FileStatusSetterThunk(
    uint32_t *pStatusSlot, int32_t nStatus, uint32_t uResult)
{
    if (nStatus >= 0)                                  // 0041d266 JGE
        return;
    *pStatusSlot = (uResult != 0) ? 1u : 0u;           // 0041d26c-73 SETNZ / MOV [ECX]
}

// 0x0041d650 / 0x0041d670 (size 0x18 each, RET 0xc): register-forwarding thunks stored
// with 0x0041d690 by CNetWorldSyncManager_InitAndRunWizard via
// CNetPlayerTable_RegisterCallbacks (0041c4bd-d9: table, ctx, the three pointers).
// Entry contract (asm 0041d650-65): incoming ECX/EDX registers PLUS 3 stack args
// E+4/E+8/E+0xc; they call CNetWorldSyncManager_OnPlayerJoined / CNetWorldSyncManager_OnPlayerLeft as this = stack-arg3, stack
// args = (incoming ECX, incoming EDX, arg1, arg2); the callee's RET 0x10 pops the 4,
// then the thunk RET 0xc pops its own 3. Incoming EDX is not expressible in a C
// prototype -> naked stub (pattern explore.cpp:1641). The target loads the generated
// extern "C" pointer strat_re_callee_<va> (defined in this file by RE_FN_PTR_DEF_).
__attribute__((naked)) static void CNetWorldSyncManager_JoinCallbackThunk(void)
{
    __asm__ volatile(
        ".intel_syntax noprefix\n\t"
        "mov eax, dword ptr [esp + 8]\n\t"     // 0041d650 arg2
        "push eax\n\t"
        "mov eax, dword ptr [esp + 8]\n\t"     // 0041d655 arg1 (ESP moved by the push)
        "push eax\n\t"
        "push edx\n\t"                         // 0041d65a
        "push ecx\n\t"                         // 0041d65b
        "mov ecx, dword ptr [esp + 0x1c]\n\t"  // 0041d65c arg3 -> this_
        "mov eax, offset _strat_re_callee_0x0041d280\n\t"
        "call dword ptr [eax]\n\t"
        "ret 0xc\n\t"                          // 0041d665
        ".att_syntax prefix\n\t");
}

__attribute__((naked)) static void CNetWorldSyncManager_LeaveCallbackThunk(void)
{
    __asm__ volatile(
        ".intel_syntax noprefix\n\t"
        "mov eax, dword ptr [esp + 8]\n\t"     // 0041d670 arg2
        "push eax\n\t"
        "mov eax, dword ptr [esp + 8]\n\t"     // 0041d675 arg1
        "push eax\n\t"
        "push edx\n\t"                         // 0041d67a
        "push ecx\n\t"                         // 0041d67b
        "mov ecx, dword ptr [esp + 0x1c]\n\t"  // 0041d67c arg3 -> this_
        "mov eax, offset _strat_re_callee_0x0041d3a0\n\t"
        "call dword ptr [eax]\n\t"
        "ret 0xc\n\t"                          // 0041d685
        ".att_syntax prefix\n\t");
}

// 0x0041d690 (size 0x25, RET near): __thiscall(object in ECX, no stack args). Sets
// obj+0x7c = 1, obj+0x80 = 0; if [obj+0x58] == 0 return 0; else obj+0x80 = 1 and
// TAIL-JUMPS [obj+0x58] with this = [obj+0x5c] (0041d690-6b4). GCC's tail call of a
// __thiscall member with a bare RET matches the stack effect exactly.
static uint32_t __attribute__((thiscall)) CNetWorldSyncManager_ServerDownCallbackThunk(void *obj)
{
    uint32_t *p = (uint32_t *)obj;
    uint32_t fn = p[0x58 / 4];                       // 0041d690 MOV EAX,[ECX+0x58]
    p[0x7c / 4] = 1u;                                // 0041d69a MOV [ECX+0x7c],1 (EDX=1)
    p[0x80 / 4] = 0u;                                // 0041d69d
    if (fn == 0)                                     // 0041d6a7 JZ -> 0041d6b4 RET (EAX=0)
        return 0;
    p[0x80 / 4] = 1u;                                // 0041d6a9
    return ((uint32_t (__attribute__((thiscall)) *)(void *))fn)((void *)p[0x5c / 4]); // 0041d6af-b2
}

// 0x0041d8e0 (size 0x35, RET 0x10): DLGPROC for modeless dialog 0x64 (the session
// status dialog), passed to CreateDialogParamA at 0041c465-70. 0x110 ->
// CWnd_CenterWindowOnParent(hDlg) (0041d907-0b MOV ECX,hDlg / CALL 0x419660);
// 0x111 with wParam == 2 -> DestroyWindow (PUSH hDlg; CALL [0x006006cc] at 0041d8f7-fc);
// every path returns 0 (XOR EAX; RET 0x10).
INT_PTR __stdcall CNetWorldSyncManager_StatusDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    (void)lParam;
    if (uMsg == 0x110) {                             // 0041d8e4-89 JZ 0041d907
        CWnd_CenterWindowOnParent(hDlg);
    } else if (uMsg == 0x111 && wParam == 2) {       // 0041d8eb-8f, 0041d8ee-93
        DestroyWindow(hDlg);                         // IAT [0x006006cc]
    }
    return 0;                                        // 0041d902-04 / 0041d910-12
}

// 0x00417a00 (size 0x170, RET 0x10): DLGPROC of the wizard "Preferred Service" page
// (dialog 0x6F; strings 0x00542158 "Preferred Service", 0x00542160 "TCP",
// 0x00542164 "IPX"). uMsg dispatch at 00417a00-1d: 2 / 0x4e / 0x110 only.
// WM_INITDIALOG: g_pWizardPage6F_57453c = lParam[+0x1c] (00417a23-2a); if
// [wizard+0x68] (a CRegistryKey, UNGUARDED base read at 00417b23 - as original):
// CRegistryKey_QueryValue(key, "PreferConnect"=0x00542168, 4, &g_bPreferConnect_54211c,
// 4), non-zero -> store 1 (00417a36-4d). Then two BM_SETCHECK (0xf1) calls via
// SendDlgItemMessageA (IAT [0x006006d4]): control 0x3f0 <- (flag==0), control 0x3f1 <-
// flag (00417a57-92); return 1. PSN 0xffffff2f -> 1; PSN 0xffffff31: BM_GETCHECK (0xf0,
// wParam 1) of 0x3f1 -> flag = (result==1) (DEC/NEG/SBB/INC at 00417b00-06); if set ->
// SetWindowLongA(hDlg, 0, 0x71) (next page, IAT [0x006006c0] at 00417b0d-12); re-read
// key, if non-NULL CRegistryKey_SetValue(key, "PreferConnect", 4, &local(flag), 4)
// (00417b1d-48); all PSN paths above return 1. PSN 0xffffff38:
// PostMessageA(GetParent(hDlg), 0x470, 0, 3) (00417ac2-ad7: the PostMessageA args are
// pre-pushed BELOW the GetParent call site; GetParent RET 4 consumes only its own push -
// IAT [0x006006d0]=GetParent, [0x006006bc]=PostMessageA); return 1. WM_DESTROY:
// g_pWizardPage6F_57453c = 0 (00417b55), return 0; default return 0.
INT_PTR __stdcall CNetConnectionWizard_PreferredServicePageDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    (void)wParam;
    switch (uMsg) {                                   // 00417a00-1d
    case 0x110:                                       // WM_INITDIALOG (00417a23)
        g_pWizardPage6F_57453c = *(CNetConnectionWizard **)((char *)lParam + 0x1c);
        {
            void *pKey = *(void **)((char *)g_pWizardPage6F_57453c + 0x68); // 00417a2f (no base guard)
            if (pKey != NULL) {                                            // 00417a32-34 JZ 00417a57
                if (CRegistryKey_QueryValue((CRegistryKey *)pKey, (LPCSTR)0x00542168, 4,
                        &g_bPreferConnect_54211c, 4) != 0)                 // 00417a36-4b
                    g_bPreferConnect_54211c = 1;                           // 00417a4d
            }
            // 00417a57-92: BM_SETCHECK runs on ALL paths (the JZ at 00417a34 lands here too)
            SendDlgItemMessageA(hDlg, 0x3f0, 0xf1,
                                (g_bPreferConnect_54211c == 0) ? 1 : 0, 0);
            SendDlgItemMessageA(hDlg, 0x3f1, 0xf1, (LPARAM)g_bPreferConnect_54211c, 0);
        }
        return 1;                                                      // 00417a94
    case 0x4e: {                                                       // PSN_* (00417a9e)
        uint32_t uCode = *(const uint32_t *)((char *)lParam + 8);      // 00417aa2
        if (uCode == 0xffffff2fu)                                      // 00417aa5-aa -> 00417b4b
            return 1;
        if (uCode == 0xffffff31u) {                                   // 00417ab0-b5 -> 00417ae7
            int r = (int)SendDlgItemMessageA(hDlg, 0x3f1, 0xf0, 1, 0); // BM_GETCHECK 00417ae7-afa
            g_bPreferConnect_54211c = (uint32_t)(r == 1);              // 00417b00-06 DEC/NEG/SBB/INC
            if (r == 1)                                               // 00417b0b JZ (Z from INC)
                SetWindowLongA(hDlg, 0, 0x71);                        // 00417b0d-12 -> page 0x71
            void *pKey = *(void **)((char *)g_pWizardPage6F_57453c + 0x68); // re-read 00417b1d-23
            if (pKey != NULL) {                                       // 00417b26-28
                uint32_t v = (uint32_t)(r == 1);                      // [ESP+0xc] 00417b2a
                CRegistryKey_SetValue((CRegistryKey *)pKey, (LPCSTR)0x00542168, 4, (const BYTE *)&v, 4); // 00417b2e-3c
            }
            return 1;                                                 // 00417b41 / 00417b4b
        }
        if (uCode == 0xffffff38u) {                                   // 00417ab7-bc
            PostMessageA(GetParent(hDlg), 0x470, 0, 3);               // 00417ac2-ad7 (see note)
            return 1;
        }
        return 0;                                                     // 00417b5f
    }
    case 0x2:                                                         // WM_DESTROY (00417b55)
        g_pWizardPage6F_57453c = NULL;
        return 0;
    default:
        return 0;                                                     // 00417b5f
    }
}

// Callee macros for the two page DLGPROCs below. The text is IDENTICAL to the
// later (un)guarded #define blocks of this file (1029-1030, 1291-1296), so those
// skip or re-define identically; in the standalone build RE_FUNC binds to the
// rebuilt functions in net_transport.cpp through rebuilt_callees.h.
#define CDynArray_GetCountSafe RE_FUNC(int (__attribute__((thiscall)) *)(void *, CDynArray *), 0x00416060)
#define DPProviderArray_CopyByIndex RE_FUNC(int (__attribute__((thiscall)) *)(void *, CDynArray *, int, void *), 0x00416080)
#ifndef CDirectPlayLobby_InitializeProviderByName
#define CDirectPlayLobby_InitializeProviderByName RE_FUNC(int (__attribute__((thiscall)) *)(void *, CDynArray *, const char *, int, int), 0x00416200)
#endif
#ifndef CDirectPlayLobby_ReleaseDirectPlayInstance
#define CDirectPlayLobby_ReleaseDirectPlayInstance RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00416290)
#endif
#ifndef CDirectPlayLobby_EnumerateServiceProviders
#define CDirectPlayLobby_EnumerateServiceProviders RE_FUNC(CDynArray *(__cdecl *)(void), 0x00415fd0)
#endif
#ifndef DPProviderArray_FindByName
#define DPProviderArray_FindByName RE_FUNC(int (__stdcall *)(void *, const char *, void *), 0x004160d0)
#endif
#ifndef CDirectPlayLobby_CreateHostTransportSession
#define CDirectPlayLobby_CreateHostTransportSession RE_FUNC(void *(__attribute__((thiscall)) *)(void *, const GUID *, const char *, int, uint32_t, const char *, const char *), 0x004162e0)
#endif
#ifndef CNetConnectionWizard_ReportError
#define CNetConnectionWizard_ReportError RE_FUNC(void (__attribute__((thiscall)) *)(CNetConnectionWizard *, LPCSTR, HWND, UINT), 0x00419700)
#endif

// 0x004182d0 has its full body later in this file (RE_REPLACE_SIG :994); the page
// DLGPROCs are compiled before it, so they use this forward declaration.
int32_t __attribute__((thiscall)) CNetConnectionWizard_IsDirectPlayProviderIPXorTCP(CNetConnectionWizard *this_ptr, const DPProviderRecord *pProvider);

// 0x00417610 (size 0x3f0, RET 0x10): DLGPROC of wizard page 0x6E ("Select
// Provider", pages[0] of CNetConnectionWizard_RunPropertySheet :798). uMsg
// dispatch 0041761a-35: 2 / 0x4e / 0x110 only; default -> 0 (004179f1).
// IAT slots decoded this session from the import hint/name table (bytes at
// 0x00600b40+ read via Ghidra): [0x006006a8]=SetFocus, [0x006006ac]=GetWindowRect,
// [0x006006b0]=SetWindowPos, [0x006006b4]=GetDlgItem, [0x006006b8]=SendMessageA,
// [0x006006bc]=PostMessageA, [0x006006c0]=SetWindowLongA, [0x006006c8]=MessageBoxA,
// [0x006006d0]=GetParent, [0x00600760]=GetSystemMetrics.
// WM_INITDIALOG (0041763b): centers the property sheet (GetParent(hDlg)) on its
// parent, or on the screen when the sheet has no parent (00417642-0x004176cc,
// SetWindowPos flags 5 = SWP_NOSIZE|SWP_NOZORDER, w/h ignored). Then
// g_pWizardPage6E_574538 = lParam[+0x1c] (the PROPSHEETPAGE.lParam = wizard;
// comctl32 hands the page proc the PROPSHEETPAGE * itself - the same +0x1c trick
// as page 6F) and enumerates the DirectPlay service providers into +0x70
// (004176d2-0x004176ff). Reads the saved provider GUID from the registry value
// "Preferred Service" (0x0054214c) type 3, 16 bytes (00417716-4a; zeroed on any
// failure), fills the listbox GetDlgItem(hDlg, 0x3e9=1001) with rec.szName
// (record +0x10, 0x50-byte DPProviderRecord), preselects the saved GUID
// (memcmp of rec.guid with REPE CMPSB 0x10 at 004177c5-0x004177d6, then
// LB_SETCURSEL 0x186), SetFocus(listbox) (004177fb-0x00417802 IAT [0x006006a8]),
// returns 0 (FALSE).
// WM_NOTIFY (00417811) on NMHDR.code = [lParam+8]:
//  0xffffff2f -> 1; 0xffffff38 (WIZFINISH) -> PostMessageA(GetParent(hDlg),
//  0x470, 0, 2) (args pre-pushed around GetParent, see the page-6F note) -> 1;
//  0xffffff31 (KILLACTIVE) -> 00417868: LB_GETCURSEL/LB_GETTEXT of the listbox,
//  DPProviderArray_FindByName (result record ignored), Release, then
//  InitializeProviderByName by record name -> EBX. EBX==0 (004178e9-0x00417918):
//  wizard's stored m_pfnErrorCallback (fastcall ECX = 0x00542130 "Cannot create
//  connection.", EDX = 0x10) when [wizard+0x6c] != NULL, else MessageBoxA
//  (parent, 0x00542130, 0x00542120 "Network Error", 0x10); then
//  SetWindowLongA(hDlg, 0, -1) (0041793b-0x00417940, the page-id style slot
//  "stay" marker, same trick as page 6F) and return 1.
//  EBX!=0 (0041791a-0x004179c0): m_bIsIPXorTCP (0xc4) = 0x004182d0(wiz, &recOut);
//  SECOND Release (00417930-32, as original); copy the whole 0x50-byte record to
//  wizard+0x74 (m_selectedProvider, 00417958-6a); if the registry key is set,
//  CRegistryKey_SetValue("Preferred Service", 3, first 16 bytes of recOut, 0x10).
//  All KILLACTIVE paths return 1.
// WM_DESTROY (004179d2): when the global is non-NULL, CDynArray_FreeAndNullPtr
// (this=[wiz+4], &wiz->m_pProviderArray, RET 4 at 004179e2) and clear the global;
// return 0.
INT_PTR __stdcall CNetConnectionWizard_SelectProviderPageDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    (void)wParam;
    switch (uMsg) {
    case 0x110: {                                                 // WM_INITDIALOG (0041763b)
        // 00417642-0x004176cc: center the property sheet on its parent window,
        // or on the primary screen when it has no parent.
        HWND hSheet = GetParent(hDlg);                            // 00417648-49 IAT [0x006006d0]
        HWND hAnchor = GetParent(hSheet);                         // 0041764d-4e
        RECT rcAnchor, rcSheet;
        if (hAnchor != NULL) {                                    // 00417658-5a
            GetWindowRect(hAnchor, &rcAnchor);                    // 0041765c-62 IAT [0x006006ac]
        } else {
            rcAnchor.left = 0;                                    // 0041766c-71
            rcAnchor.top = 0;
            rcAnchor.right = GetSystemMetrics(0);                 // 00417675-79 SM_CXSCREEN, IAT [0x00600760]
            rcAnchor.bottom = GetSystemMetrics(1);                // 0041767d-7f SM_CYSCREEN
        }
        GetWindowRect(hSheet, &rcSheet);                          // 00417683-89
        int y = (rcAnchor.bottom + rcSheet.top - rcAnchor.top - rcSheet.bottom) / 2;  // 0041768d-0x004176b8 (CDQ/SUB/SAR = C truncating /2)
        int x = (rcSheet.left + rcAnchor.right - rcAnchor.left - rcSheet.right) / 2;  // 004176ae-0x004176c8
        SetWindowPos(hSheet, HWND_TOP, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);        // 004176cc IAT [0x006006b0], uFlags 5

        // 004176d2-0x004176ff: wizard global + provider enumeration.
        g_pWizardPage6E_574538 = *(CNetConnectionWizard **)((char *)lParam + 0x1c);
        CNetProviderFactory *pLobby = g_pWizardPage6E_574538->m_pLobby;               // 004176e1 EBP
        CDynArray *pArr = CDirectPlayLobby_EnumerateServiceProviders();               // 004176e6 (ECX=pLobby residue, callee ignores it)
        g_pWizardPage6E_574538->m_pProviderArray = pArr;                              // 004176eb-f1 global re-read
        int nProviders = CDynArray_GetCountSafe(pLobby, pArr);                        // 004176f4-0x00417704
        HWND hList = GetDlgItem(hDlg, 0x3e9);                                         // 00417706-1c provider listbox (id 1001)

        // 00417716-4a: saved provider GUID from the registry ("Preferred Service",
        // REG_BINARY type 3, 16 bytes); zeroed whenever unavailable/failed.
        GUID savedGuid;
        if (g_pWizardPage6E_574538->m_pRegKey != NULL) {
            if (CRegistryKey_QueryValue((CRegistryKey *)g_pWizardPage6E_574538->m_pRegKey,
                                        (LPCSTR)0x0054214c, 3, &savedGuid, 0x10) == 0) // 00417725-3a
                memset(&savedGuid, 0, sizeof(savedGuid));                             // 0041773c-4a
        } else {
            memset(&savedGuid, 0, sizeof(savedGuid));                                 // 0041773c-4a (JZ from 00417723)
        }

        // 0041774e-0x00417780: fill the listbox with each provider's name (rec+0x10).
        DPProviderRecord rec;
        for (int i = 0; i < nProviders; i++) {
            DPProviderArray_CopyByIndex(pLobby, pArr, i, &rec);                       // 00417754-65
            SendMessageA(hList, LB_ADDSTRING, 0, (LPARAM)rec.szName);                 // 0041776a-77 msg 0x180
        }
        // 00417782-0x004177f9: preselect the saved GUID (bound re-read from the
        // count spill because the REPE CMPSB clobbers EDI in the original).
        for (int j = 0; j < nProviders; j++) {
            char szItem[0x180];                                                       // -0x100
            SendMessageA(hList, LB_GETTEXT, j, (LPARAM)szItem);                       // 00417792-0x004177a1 msg 0x189
            DPProviderArray_FindByName(pArr, szItem, &rec);                           // 004177a7-0x004177c0
            if (memcmp(&savedGuid, &rec.guid, 0x10) == 0)                             // 004177c5-0x004177d6 (REPE CMPSB 0x10)
                SendMessageA(hList, LB_SETCURSEL, j, 0);                              // 004177dc-0x004177e4 msg 0x186
        }
        SetFocus(hList);                                                              // 004177fb-0x00417802 IAT [0x006006a8]
        return 0;                                                                     // 00417802-0x0041780e
    }
    case 0x4e: {                                                      // WM_NOTIFY (00417811)
        uint32_t uCode = *(const uint32_t *)((const char *)lParam + 8); // NMHDR.code 00417818
        if (uCode == 0xffffff2fu)                                     // 0041781b-20 -> 004179c0
            return 1;
        if (uCode == 0xffffff31u) {                                   // PSN_KILLACTIVE 00417826-2b -> 00417868
            HWND hList = GetDlgItem(hDlg, 0x3e9);                     // 0041786f-83
            int cursel = (int)SendMessageA(hList, LB_GETCURSEL, 0, 0);// 00417881-8d msg 0x188
            char szItem[0x180];                                       // -0x100
            SendMessageA(hList, LB_GETTEXT, cursel, (LPARAM)szItem);  // 00417896-8d8 msg 0x189
            CNetConnectionWizard *wiz = g_pWizardPage6E_574538;       // 004178be (unguarded, as original)
            DPProviderRecord recOut;                                  // -0x150
            DPProviderArray_FindByName(wiz->m_pProviderArray, szItem, &recOut); // 004178a0-b9 (record result unused; szItem = name match)
            CDirectPlayLobby_ReleaseDirectPlayInstance(wiz->m_pLobby);// 004178c4-0x004178ca
            int nFound = CDirectPlayLobby_InitializeProviderByName(   // 004178cf-0x004178e0
                wiz->m_pLobby, wiz->m_pProviderArray, recOut.szName, 0, 0); // name = recOut+0x10 (also read when FindByName failed - as original)
            if (nFound == 0) {                                        // 004178e5-e7
                HWND hSheet = GetParent(hDlg);                        // 004178e9-0x004178ec
                if (wiz->m_pfnErrorCallback != NULL)                  // 004178f0-f5
                    wiz->m_pfnErrorCallback((const char *)0x00542130, 0x10); // 004178f7-01 fastcall ECX=text EDX=type
                else
                    MessageBoxA(hSheet, (LPCSTR)0x00542130, (LPCSTR)0x00542120, 0x10); // 00417905-12 "Cannot create connection." / "Network Error"
                SetWindowLongA(hDlg, 0, (LONG)-1);                    // 0041793b-0x00417940 (page-id slot; stay on the page)
                return 1;                                             // 00417946-55
            }
            wiz->m_bIsIPXorTCP =                                      // 0041791a-26 -> wizard+0xc4
                CNetConnectionWizard_IsDirectPlayProviderIPXorTCP(wiz, &recOut);
            CDirectPlayLobby_ReleaseDirectPlayInstance(wiz->m_pLobby);// 00417930-32 (second Release, as original)
            memcpy(&wiz->m_selectedProvider, &recOut, sizeof(recOut));// 00417958-6a (0x14 dwords = 0x50 bytes)
            if (wiz->m_pRegKey != NULL) {                             // 0041796c-76
                GUID guid = recOut.guid;                              // 00417978-0x0041799b (local5, dword-wise)
                CRegistryKey_SetValue((CRegistryKey *)wiz->m_pRegKey,
                                      (LPCSTR)0x0054214c, 3, (const BYTE *)&guid, 0x10); // 00417978-0x004179a9
            }
            return 1;                                                 // 004179ae-0x004179bd / 004179c0
        }
        if (uCode == 0xffffff38u) {                                   // PSN_WIZFINISH 0041782d-32
            PostMessageA(GetParent(hDlg), 0x470, 0, 2);               // 00417838-50 (pre-pushed args + GetParent, see 6F note)
            return 1;
        }
        return 0;                                                     // 00417832 JNZ -> 004179f1
    }
    case 0x2:                                                         // WM_DESTROY (004179d2)
        if (g_pWizardPage6E_574538 != NULL) {                         // 004179d7-d9
            CDynArray_FreeAndNullPtr(g_pWizardPage6E_574538->m_pLobby,// 004179db-e2
                                     &g_pWizardPage6E_574538->m_pProviderArray);
            g_pWizardPage6E_574538 = NULL;                            // 004179e7
        }
        return 0;                                                     // 004179f1-0x004179fd
    default:
        return 0;                                                     // 004179f1
    }
}

// 0x00417b70 (size 0x480, RET 0x10): DLGPROC of wizard page 0x70 ("Session
// Settings", pages[2] of CNetConnectionWizard_RunPropertySheet). uMsg dispatch
// 00417b7a-0x00417e1f: 2 (WM_DESTROY: global=0, return 0), 0x4e (WM_NOTIFY via
// the jumptable at 0x00417fcc + case bytes 0x00417fe0: code+0xd1, idx2(0x31
// KILLACTIVE) -> default), 0x110 (WM_INITDIALOG), 0x111 (WM_COMMAND, EN_CHANGE
// 0x300 of the edits 0x3eb/0x3ef), default 0 (00417fba).
// WM_NOTIFY codes:
//  0xffffff2f (00417df0): Release, return 1 (00417e01).
//  0xffffff30 (PSN_SETACTIVE, 00417c83): Release; re-select the stored provider
//   (InitializeProviderByName with m_selectedProvider.szName at +0x74+0x10) ->
//   EBP; not found: ReportError(wiz, 0x00542130 "Cannot create connection.",
//   GetParent(hDlg), 0x10) (00417cc9 CALL 0x00419700) and fall to the "stay"
//   path; found: m_bIsIPXorTCP = 0x004182d0(wiz, &wiz->m_selectedProvider)
//   (00417cd0-0x00417d26). Then WM_GETTEXT (msg 0xd, IAT [0x006006b8]
//   SendMessageA via GetDlgItem) of edit 0x3eb (session/game name, 0xff max,
//   buffer + defensive NUL at [0xff]) and of edit 0x3ef into wiz->m_szPlayerName
//   (0x3f max); registry: SetValue("Game name"=0x0054218c, REG_SZ 1, buf,
//   strlen+1) (SCASB NUL-scan 00417d29-0x00417d36) when m_pRegKey != NULL.
//   m_pResultSession(+0x8) = CDirectPlayLobby_CreateHostTransportSession
//   (m_pLobby, &m_guidApplication, nameBuf, m_nMaxPlayers, m_dwSessionFlags,
//   m_szPlayerName, m_szPlayerName) (00417d4f-0x00417d73, RET 0x18). Success
//   (non-NULL, 00417d76-0x00417d9b): global=0, return 1. Failure (00417d9e):
//   GetParent; [wizard+0x6c] callback ("Cannot create game."=0x00542178, 0x10)
//   or MessageBoxA(parent, 0x00542178, "Network Error", 0x10); then
//   SetWindowLongA(hDlg, 0, -1) and return 1.
//  0xffffff32 (PSN_RESET, 00417c5c): Release; return 1.
//  0xffffff38 (PSN_WIZFINISH, 00417bd2): both edits non-empty
//   (SendDlgItemMessageA IAT [0x006006d4] EM_LINELENGTH 0x00C1 of 0x3eb and
//   0x3ef, both > 0) -> PostMessageA(GetParent(hDlg), 0x470, 0, 5), else
//   (…, 9, 0); global==NULL also posts 9 (00417c2c); return 1.
// WM_COMMAND 0x111 (00417e25): HIWORD(wParam)==0x300 (EN_CHANGE) and
// LOWORD(wParam)==0x3eb/0x3ef (00417e33-0x00417e4c) -> the same EM_LINELENGTH
// validation -> PostMessageA(parent, 0x470, 5/9, 0) (00417e52-0x00417fb7); else
// return 0.
// WM_INITDIALOG (00417eb6): global=[lParam+0x1c]; Release; GetDlgItem(hDlg,
// 0x3eb); EM_LIMITTEXT 0xc5 = 0xff; the saved registry game name (QueryValue
// "Game name" REG_SZ 1, buf 0xff) is pushed into the edit with WM_SETTEXT
// (msg 0x0c, 00417f2e; name slot NUL-terminated at [0xff]) only when
// QueryValue succeeded; EM_SETSEL 0xb1 (0,-1) = select all; SetFocus;
// GetDlgItem(hDlg,0x3ef); EM_LIMITTEXT 0x3f; WM_SETTEXT with
// wiz->m_szPlayerName (00417f61-0x00417f6b); EM_SETSEL (0,0) = caret at start
// (00417f73-0x00417f7b); then the EM_LINELENGTH validation posts 5/9 (like
// WIZFINISH). return 0 (falls into the shared tail 00417fba-0x00417fc6).
INT_PTR __stdcall CNetConnectionWizard_SessionSettingsPageDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg) {
    case 0x110: {                                                 // WM_INITDIALOG (00417eb6)
        g_pWizardPage70_574540 = *(CNetConnectionWizard **)((char *)lParam + 0x1c);
        CDirectPlayLobby_ReleaseDirectPlayInstance(g_pWizardPage70_574540->m_pLobby); // 00417ec5-0x00417ecd
        HWND hGameEdit = GetDlgItem(hDlg, 0x3eb);                  // 00417ed4-0x00417ee2 (game/session name edit)
        SendMessageA(hGameEdit, EM_LIMITTEXT, 0xff, 0);            // 00417ee8-0x00417ef7 (msg 0xc5, IAT [0x006006b8] via EBX)
        char szGameName[0x100];                                    // -0x100
        if (g_pWizardPage70_574540->m_pRegKey != NULL) {           // 00417ef9-0x00417f03
            if (CRegistryKey_QueryValue((CRegistryKey *)g_pWizardPage70_574540->m_pRegKey,
                                        (LPCSTR)0x0054218c, 1, szGameName, 0xff) != 0) { // 00417f05-0x00417f1b
                szGameName[0xff] = '\0';                           // 00417f23
                SendMessageA(hGameEdit, WM_SETTEXT, 0, (LPARAM)szGameName); // 00417f2b-0x00417f31 (msg 0xc = WM_SETTEXT, IAT [0x006006b8] via EBX)
            }
        }
        SendMessageA(hGameEdit, EM_SETSEL, 0, (LPARAM)-1);         // 00417f33-0x00417f3d (msg 0xb1: select all)
        SetFocus(hGameEdit);                                       // 00417f3f-0x00417f46 IAT [0x006006a8]
        HWND hNameEdit = GetDlgItem(hDlg, 0x3ef);                  // 00417f46-0x00417f50
        SendMessageA(hNameEdit, EM_LIMITTEXT, 0x3f, 0);            // 00417f52-0x00417f5b
        SendMessageA(hNameEdit, WM_SETTEXT, 0,
                     (LPARAM)g_pWizardPage70_574540->m_szPlayerName); // 00417f5d-0x00417f6b (msg 0xc)
        SendMessageA(hNameEdit, EM_SETSEL, 0, 0);                  // 00417f6d-0x00417f7b (caret at start)
        // 00417f7d-0x00417fb7: enable the wizard buttons per the edit contents.
        int nGameLen = (int)SendDlgItemMessageA(hDlg, 0x3eb, EM_LINELENGTH, 0, 0); // msg 0xc1 (IAT [0x006006d4])
        int nNameLen = (int)SendDlgItemMessageA(hDlg, 0x3ef, EM_LINELENGTH, 0, 0);
        PostMessageA(GetParent(hDlg), 0x470, 0, (nGameLen > 0 && nNameLen > 0) ? 5 : 9); // IAT [0x006006d0]/[0x006006bc]; 5/9 = lParam (push order)
        return 0;                                                  // falls into 00417fba-0x00417fc6 (XOR EAX; RET 0x10)
    }
    case 0x111: {                                                 // WM_COMMAND (00417e1e-0x00417e1f)
        if (HIWORD(wParam) != 0x300)                              // EN_CHANGE gate 00417e46-0x00417e4c
            return 0;
        if (LOWORD(wParam) != 0x3eb && LOWORD(wParam) != 0x3ef)   // 00417e33-0x00417e3d
            return 0;
        if (g_pWizardPage70_574540 == NULL)                       // 00417e52-0x00417e59
            return 0;
        int nGameLen = (int)SendDlgItemMessageA(hDlg, 0x3eb, EM_LINELENGTH, 0, 0); // 00417e6c-0x00417e7d
        int nNameLen = (int)SendDlgItemMessageA(hDlg, 0x3ef, EM_LINELENGTH, 0, 0); // 00417e7d-0x00417e8e
        PostMessageA(GetParent(hDlg), 0x470, 0, (nGameLen > 0 && nNameLen > 0) ? 5 : 9); // 00417e90-0x00417fb9; 5/9 = lParam
        return 0;                                                 // shared tail 00417fba-0x00417fc6 (XOR EAX; RET 0x10)
    }
    case 0x4e: {                                                  // WM_NOTIFY (00417bab-0x00417bcb jumptable)
        uint32_t uCode = *(const uint32_t *)((const char *)lParam + 8);
        if (uCode == 0xffffff2fu) {                               // 00417bcb idx0 -> 00417df0
            if (g_pWizardPage70_574540 != NULL)                   // 00417df5-0x00417df7
                CDirectPlayLobby_ReleaseDirectPlayInstance(g_pWizardPage70_574540->m_pLobby);
            return 1;                                             // 00417e01
        }
        if (uCode == 0xffffff30u) {                               // PSN_SETACTIVE -> 00417c83
            CNetConnectionWizard *wiz = g_pWizardPage70_574540;   // 00417c83 (unguarded, as original)
            CDirectPlayLobby_ReleaseDirectPlayInstance(wiz->m_pLobby); // 00417c8a-0x00417c93
            int nFound = CDirectPlayLobby_InitializeProviderByName(
                wiz->m_pLobby, wiz->m_pProviderArray,
                wiz->m_selectedProvider.szName, 0, 0);            // 00417c98-0x00417cab
            if (nFound == 0) {                                    // 00417cb4-0x00417cb6
                CNetConnectionWizard_ReportError(wiz, (LPCSTR)0x00542130, GetParent(hDlg), 0x10); // 00417cb8-0x00417cc9
            } else {                                              // 00417cd0
                wiz->m_bIsIPXorTCP =
                    CNetConnectionWizard_IsDirectPlayProviderIPXorTCP(wiz, &wiz->m_selectedProvider);
                char szGameName[0x100];                           // -0x100
                SendDlgItemMessageA(hDlg, 0x3eb, WM_GETTEXT, 0xff, (LPARAM)szGameName); // 00417cef-0x00417cfe (msg 0xd)
                szGameName[0xff] = '\0';                          // 00417d05
                SendDlgItemMessageA(hDlg, 0x3ef, WM_GETTEXT, 0x3f,
                                    (LPARAM)wiz->m_szPlayerName); // 00417d10-0x00417d1b
                if (wiz->m_pRegKey != NULL) {                     // 00417d1d-0x00417d27
                    uint32_t nLen = (uint32_t)strlen(szGameName) + 1; // SCASB/NOT/OR ECX 00417d29-0x00417d36
                    CRegistryKey_SetValue((CRegistryKey *)wiz->m_pRegKey,
                                          (LPCSTR)0x0054218c, 1, (const BYTE *)szGameName, nLen); // 00417d3b-0x00417d45
                }
                void *pSession = CDirectPlayLobby_CreateHostTransportSession( // 00417d4f-0x00417d6d, RET 0x18
                    wiz->m_pLobby, &wiz->m_guidApplication, szGameName,
                    wiz->m_nMaxPlayers, wiz->m_dwSessionFlags,
                    wiz->m_szPlayerName, wiz->m_szPlayerName);    // shortName = longName = m_szPlayerName (two PUSH ECX 00417d55-56)
                wiz->m_pResultSession = pSession;                 // 00417d6f-0x00417d73 (wiz+0x8)
                if (pSession != NULL) {                           // 00417d76-0x00417d80
                    g_pWizardPage70_574540 = NULL;                // 00417d82
                    return 1;                                     // 00417d8c
                }
                HWND hSheet = GetParent(hDlg);                    // 00417d9e-0x00417da5
                NetErrorCallbackFn pfnErr = g_pWizardPage70_574540->m_pfnErrorCallback; // 00417dab (global re-read)
                if (pfnErr != NULL)                               // 00417dae-0x00417db0
                    pfnErr((const char *)0x00542178, 0x10);       // 00417db2-0x00417dbc "Cannot create game."
                else
                    MessageBoxA(hSheet, (LPCSTR)0x00542178, (LPCSTR)0x00542120, 0x10); // 00417dc0-0x00417dcd
            }
            SetWindowLongA(hDlg, 0, (LONG)-1);                    // 00417dd3-0x00417dd8 ("stay on page" marker)
            return 1;                                             // 00417dde
        }
        if (uCode == 0xffffff32u) {                               // PSN_RESET idx3 -> 00417c5c
            if (g_pWizardPage70_574540 != NULL)                   // 00417c61-0x00417c63
                CDirectPlayLobby_ReleaseDirectPlayInstance(g_pWizardPage70_574540->m_pLobby);
            return 1;                                             // 00417c71
        }
        if (uCode == 0xffffff38u) {                               // PSN_WIZFINISH idx9 -> 00417bd2
            if (g_pWizardPage70_574540 == NULL) {                 // 00417bd7-0x00417bd9
                PostMessageA(GetParent(hDlg), 0x470, 0, 9);       // 00417c2c-0x00417c44 (5/9 pushed first = lParam)
            } else {
                int nGameLen = (int)SendDlgItemMessageA(hDlg, 0x3eb, EM_LINELENGTH, 0, 0); // 00417be8-0x00417bf7 (msg 0xc1 = EM_LINELENGTH, winuser.h:4445)
                int nNameLen = (int)SendDlgItemMessageA(hDlg, 0x3ef, EM_LINELENGTH, 0, 0); // 00417bf9-0x00417c08
                PostMessageA(GetParent(hDlg), 0x470, 0,
                             (nGameLen > 0 && nNameLen > 0) ? 5 : 9); // 00417c0c-0x00417c44
            }
            return 1;                                             // 00417c4a
        }
        return 0;                                                 // idx2 (KILLACTIVE 0x31) and others -> 00417fba
    }
    case 0x2:                                                     // WM_DESTROY (00417b8c/00417b92)
        g_pWizardPage70_574540 = NULL;
        return 0;
    default:
        return 0;                                                 // 00417fba
    }
}

// 0x0041b3a0 (size 0xb2, bare RET): the lobby WM_PAINT proc stored into
// g_PaintCallback_574a80 (WndProc 0x00425900 msg 0xf CALLs it with ECX = hWnd,
// display_map note 4). BeginPaint (IAT [0x00600710]) -> if no loading bitmap
// (g_LoadingBitmap_57460c == NULL): FillRect(ps.hdc, &ps.rcPaint,
// GetStockObject(4=NULL_BRUSH)) ([0x0060070c]/[0x006004e0], 0041b3bc-cf).
// Else (0041b3d7-35): CreateCompatibleDC(NULL) ([0x006004dc]); if NULL -> skip;
// SelectObject(hMem, g_LoadingBitmap_57460c) ([0x006004d8] - old object never
// restored, as original); GetWindowRect(hDlg, &rc) ([0x006006ac]); StretchBlt
// ([0x006004d4]) with dest = ps.hdc, x,y = rc.left,rc.top and nWidth,nHeight =
// rc.RIGHT,rc.BOTTOM (verbatim original quirk - correct only for a window at
// (0,0)), src = (0,0, g_LoadingBitmapInfo_5745d8.bmWidth/bmHeight, SRCCOPY
// 0x00cc0020); DeleteDC(hMem) ([0x006004d0]). EndPaint(hDlg,&ps) ([0x00600708]);
// return 1 (MOV EAX,1 / bare RET at 0041b447-51; caller pops its stack).
static INT_PTR __attribute__((thiscall)) NetLobby_PaintLoadingBackground(HWND hDlg)
{
    PAINTSTRUCT ps;
    RECT rcWindow;
    BeginPaint(hDlg, &ps);                                        // 0041b3a3-ad
    if (g_LoadingBitmap_57460c == NULL) {                         // 0041b3b3-ba
        FillRect(ps.hdc, &ps.rcPaint, (HBRUSH)GetStockObject(4)); // 0041b3bc-cf
    } else {
        HDC hMem = CreateCompatibleDC(NULL);                      // 0041b3d7-df
        if (hMem != NULL) {                                       // 0041b3e1-e3
            SelectObject(hMem, (HBITMAP)g_LoadingBitmap_57460c);  // 0041b3e5-ec
            GetWindowRect(hDlg, &rcWindow);                       // 0041b3f2-f8
            StretchBlt(ps.hdc, rcWindow.left, rcWindow.top,
                       rcWindow.right, rcWindow.bottom,           // quirk, see note
                       hMem, 0, 0,
                       (int)g_LoadingBitmapInfo_5745d8.bmWidth,
                       (int)g_LoadingBitmapInfo_5745d8.bmHeight, SRCCOPY); // 0041b40d-2e
            DeleteDC(hMem);                                       // 0041b434-35
        }
    }
    EndPaint(hDlg, &ps);                                          // 0041b43b-41
    return 1;                                                     // 0041b447
}

// Site wiring (&Fn under STRAT_STANDALONE, RE_FUNC byte-identical #else).
#define CB_PAINT_0041B3A0       ((uintptr_t)&NetLobby_PaintLoadingBackground)
#define CB_PAGE6F_00417A00      ((DLGPROC)&CNetConnectionWizard_PreferredServicePageDlgProc)
#define CB_FILESTATUS_0041D260  ((void *)&CNetWorldSyncManager_FileStatusSetterThunk)
#define CB_JOIN_0041D650        ((void *)&CNetWorldSyncManager_JoinCallbackThunk)
#define CB_LEAVE_0041D670       ((void *)&CNetWorldSyncManager_LeaveCallbackThunk)
#define CB_SRVDOWN_0041D690     ((void *)&CNetWorldSyncManager_ServerDownCallbackThunk)
#define CB_STATUSDLG_0041D8E0   ((DLGPROC)&CNetWorldSyncManager_StatusDlgProc)
#define CB_PAGE6E_00417610      ((DLGPROC)&CNetConnectionWizard_SelectProviderPageDlgProc)
#define CB_PAGE70_00417B70      ((DLGPROC)&CNetConnectionWizard_SessionSettingsPageDlgProc)
#define CB_DDENUMSYS_00420430   ((LPDDENUMCALLBACKA)&D3DApp_DDEnumCallbackSys_00420430)
#define CB_DDENUMHW_00420510    ((LPDDENUMCALLBACKA)&D3DApp_DDEnumCallbackHw_00420510)
#define CB_TEXFMT_004236F0      ((void *)&D3DApp_TextureFormatCallback_004236f0)
#define CB_DDENUMCAPSSYS_00424760 ((LPDDENUMCALLBACKA)&D3DApp_DDEnumCapsCallbackSys_00424760)
#define CB_DDENUMCAPSHW_00424870 ((LPDDENUMCALLBACKA)&D3DApp_DDEnumCapsCallbackHw_00424870)
#define CB_INITVP_004252D0      ((void *)&D3DApp_InitCallbackCreateViewport_004252d0)
#define CB_DESTROYP_00425340    ((void *)&D3DApp_DestroyCallbackReleaseRenderer_00425340)
#define CB_BLACKWNDPROC_00428950 ((WNDPROC)&BlackBackdropWindow_WndProcDef_00428950)
#else
#define CB_PAINT_0041B3A0       RE_FUNC(uintptr_t, 0x0041b3a0)
#define CB_PAGE6F_00417A00      RE_FUNC(DLGPROC, 0x00417a00)
#define CB_FILESTATUS_0041D260  RE_FUNC(void *, 0x0041d260)
#define CB_JOIN_0041D650        RE_FUNC(void *, 0x0041d650)
#define CB_LEAVE_0041D670       RE_FUNC(void *, 0x0041d670)
#define CB_SRVDOWN_0041D690     RE_FUNC(void *, 0x0041d690)
#define CB_STATUSDLG_0041D8E0   RE_FUNC(DLGPROC, 0x0041d8e0)
#define CB_PAGE6E_00417610      RE_FUNC(DLGPROC, 0x00417610)
#define CB_PAGE70_00417B70      RE_FUNC(DLGPROC, 0x00417b70)
#define CB_DDENUMSYS_00420430   RE_FUNC(LPDDENUMCALLBACKA, 0x00420430)
#define CB_DDENUMHW_00420510    RE_FUNC(LPDDENUMCALLBACKA, 0x00420510)
#define CB_TEXFMT_004236F0      RE_FUNC(void *, 0x004236f0)
#define CB_DDENUMCAPSSYS_00424760 RE_FUNC(LPDDENUMCALLBACKA, 0x00424760)
#define CB_DDENUMCAPSHW_00424870 RE_FUNC(LPDDENUMCALLBACKA, 0x00424870)
#define CB_INITVP_004252D0      RE_FUNC(void *, 0x004252d0)
#define CB_DESTROYP_00425340    RE_FUNC(void *, 0x00425340)
#define CB_BLACKWNDPROC_00428950 RE_FUNC(WNDPROC, 0x00428950)
#endif

// 0x00417410: __thiscall(CNetConnectionWizard *this_ptr, HINSTANCE hInstance, HWND hwndParent, char *pszOutPlayerName, int nMaxPlayerNameLen), RET 0x10. Builds and runs the DirectPlay connection wizard property sheet.
void *__attribute__((thiscall)) CNetConnectionWizard_RunPropertySheet(CNetConnectionWizard *this_ptr, HINSTANCE hInstance, HWND hwndParent, char *pszOutPlayerName, int nMaxPlayerNameLen) {
    char szCaption[64];
    char szTitle0[64];
    char szTitle1[64];
    char szTitle2[64];
    char szTitle3[64];

    // 0x00417438: store hInstance into wizard object
    this_ptr->m_hInstance = hInstance;
    HINSTANCE hResInst = Strat_GetResourceModule(hInstance);

    // 0x00417422 - 0x0041749e: load property sheet caption and page titles
    g_IAT_LoadStringA(hResInst, 0x7d0, szCaption, 0x40);
    g_IAT_LoadStringA(Strat_GetResourceModule(this_ptr->m_hInstance), 0x7d1, szTitle0, 0x40);
    g_IAT_LoadStringA(Strat_GetResourceModule(this_ptr->m_hInstance), 0x7d2, szTitle1, 0x40);
    g_IAT_LoadStringA(Strat_GetResourceModule(this_ptr->m_hInstance), 0x7d3, szTitle2, 0x40);
    g_IAT_LoadStringA(Strat_GetResourceModule(this_ptr->m_hInstance), 0x7d4, szTitle3, 0x40);

    HINSTANCE hInst = Strat_GetResourceModule(this_ptr->m_hInstance);
    WizardPropSheetPage pages[4];
    // 0x004174af - 0x004174b3: REP STOSD zeroes 4 * 0x28 bytes
    memset(pages, 0, sizeof(pages));

    // 0x004174ca - 0x004174e6: page 0 (Select Provider)
    pages[0].dwSize = 0x28;
    pages[0].dwFlags = 0x8;
    pages[0].hInstance = hInst;
    pages[0].pszTemplate = (LPCSTR)(uintptr_t)0x6e;
    pages[0].pszTitle = szTitle0;
    pages[0].pfnDlgProc = CB_PAGE6E_00417610;
    pages[0].lParam = (LPARAM)this_ptr;

    UINT nPages = 1;
    // 0x004174c8: if m_bJoinOnly == 0, include Host and Session Settings pages
    if (this_ptr->m_bJoinOnly == 0) {
        // 0x00417506 - 0x00417526: page 1
        pages[1].dwSize = 0x28;
        pages[1].dwFlags = 0x8;
        pages[1].hInstance = hInst;
        pages[1].pszTemplate = (LPCSTR)(uintptr_t)0x6f;
        pages[1].pszTitle = szTitle1;
        pages[1].pfnDlgProc = CB_PAGE6F_00417A00;
        pages[1].lParam = (LPARAM)this_ptr;

        // 0x0041752a - 0x00417555: page 2
        pages[2].dwSize = 0x28;
        pages[2].dwFlags = 0x8;
        pages[2].hInstance = hInst;
        pages[2].pszTemplate = (LPCSTR)(uintptr_t)0x70;
        pages[2].pszTitle = szTitle2;
        pages[2].pfnDlgProc = CB_PAGE70_00417B70;
        pages[2].lParam = (LPARAM)this_ptr;

        nPages = 3;
    }

    // 0x00417570 - 0x00417597: final page (Join Game)
    pages[nPages].dwSize = 0x28;
    pages[nPages].dwFlags = 0x8;
    pages[nPages].hInstance = hInst;
    pages[nPages].pszTemplate = (LPCSTR)(uintptr_t)0x71;
    pages[nPages].pszTitle = szTitle3;
    pages[nPages].pfnDlgProc = RE_FUNC(DLGPROC, 0x00417ff0);
    pages[nPages].lParam = (LPARAM)this_ptr;
    ++nPages;

    // 0x00417564 - 0x004175ca: setup PROPSHEETHEADER
    WizardPropSheetHeader psh;
    psh.dwSize = 0x28;
    psh.dwFlags = 0x28;
    psh.hwndParent = hwndParent;
    psh.hInstance = hInst;
    psh.pszIcon = NULL;
    psh.pszCaption = szCaption;
    psh.nPages = nPages;
    psh.nStartPage = 0;
    psh.ppsp = pages;
    psh.pfnCallback = NULL;

    // 0x004175ce: execute modal property sheet
    g_IAT_PropertySheetA(&psh);

    // 0x004175d4 - 0x004175fb: copy out player name if requested
    if (pszOutPlayerName != NULL && nMaxPlayerNameLen > 0) {
        CRT_strncpy(pszOutPlayerName, this_ptr->m_szPlayerName, (size_t)(nMaxPlayerNameLen - 1));
        pszOutPlayerName[nMaxPlayerNameLen - 1] = '\0';
    }

    // 0x00417600: return result session pointer
    return this_ptr->m_pResultSession;
}
RE_REPLACE_SIG(0x00417410, CNetConnectionWizard_RunPropertySheet, "d3dapp.cpp", "81ec080200");

// ---- Globals ----

// ---- IAT Function Pointers ----
typedef BOOL (__stdcall *IAT_PostMessageA_t)(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);
typedef LONG (__stdcall *IAT_SetWindowLongA_t)(HWND hWnd, int nIndex, LONG dwNewLong);
typedef HWND (__stdcall *IAT_GetParent_t)(HWND hWnd);
typedef UINT (__stdcall *IAT_RegisterWindowMessageA_t)(LPCSTR lpString);

#define g_IAT_PostMessageA            PostMessageA
#define g_IAT_SetWindowLongA          SetWindowLongA
#define g_IAT_GetParent               GetParent
#define g_IAT_RegisterWindowMessageA  RegisterWindowMessageA

// ---- Callees ----
#define CDirectPlayLobby_EnumerateSessionsAndPlayers RE_FUNC(DPGameSessionList *(__attribute__((thiscall)) *)(void *, const GUID *, int, int, int), 0x004165c0)
#define CDirectPlayLobby_SortEnumeratedSessionsAndPlayers RE_FUNC(void (__attribute__((thiscall)) *)(void *, DPGameSessionList *, int), 0x00416850)
#define CNetConnectionWizard_RefreshGameSessions RE_FUNC(void (__attribute__((thiscall)) *)(CNetConnectionWizard *, HWND, int), 0x00418660)
#define CNetConnectionWizard_InitJoinGamePage RE_FUNC(int (__attribute__((thiscall)) *)(CNetConnectionWizard *, HWND), 0x00418860)
#define CNetConnectionWizard_UpdateWizardButtons RE_FUNC(void (__attribute__((thiscall)) *)(CNetConnectionWizard *, HWND), 0x00418e10)
#define CNetConnectionWizard_CleanupOrFinishJoinGame RE_FUNC(int (__attribute__((thiscall)) *)(CNetConnectionWizard *, HWND, int), 0x00418f50)
// 0x00537470 strnicmp thunk: call crt_strnicmp directly (M124i bridge, crt_compat.h).

// 0x00417ff0: __stdcall(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam), RET 0x10. Dialog procedure for the Join Game wizard page (0x71).
INT_PTR __stdcall CNetConnectionWizard_JoinGamePageDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    // 0x00417ff4 - 0x00418024
    UINT uCancelMsg = g_IAT_RegisterWindowMessageA((LPCSTR)0x00542198);
    if (uMsg == uCancelMsg) {
        HWND hParent = g_IAT_GetParent(hDlg);
        g_IAT_PostMessageA(hParent, 0x471, 0, 0);
    }

    // 0x00418026
    if (uMsg <= 0x4e) {
        if (uMsg == 0x4e) {
            // 0x0041804d
            uint32_t code = *(const uint32_t *)(lParam + 8);
            switch (code) {
            case 0xffffff38u: { // PSN_SETACTIVE (0x00418073)
                HWND hParent = g_IAT_GetParent(hDlg);
                g_IAT_PostMessageA(hParent, 0x470, 0, 9);
                if (g_pJoinGameWizard != NULL) {
                    if (CNetConnectionWizard_InitJoinGamePage(g_pJoinGameWizard, hDlg) == 0) {
                        g_IAT_SetWindowLongA(hDlg, 0, -1);
                        return 1;
                    }
                }
                return 1;
            }
            case 0xffffff32u: // PSN_WIZBACK (0x004180b4)
                CNetConnectionWizard_CleanupOrFinishJoinGame(g_pJoinGameWizard, hDlg, 0);
                if (g_pJoinGameWizard->m_bJoinOnly != 0) {
                    g_IAT_SetWindowLongA(hDlg, 0, 0x6e);
                    return 1;
                } else {
                    g_IAT_SetWindowLongA(hDlg, 0, 0x6f);
                    return 1;
                }
            case 0xffffff30u: // PSN_WIZFINISH (0x004180fd)
                if (CNetConnectionWizard_CleanupOrFinishJoinGame(g_pJoinGameWizard, hDlg, 1) == 0) {
                    g_IAT_SetWindowLongA(hDlg, 0, -1);
                    return 1;
                }
                g_pJoinGameWizard = NULL;
                return 1;
            case 0xffffff2fu: // PSN_QUERYCANCEL (0x0041813b)
                CNetConnectionWizard_CleanupOrFinishJoinGame(g_pJoinGameWizard, hDlg, 0);
                return 1;
            case 0xfffffe6eu: // TVN_SELCHANGEDA (0x00418155)
                if (g_pJoinGameWizard != NULL) {
                    CNetConnectionWizard_UpdateWizardButtons(g_pJoinGameWizard, hDlg);
                    return 0;
                }
                return 0;
            default: // 0x004181d4
                return 0;
            }
        }
        if (uMsg == 0x02) { // WM_DESTROY (0x0041803a)
            g_pJoinGameWizard = NULL;
            return 0;
        }
        return 0;
    }

    if (uMsg == 0x110) { // WM_INITDIALOG (0x004181c7)
        g_pJoinGameWizard = *(CNetConnectionWizard **)(lParam + 0x1c);
        return 0;
    }
    if (uMsg == 0x111) { // WM_COMMAND (0x004181a3)
        if ((uint16_t)wParam == 0x3f2 && g_pJoinGameWizard != NULL) {
            CNetConnectionWizard_RefreshGameSessions(g_pJoinGameWizard, hDlg, 1);
            return 0;
        }
        return 0;
    }
    if (uMsg == 0x113) { // WM_TIMER (0x0041817e)
        if (g_pJoinGameWizard != NULL && g_pJoinGameWizard->m_bIsIPXorTCP != 0) {
            CNetConnectionWizard_RefreshGameSessions(g_pJoinGameWizard, hDlg, 0);
            return 0;
        }
        return 0;
    }
    return 0;
}
RE_REPLACE_SIG(0x00417ff0, CNetConnectionWizard_JoinGamePageDlgProc, "d3dapp.cpp", "5355565768");

// 0x004182d0: __thiscall(CNetConnectionWizard *this_ptr, const DPProviderRecord *pProvider), RET 0x4. Checks whether the provider name contains "IPX" or "TCP".
int __attribute__((thiscall)) CNetConnectionWizard_IsDirectPlayProviderIPXorTCP(CNetConnectionWizard *this_ptr, const DPProviderRecord *pProvider) {
    (void)this_ptr;
    // 0x004182d7 - 0x004182ea
    const char *pszName = pProvider->szName;
    int len = (int)strlen(pszName);
    if (len <= 0) {
        return 0;
    }
    const char *pCur = pszName;
    for (;;) {
        // 0x004182f3: compare against "IPX" (0x00542164)
        if (crt_strnicmp(pCur, kStr_542164, 3) == 0) {
            return 1;
        }
        // 0x00418307: compare against "TCP" (0x00542160)
        if (crt_strnicmp(pCur, kStr_542160, 3) == 0) {
            return 1;
        }
        // 0x0041831b - 0x00418321
        ++pCur;
        if ((int)(pCur - pszName) >= len) {
            return 0;
        }
    }
}
RE_REPLACE_SIG(0x004182d0, CNetConnectionWizard_IsDirectPlayProviderIPXorTCP, "d3dapp.cpp", "8b54240453");

// 0x00418340: __cdecl(void *pArg), RET 0. Worker thread function that enumerates and sorts DirectPlay sessions and players.
void __cdecl CNetConnectionWizard_EnumSessionsWorkerThread(void *pArg) {
    // 0x00418341 - 0x00418357
    CNetConnectionWizard *pWizard = (CNetConnectionWizard *)pArg;
    DPGameSessionList *pList = CDirectPlayLobby_EnumerateSessionsAndPlayers(pWizard->m_pLobby, &pWizard->m_guidApplication, 1, 0, 0);
    pWizard->m_pNewSessionList = pList;

    // 0x0041835d - 0x00418379
    HRESULT hr = g_LastDPlayError_5743fc;
    if (hr != 0 && hr == (HRESULT)0x88770118) {
        pWizard->m_bCancelRequested = 1;
    }

    // 0x00418379 - 0x00418384
    CDirectPlayLobby_SortEnumeratedSessionsAndPlayers(pWizard->m_pLobby, pList, 0);

    // 0x00418384 - 0x00418398: mov [esi+0xd8], 0; mov [esi+0xd4], 1
    pWizard->m_bEnumInProgress = 0;
    pWizard->m_bEnumComplete = 1;
}
RE_REPLACE_SIG(0x00418340, CNetConnectionWizard_EnumSessionsWorkerThread, "d3dapp.cpp", "568b742408");

// NEW TYPE
struct DPPlayerRecord {
    int bIsGroup;          // +0x00
    uint32_t dpid;         // +0x04
    char szShortName[20];  // +0x08
    char szLongName[52];   // +0x1C
};
static_assert(sizeof(DPPlayerRecord) == 0x50, "sizeof(DPPlayerRecord)");
static_assert(offsetof(DPPlayerRecord, szShortName) == 0x08, "offsetof(DPPlayerRecord, szShortName)");

#define CNetSessionDesc_Init RE_FUNC(void (__attribute__((thiscall)) *)(CNetSessionDesc *), 0x00405b50)
#define CDynArray_GetCountSafe RE_FUNC(int (__attribute__((thiscall)) *)(void *, CDynArray *), 0x00416060)
#define DPProviderArray_CopyByIndex RE_FUNC(int (__attribute__((thiscall)) *)(void *, CDynArray *, int, void *), 0x00416080)

typedef HCURSOR (__stdcall *IAT_SetCursor_t)(HCURSOR hCursor);
typedef HCURSOR (__stdcall *IAT_LoadCursorA_t)(HINSTANCE hInstance, LPCSTR lpCursorName);

#define g_IAT_SetCursor              SetCursor
#define g_IAT_LoadCursorA            LoadCursorA

#define CNetConnectionWizard_PopulateSessionTreeView RE_FUNC(int (__attribute__((thiscall)) *)(CNetConnectionWizard *), 0x00418b40)
// 0x005287c0 _beginthread thunk: call crt_beginthread directly (M124i bridge, crt_compat.h).

// 0x004183a0: __thiscall(CNetConnectionWizard *this_ptr, DPGameSessionList *pList1, DPGameSessionList *pList2), RET 0x8
// Compares two DPGameSessionList instances for equality.
int __attribute__((thiscall)) CNetConnectionWizard_AreSessionListsEqual(CNetConnectionWizard *this_ptr, DPGameSessionList *pList1, DPGameSessionList *pList2) {
    // 0x004183b8
    if (pList1 == NULL && pList2 == NULL) {
        return 1;
    }
    // 0x004183c6
    if (pList1 == NULL && pList2 != NULL) {
        return 0;
    }
    // 0x004183d6
    if (pList1 != NULL && pList2 == NULL) {
        return 0;
    }

    // 0x004183e9
    int count1 = DPGameSessionList_GetCount(this_ptr->m_pLobby, pList1);
    int count2 = DPGameSessionList_GetCount(this_ptr->m_pLobby, pList2);
    if (count1 != count2) {
        return 0;
    }

    // 0x00418414
    for (int i = 0; i < count1; ++i) {
        CNetSessionDesc desc1;
        CNetSessionDesc desc2;
        // 0x0041843a
        CNetSessionDesc_Init(&desc1);
        CNetSessionDesc_Init(&desc2);

        // 0x0041844f
        if (DPGameSessionList_GetSessionDesc(this_ptr->m_pLobby, pList1, i, &desc1) == 0 ||
            DPGameSessionList_GetSessionDesc(this_ptr->m_pLobby, pList2, i, &desc2) == 0) {
            // 0x00418625
            CNetSessionDesc_FreeStrings(&desc2);
            CNetSessionDesc_FreeStrings(&desc1);
            return 0;
        }

        // 0x00418480: compare guidInstance (16 bytes)
        if (memcmp(&desc2.guidInstance, &desc1.guidInstance, sizeof(GUID)) != 0) {
            CNetSessionDesc_FreeStrings(&desc2);
            CNetSessionDesc_FreeStrings(&desc1);
            return 0;
        }

        // 0x004184e3: compare lpszSessionNameA
        if (strcmp(desc1.lpszSessionNameA, desc2.lpszSessionNameA) != 0) {
            CNetSessionDesc_FreeStrings(&desc2);
            CNetSessionDesc_FreeStrings(&desc1);
            return 0;
        }

        // 0x00418523: pPlayerArray is at offset +0x50 (mpsetup.h names it dwReserved)
        CDynArray *pPlayers2 = *(CDynArray **)((uint8_t *)&desc2 + 0x50);
        CDynArray *pPlayers1 = *(CDynArray **)((uint8_t *)&desc1 + 0x50);
        int nPlayers2 = CDynArray_GetCountSafe(this_ptr->m_pLobby, pPlayers2);
        int nPlayers1 = CDynArray_GetCountSafe(this_ptr->m_pLobby, pPlayers1);
        if (nPlayers1 != nPlayers2) {
            CNetSessionDesc_FreeStrings(&desc2);
            CNetSessionDesc_FreeStrings(&desc1);
            return 0;
        }

        // 0x00418558
        int nPlayers = CDynArray_GetCountSafe(this_ptr->m_pLobby, pPlayers1);
        for (int j = 0; j < nPlayers; ++j) {
            DPPlayerRecord player1;
            DPPlayerRecord player2;
            // 0x00418571
            if (DPProviderArray_CopyByIndex(this_ptr->m_pLobby, pPlayers1, j, &player1) == 0 ||
                DPProviderArray_CopyByIndex(this_ptr->m_pLobby, pPlayers2, j, &player2) == 0) {
                CNetSessionDesc_FreeStrings(&desc2);
                CNetSessionDesc_FreeStrings(&desc1);
                return 0;
            }
            // 0x004185a5: compare player short names
            if (strcmp(player1.szShortName, player2.szShortName) != 0) {
                CNetSessionDesc_FreeStrings(&desc2);
                CNetSessionDesc_FreeStrings(&desc1);
                return 0;
            }
        }

        // 0x004185e9
        CNetSessionDesc_FreeStrings(&desc2);
        CNetSessionDesc_FreeStrings(&desc1);
    }

    // 0x00418613
    return 1;
}
RE_REPLACE_SIG(0x004183a0, CNetConnectionWizard_AreSessionListsEqual, "d3dapp.cpp", "81ec780100");

#undef CNetConnectionWizard_RefreshGameSessions

// 0x00418660: __thiscall(CNetConnectionWizard *this_ptr, HWND hDlg, int bSynchronous), RET 0x8. Refreshes game sessions synchronously or asynchronously and updates the TreeView.
void __attribute__((thiscall)) CNetConnectionWizard_RefreshGameSessions(CNetConnectionWizard *this_ptr, HWND hDlg, int bSynchronous) {
    // 0x00418660..0x0041866e: check synchronous mode
    if (bSynchronous != 0) {
        // 0x00418674: set wait cursor
        HCURSOR hWaitCur = g_IAT_LoadCursorA(NULL, (LPCSTR)0x7f02);
        HCURSOR hOldCur = g_IAT_SetCursor(hWaitCur);

        // 0x0041868b: check if enum is already in progress
        if (this_ptr->m_bEnumInProgress == 0) {
            this_ptr->m_bEnumComplete = 0;
            this_ptr->m_bEnumInProgress = 1;
            DPGameSessionList *pList = CDirectPlayLobby_EnumerateSessionsAndPlayers(this_ptr->m_pLobby, &this_ptr->m_guidApplication, 1, 0, 0);
            this_ptr->m_pNewSessionList = pList;
            HRESULT hr = g_LastDPlayError_5743fc;
            if (hr != 0 && hr == (HRESULT)0x88770118) {
                this_ptr->m_bCancelRequested = 1;
            }
            CDirectPlayLobby_SortEnumeratedSessionsAndPlayers(this_ptr->m_pLobby, pList, 0);
            this_ptr->m_bEnumInProgress = 0;
            this_ptr->m_bEnumComplete = 1;
        }

        // 0x004186e9: compare old and new session lists
        if (CNetConnectionWizard_AreSessionListsEqual(this_ptr, this_ptr->m_pSessionList, this_ptr->m_pNewSessionList) == 0) {
            DPGameSessionList_Destroy(this_ptr->m_pLobby, &this_ptr->m_pSessionList, 1);
            this_ptr->m_pSessionList = this_ptr->m_pNewSessionList;
            this_ptr->m_pNewSessionList = NULL;
            this_ptr->m_bEnumComplete = 0;
            CNetConnectionWizard_PopulateSessionTreeView(this_ptr);
            CNetConnectionWizard_UpdateWizardButtons(this_ptr, hDlg);
        }

        // 0x00418739: restore previous cursor
        g_IAT_SetCursor(hOldCur);
    } else {
        // 0x00418749: asynchronous mode
        if (this_ptr->m_bEnumComplete == 0) {
            // 0x00418818: initial background enumeration start
            if (this_ptr->m_bEnumInProgress != 0) {
                return;
            }
            if (this_ptr->m_bCancelRequested != 0) {
                return;
            }
            this_ptr->m_bEnumComplete = 0;
            this_ptr->m_bEnumInProgress = 1;
            if (crt_beginthread(CNetConnectionWizard_EnumSessionsWorkerThread, 0, this_ptr) == -1) {
                this_ptr->m_bEnumInProgress = 0;
                this_ptr->m_bEnumComplete = 1;
            }
            return;
        }

        // 0x0041875d: enum complete; check if another worker is busy
        if (this_ptr->m_bEnumInProgress != 0) {
            return;
        }

        // 0x00418765: update UI if session list changed
        if (CNetConnectionWizard_AreSessionListsEqual(this_ptr, this_ptr->m_pSessionList, this_ptr->m_pNewSessionList) == 0) {
            DPGameSessionList_Destroy(this_ptr->m_pLobby, &this_ptr->m_pSessionList, 1);
            this_ptr->m_pSessionList = this_ptr->m_pNewSessionList;
            this_ptr->m_pNewSessionList = NULL;
            CNetConnectionWizard_PopulateSessionTreeView(this_ptr);
            CNetConnectionWizard_UpdateWizardButtons(this_ptr, hDlg);
        }

        // 0x004187b4: check cancel status before kicking off next background enumeration
        if (this_ptr->m_bCancelRequested != 0) {
            goto post_cancel;
        }

        if (this_ptr->m_bEnumInProgress == 0) {
            this_ptr->m_bEnumComplete = 0;
            this_ptr->m_bEnumInProgress = 1;
            if (crt_beginthread(CNetConnectionWizard_EnumSessionsWorkerThread, 0, this_ptr) == -1) {
                this_ptr->m_bEnumInProgress = 0;
                this_ptr->m_bEnumComplete = 1;
            }
        }
    }

    // 0x004187f0: notify dialog if cancellation occurred
    if (this_ptr->m_bCancelRequested == 0) {
        return;
    }

post_cancel:
    // 0x004187f8: post NETUICANCEL message to dialog
    {
        UINT uCancelMsg = g_IAT_RegisterWindowMessageA((LPCSTR)0x00542198);
        g_IAT_PostMessageA(hDlg, uCancelMsg, 0, 0);
    }
}
RE_REPLACE_SIG(0x00418660, CNetConnectionWizard_RefreshGameSessions, "d3dapp.cpp", "8b44240853");

// ---- Batch 1 (P084i): 0x00418860, 0x00418ac0, 0x00418ae0 ----

// IAT Function Pointers
typedef int (__stdcall *IAT_ImageList_GetImageCount_t)(HIMAGELIST himl);
typedef HIMAGELIST (__stdcall *IAT_ImageList_Create_t)(int cx, int cy, UINT flags, int cInitial, int cGrow);
typedef int (__stdcall *IAT_ImageList_Add_t)(HIMAGELIST himl, HBITMAP hbmImage, HBITMAP hbmMask);
typedef HWND (__stdcall *IAT_SetFocus_t)(HWND hWnd);
typedef HWND (__stdcall *IAT_GetDlgItem_t)(HWND hDlg, int nIDDlgItem);
typedef LRESULT (__stdcall *IAT_SendMessageA_t)(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);
typedef BOOL (__stdcall *IAT_ShowWindow_t)(HWND hWnd, int nCmdShow);
typedef BOOL (__stdcall *IAT_EnableWindow_t)(HWND hWnd, BOOL bEnable);
typedef UINT (__stdcall *IAT_SetTimer_t)(HWND hWnd, UINT nIDEvent, UINT uElapse, TIMERPROC lpTimerFunc);
typedef HBITMAP (__stdcall *IAT_LoadBitmapA_t)(HINSTANCE hInstance, LPCSTR lpBitmapName);

// M127d-8 (standalone): slots 0x00600490/494/498 = COMCTL32.dll ImageList_GetImageCount /
// ImageList_Create / ImageList_Add (scratch/scan.py over original/strat.exe). <commctrl.h>
// (included at the top) declares the same WINAPI prototypes with the argument lists of the
// typedefs above, so in the exe build the macros name the API directly; the link then needs
// -lcomctl32 (HC8): _ImageList_GetImageCount@4, _ImageList_Create@20, _ImageList_Add@12
// (tools/mingw32/bin/nm libcomctl32.a).
#ifdef STRAT_STANDALONE
#define g_IAT_ImageList_GetImageCount ImageList_GetImageCount
#define g_IAT_ImageList_Create        ImageList_Create
#define g_IAT_ImageList_Add           ImageList_Add
#else
#ifndef g_IAT_ImageList_GetImageCount
#define g_IAT_ImageList_GetImageCount RE_GLOBAL(IAT_ImageList_GetImageCount_t, 0x00600490)
#endif
#ifndef g_IAT_ImageList_Create
#define g_IAT_ImageList_Create        RE_GLOBAL(IAT_ImageList_Create_t, 0x00600494)
#endif
#ifndef g_IAT_ImageList_Add
#define g_IAT_ImageList_Add           RE_GLOBAL(IAT_ImageList_Add_t, 0x00600498)
#endif
#endif
#ifndef g_IAT_SetFocus
#define g_IAT_SetFocus                SetFocus
#endif
#ifndef g_IAT_GetDlgItem
#define g_IAT_GetDlgItem              GetDlgItem
#endif
#ifndef g_IAT_SendMessageA
#define g_IAT_SendMessageA            SendMessageA
#endif
#ifndef g_IAT_ShowWindow
#define g_IAT_ShowWindow              ShowWindow
#endif
#ifndef g_IAT_EnableWindow
#define g_IAT_EnableWindow            EnableWindow
#endif
#ifndef g_IAT_SetTimer
#define g_IAT_SetTimer                SetTimer
#endif
#ifndef g_IAT_LoadBitmapA
#define g_IAT_LoadBitmapA             LoadBitmapA
#endif

#ifndef CDirectPlayLobby_InitializeProviderByName
#define CDirectPlayLobby_InitializeProviderByName RE_FUNC(int (__attribute__((thiscall)) *)(void *, CDynArray *, const char *, int, int), 0x00416200)
#endif
#ifndef CDirectPlayLobby_ReleaseDirectPlayInstance
#define CDirectPlayLobby_ReleaseDirectPlayInstance RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00416290)
#endif
#ifndef CNetConnectionWizard_ReportError
#define CNetConnectionWizard_ReportError RE_FUNC(void (__attribute__((thiscall)) *)(CNetConnectionWizard *, LPCSTR, HWND, UINT), 0x00419700)
#endif

// Forward declarations for functions defined in this unit
int __attribute__((thiscall)) CImageListWrapper_AddBitmap(HIMAGELIST *this_ptr, HBITMAP hbmImage, HBITMAP hbmMask);
int __attribute__((thiscall)) CImageListWrapper_LoadAndAddBitmap(HIMAGELIST *this_ptr, HINSTANCE hInstance, LPCSTR lpBitmapName, LPCSTR lpMaskName);

#undef CNetConnectionWizard_InitJoinGamePage

// 0x00418860: __thiscall(CNetConnectionWizard *this_ptr, HWND hDlg), RET 0x4. Initializes the Join Game wizard page, image list, TreeView, and refresh timer.
int __attribute__((thiscall)) CNetConnectionWizard_InitJoinGamePage(CNetConnectionWizard *this_ptr, HWND hDlg) {
    // 0x00418867: release old lobby instance
    CDirectPlayLobby_ReleaseDirectPlayInstance(this_ptr->m_pLobby);

    // 0x00418872..0x00418881: initialize selected provider
    int bInitOk = CDirectPlayLobby_InitializeProviderByName(
        this_ptr->m_pLobby,
        this_ptr->m_pProviderArray,
        this_ptr->m_selectedProvider.szName,
        0,
        0);

    if (bInitOk == 0) {
        // 0x0041888c..0x004188a1: report error to parent window
        HWND hParent = g_IAT_GetParent(hDlg);
        CNetConnectionWizard_ReportError(this_ptr, (LPCSTR)0x00542130, hParent, 0x10);
    } else {
        // 0x004188a8..0x004188b0: check if protocol is IPX or TCP
        this_ptr->m_bIsIPXorTCP = CNetConnectionWizard_IsDirectPlayProviderIPXorTCP(this_ptr, &this_ptr->m_selectedProvider);
    }

    if (bInitOk == 0) {
        return 0;
    }

    // 0x004188c4..0x004188ea: allocate HIMAGELIST wrapper slot and create image list (25x25, ILC_COLOR, initial 4, grow 4)
    HIMAGELIST *ppImgList = (HIMAGELIST *)Mem_Alloc(4);
    if (ppImgList != NULL) {
        *ppImgList = g_IAT_ImageList_Create(0x19, 0x19, 1, 4, 4);
    } else {
        ppImgList = NULL;
    }
    this_ptr->m_ppImageList = ppImgList;

    int bImagesOk;
    if (ppImgList == NULL) {
        bImagesOk = 0;
    } else {
        // 0x004188fb..0x00418949: load open game icon & mask
        HINSTANCE hInst = Strat_GetResourceModule(this_ptr->m_hInstance);
        HBITMAP hbmOpen = g_IAT_LoadBitmapA(hInst, (LPCSTR)0x005421e4);
        HBITMAP hbmOpenMask = g_IAT_LoadBitmapA(hInst, (LPCSTR)0x005421d4);
        if (hbmOpen != NULL && hbmOpenMask != NULL) {
            this_ptr->m_iOpenGameIcon = CImageListWrapper_AddBitmap(ppImgList, hbmOpen, hbmOpenMask);
        } else {
            this_ptr->m_iOpenGameIcon = -1;
        }

        // 0x00418955..0x00418966: load closed game icon
        this_ptr->m_iClosedGameIcon = CImageListWrapper_LoadAndAddBitmap(
            this_ptr->m_ppImageList,
            this_ptr->m_hInstance,
            (LPCSTR)0x005421b8,
            (LPCSTR)0x005421c4);

        // 0x0041896b..0x0041898d: load player icon
        this_ptr->m_iPlayerIcon = CImageListWrapper_LoadAndAddBitmap(
            this_ptr->m_ppImageList,
            this_ptr->m_hInstance,
            (LPCSTR)0x005421a4,
            (LPCSTR)0x005421ac);

        // 0x00418993..0x004189b2: verify that exactly 3 images are present in the list
        HIMAGELIST himl = *this_ptr->m_ppImageList;
        int count = (himl != NULL) ? g_IAT_ImageList_GetImageCount(himl) : 0;
        bImagesOk = (count == 3) ? 1 : 0;
    }

    if (bImagesOk == 0) {
        return 0;
    }

    // 0x004189c0..0x004189ef: configure edit box (limit text to 63 chars, set player name)
    HWND hEdit = g_IAT_GetDlgItem(hDlg, 0x3ef);
    g_IAT_SendMessageA(hEdit, 0xc5, 0x3f, 0);
    g_IAT_SendMessageA(hEdit, 0x0c, 0, (LPARAM)this_ptr->m_szPlayerName);

    // 0x004189f1..0x00418a1b: allocate HWND wrapper slot for TreeView
    HWND *ppTree = (HWND *)Mem_Alloc(4);
    if (ppTree != NULL) {
        *ppTree = g_IAT_GetDlgItem(hDlg, 0x3ea);
    } else {
        ppTree = NULL;
    }
    this_ptr->m_ppTreeView = ppTree;
    if (ppTree == NULL) {
        return 0;
    }

    // 0x00418a27..0x00418a3a: assign image list to TreeView (TVM_SETIMAGELIST, TVSIL_NORMAL = 0)
    g_IAT_SendMessageA(*ppTree, 0x1109, 0, (LPARAM)(*this_ptr->m_ppImageList));

    // 0x00418a47..0x00418a63: reset session enumeration state
    this_ptr->m_bCancelRequested = 0;
    this_ptr->m_pNewSessionList = NULL;
    this_ptr->m_pSessionList = NULL;
    this_ptr->m_bEnumComplete = 1;
    this_ptr->m_bEnumInProgress = 0;

    // 0x00418a69: synchronous refresh of game sessions
    CNetConnectionWizard_RefreshGameSessions(this_ptr, hDlg, 1);
    g_IAT_SetFocus(*this_ptr->m_ppTreeView);

    // 0x00418a7d..0x00418aa8: if IPX/TCP, enable auto-refresh timer (4000 ms) and hide the manual refresh button
    if (this_ptr->m_bIsIPXorTCP != 0) {
        g_IAT_SetTimer(hDlg, 1, 0xfa0, NULL);
        HWND hRefreshBtn = g_IAT_GetDlgItem(hDlg, 0x3f2);
        g_IAT_EnableWindow(hRefreshBtn, FALSE);
        g_IAT_ShowWindow(hRefreshBtn, 0);
    }

    return 1;
}
RE_REPLACE_SIG(0x00418860, CNetConnectionWizard_InitJoinGamePage, "d3dapp.cpp", "515355568b");

// 0x00418ac0: __thiscall(HIMAGELIST *this_ptr, HBITMAP hbmImage, HBITMAP hbmMask), RET 0x8. Adds a bitmap and mask to the wrapped HIMAGELIST.
int __attribute__((thiscall)) CImageListWrapper_AddBitmap(HIMAGELIST *this_ptr, HBITMAP hbmImage, HBITMAP hbmMask) {
    // 0x00418ac0..0x00418ad7: if wrapped handle non-null, delegate to ImageList_Add
    if (*this_ptr != NULL) {
        return g_IAT_ImageList_Add(*this_ptr, hbmImage, hbmMask);
    }
    // 0x00418ada: otherwise return -1
    return -1;
}
RE_REPLACE_SIG(0x00418ac0, CImageListWrapper_AddBitmap, "d3dapp.cpp", "8b0185c074");

// 0x00418ae0: __thiscall(HIMAGELIST *this_ptr, HINSTANCE hInstance, LPCSTR lpBitmapName, LPCSTR lpMaskName), RET 0xc. Loads bitmap and mask resources and adds them to the wrapped HIMAGELIST.
int __attribute__((thiscall)) CImageListWrapper_LoadAndAddBitmap(HIMAGELIST *this_ptr, HINSTANCE hInstance, LPCSTR lpBitmapName, LPCSTR lpMaskName) {
    HINSTANCE hResInst = Strat_GetResourceModule(hInstance);
    // 0x00418ae0..0x00418aff: load bitmap resource
    HBITMAP hbmImage = g_IAT_LoadBitmapA(hResInst, lpBitmapName);
    // 0x00418b01..0x00418b0d: optionally load mask resource
    HBITMAP hbmMask = (lpMaskName != NULL) ? g_IAT_LoadBitmapA(hResInst, lpMaskName) : NULL;

    // 0x00418b0d..0x00418b26: require valid image, valid mask (if specified), and valid wrapped HIMAGELIST
    if (hbmImage != NULL && (lpMaskName == NULL || hbmMask != NULL) && *this_ptr != NULL) {
        return g_IAT_ImageList_Add(*this_ptr, hbmImage, hbmMask);
    }
    // 0x00418b37: otherwise return -1
    return -1;
}
RE_REPLACE_SIG(0x00418ae0, CImageListWrapper_LoadAndAddBitmap, "d3dapp.cpp", "518b44240c");

// ---- Batch 2 (P084j): 0x00418b40, 0x00418e10 ----

#ifndef g_IAT_SendDlgItemMessageA
typedef LRESULT (__stdcall *IAT_SendDlgItemMessageA_t)(HWND hDlg, int nIDDlgItem, UINT Msg, WPARAM wParam, LPARAM lParam);
#define g_IAT_SendDlgItemMessageA     SendDlgItemMessageA
#endif

#ifndef CNetSessionDesc_Init
#define CNetSessionDesc_Init RE_FUNC(void (__attribute__((thiscall)) *)(CNetSessionDesc *), 0x00405b50)
#endif
#ifndef CNetSessionDesc_FreeStrings
#define CNetSessionDesc_FreeStrings RE_FUNC(void (__attribute__((thiscall)) *)(CNetSessionDesc *), 0x00405c50)
#endif
#ifndef CDynArray_GetCountSafe
#define CDynArray_GetCountSafe RE_FUNC(int (__attribute__((thiscall)) *)(void *, CDynArray *), 0x00416060)
#endif
#ifndef DPProviderArray_CopyByIndex
#define DPProviderArray_CopyByIndex RE_FUNC(int (__attribute__((thiscall)) *)(void *, CDynArray *, int, void *), 0x00416080)
#endif
#ifndef DPGameSessionList_GetCount
#define DPGameSessionList_GetCount RE_FUNC(int (__attribute__((thiscall)) *)(void *, DPGameSessionList *), 0x00416910)
#endif
#ifndef DPGameSessionList_GetSessionDesc
#define DPGameSessionList_GetSessionDesc RE_FUNC(int (__attribute__((thiscall)) *)(void *, DPGameSessionList *, int, CNetSessionDesc *), 0x00416930)
#endif
#ifndef CNetConnectionWizard_SaveTreeViewSelection
#define CNetConnectionWizard_SaveTreeViewSelection RE_FUNC(int (__attribute__((thiscall)) *)(CNetConnectionWizard *), 0x00419150)
#endif
#ifndef CNetConnectionWizard_RestoreTreeViewSelection
#define CNetConnectionWizard_RestoreTreeViewSelection RE_FUNC(int (__attribute__((thiscall)) *)(CNetConnectionWizard *), 0x00419290)
#endif

#undef CNetConnectionWizard_PopulateSessionTreeView

// 0x00418b40: __thiscall(CNetConnectionWizard *this_ptr), RET 0. Rebuilds the TreeView of sessions and players while preserving selection.
int __attribute__((thiscall)) CNetConnectionWizard_PopulateSessionTreeView(CNetConnectionWizard *this_ptr) {
    // 0x00418b49: save current selection
    CNetConnectionWizard_SaveTreeViewSelection(this_ptr);

    // 0x00418b4e - 0x00418b63: SendMessageA(*m_ppTreeView, TVM_DELETEITEM, 0, TVI_ROOT)
    g_IAT_SendMessageA(*this_ptr->m_ppTreeView, 0x1101, 0, (LPARAM)0xffff0000u);

    HTREEITEM hPrevSession = (HTREEITEM)0xffff0001u;
    if (this_ptr->m_pSessionList != NULL) {
        // 0x00418b7f - 0x00418b83
        int nSessions = DPGameSessionList_GetCount(this_ptr->m_pLobby, this_ptr->m_pSessionList);
        for (int i = 0; i < nSessions; ++i) {
            CNetSessionDesc desc;
            // 0x00418b9f
            CNetSessionDesc_Init(&desc);
            // 0x00418ba8 - 0x00418bbc
            DPGameSessionList_GetSessionDesc(this_ptr->m_pLobby, this_ptr->m_pSessionList, i, &desc);

            int iIcon;
            // 0x00418bc1 - 0x00418bd1: check dwCurrentPlayers == dwMaxPlayers
            if (desc.dwCurrentPlayers == desc.dwMaxPlayers) {
                iIcon = this_ptr->m_iClosedGameIcon;
            } else {
                // 0x00418bd7: desc + 0x50 is pPlayerArray (dwReserved in mpsetup.h)
                CDynArray *pPlayers = *(CDynArray **)((uint8_t *)&desc + 0x50);
                int nPlayers = (pPlayers != NULL) ? CDynArray_GetCountSafe(this_ptr->m_pLobby, pPlayers) : 0;
                bool bLocked = false;
                for (int j = 0; j < nPlayers; ++j) {
                    DPPlayerRecord playerRec;
                    if (DPProviderArray_CopyByIndex(this_ptr->m_pLobby, pPlayers, j, &playerRec) != 0 && playerRec.bIsGroup != 0) {
                        // 0x00418c20 - 0x00418c55: inline string comparison against string at 0x005421f0
                        if (strcmp(playerRec.szShortName, kStr_5421f0) == 0) {
                            bLocked = true;
                            break;
                        }
                    }
                }
                iIcon = bLocked ? this_ptr->m_iClosedGameIcon : this_ptr->m_iOpenGameIcon;
            }

            // 0x00418c68 - 0x00418cd4: insert session item
            TVINSERTSTRUCTA tvis;
            memset(&tvis, 0, sizeof(tvis));
            tvis.hParent = (HTREEITEM)0xffff0000u;
            tvis.hInsertAfter = hPrevSession;
            tvis.item.mask = 0x2f;
            tvis.item.state = 2;
            tvis.item.pszText = desc.lpszSessionNameA;
            tvis.item.iImage = iIcon;
            tvis.item.iSelectedImage = iIcon;
            tvis.item.lParam = i;

            hPrevSession = (HTREEITEM)g_IAT_SendMessageA(*this_ptr->m_ppTreeView, 0x1100, 0, (LPARAM)&tvis);

            // 0x00418cdc - 0x00418d0b: insert player child items
            CDynArray *pPlayers = *(CDynArray **)((uint8_t *)&desc + 0x50);
            int nPlayers = (pPlayers != NULL) ? CDynArray_GetCountSafe(this_ptr->m_pLobby, pPlayers) : 0;
            HTREEITEM hPrevPlayer = (HTREEITEM)0xffff0001u;
            for (int j = 0; j < nPlayers; ++j) {
                DPPlayerRecord playerRec;
                if (DPProviderArray_CopyByIndex(this_ptr->m_pLobby, pPlayers, j, &playerRec) != 0 && playerRec.bIsGroup == 0) {
                    TVINSERTSTRUCTA childTvis;
                    memset(&childTvis, 0, sizeof(childTvis));
                    childTvis.hParent = hPrevSession;
                    childTvis.hInsertAfter = hPrevPlayer;
                    childTvis.item.mask = 0x27;
                    childTvis.item.pszText = playerRec.szShortName;
                    childTvis.item.iImage = this_ptr->m_iPlayerIcon;
                    childTvis.item.iSelectedImage = this_ptr->m_iPlayerIcon;
                    childTvis.item.lParam = -1;

                    hPrevPlayer = (HTREEITEM)g_IAT_SendMessageA(*this_ptr->m_ppTreeView, 0x1100, 0, (LPARAM)&childTvis);
                }
            }

            // 0x00418db2 - 0x00418dc3: expand session item
            g_IAT_SendMessageA(*this_ptr->m_ppTreeView, 0x1102, 2, (LPARAM)hPrevSession);
            // 0x00418dc9 - 0x00418dcd: free session desc strings
            CNetSessionDesc_FreeStrings(&desc);
        }

        // 0x00418dea - 0x00418dec: restore selection
        CNetConnectionWizard_RestoreTreeViewSelection(this_ptr);
    }

    return 1;
}
RE_REPLACE_SIG(0x00418b40, CNetConnectionWizard_PopulateSessionTreeView, "d3dapp.cpp", "81ecb80100");

#undef CNetConnectionWizard_UpdateWizardButtons

// 0x00418e10: __thiscall(CNetConnectionWizard *this_ptr, HWND hDlg), RET 0x4. Updates the wizard Back/Finish buttons based on selection and player name.
void __attribute__((thiscall)) CNetConnectionWizard_UpdateWizardButtons(CNetConnectionWizard *this_ptr, HWND hDlg) {
    int bCanFinish = 0;
    // 0x00418e18 - 0x00418e29: check m_ppTreeView != NULL
    if (this_ptr->m_ppTreeView != NULL) {
        // 0x00418e31 - 0x00418e47: TVM_GETNEXTITEM (TVGN_CARET)
        HTREEITEM hSel = (HTREEITEM)g_IAT_SendMessageA(*this_ptr->m_ppTreeView, 0x110a, 9, 0);
        if (hSel != NULL) {
            TVITEMA item;
            memset(&item, 0, sizeof(item));
            item.mask = 4; // TVIF_PARAM
            item.hItem = hSel;
            // 0x00418e53 - 0x00418e7c: TVM_GETITEMA
            if (g_IAT_SendMessageA(*this_ptr->m_ppTreeView, 0x110c, 0, (LPARAM)&item) != 0) {
                // 0x00418e80 - 0x00418e9a: if lParam == -1 (player item), get parent session item
                if (item.lParam == -1) {
                    hSel = (HTREEITEM)g_IAT_SendMessageA(*this_ptr->m_ppTreeView, 0x110a, 3, (LPARAM)hSel);
                }
                if (hSel != NULL) {
                    memset(&item, 0, sizeof(item));
                    item.mask = 2; // TVIF_IMAGE
                    item.hItem = hSel;
                    // 0x00418ea0 - 0x00418ed2: TVM_GETITEMA
                    if (g_IAT_SendMessageA(*this_ptr->m_ppTreeView, 0x110c, 0, (LPARAM)&item) != 0) {
                        // 0x00418ed4 - 0x00418ee2: can finish if icon is not closed game
                        if (item.iImage != this_ptr->m_iClosedGameIcon) {
                            bCanFinish = 1;
                        }
                    }
                }
            }
        }
    }

    // 0x00418ef2 - 0x00418f0f: verify player name edit control (0x3ef) has length > 0
    if (bCanFinish != 0) {
        if ((int)g_IAT_SendDlgItemMessageA(hDlg, 0x3ef, 0xc1, 0, 0) <= 0) {
            bCanFinish = 0;
        }
    }

    // 0x00418f17 - 0x00418f34: post PSM_SETWIZBUTTONS to parent dialog
    LPARAM wizFlags = (bCanFinish != 0) ? 5 : 9;
    HWND hParent = g_IAT_GetParent(hDlg);
    g_IAT_PostMessageA(hParent, 0x470, 0, wizFlags);
}
RE_REPLACE_SIG(0x00418e10, CNetConnectionWizard_UpdateWizardButtons, "d3dapp.cpp", "83ec2c538b");

typedef void (__stdcall *IAT_Sleep_t)(DWORD dwMilliseconds);
typedef int (__stdcall *IAT_MessageBoxA_t)(HWND hWnd, LPCSTR lpText, LPCSTR lpCaption, UINT uType);
typedef BOOL (__stdcall *IAT_KillTimer_t)(HWND hWnd, UINT_PTR uIDEvent);

#ifndef g_IAT_Sleep
#define g_IAT_Sleep Sleep
#endif
#ifndef g_IAT_MessageBoxA
#define g_IAT_MessageBoxA MessageBoxA
#endif
#ifndef g_IAT_KillTimer
#define g_IAT_KillTimer KillTimer
#endif

#undef CNetConnectionWizard_CleanupOrFinishJoinGame

// 0x00418f50: __thiscall(CNetConnectionWizard *this_ptr, HWND hDlg, int bJoin), RET 0x8. Joins the selected session if bJoin != 0 and cleans up Join Game page resources.
int __attribute__((thiscall)) CNetConnectionWizard_CleanupOrFinishJoinGame(CNetConnectionWizard *this_ptr, HWND hDlg, int bJoin) {
    if (bJoin != 0) {
        // 0x00418f65: TVM_GETNEXTITEM (0x110a), TVGN_CARET (9)
        HTREEITEM hSel = (HTREEITEM)g_IAT_SendMessageA(*this_ptr->m_ppTreeView, 0x110a, 9, 0);
        if (hSel == NULL) {
            return 0;
        }

        // 0x00418f89: TVM_GETITEMA (0x110c), TVIF_PARAM (4)
        TVITEMA item;
        memset(&item, 0, sizeof(item));
        item.mask = 4;
        item.hItem = hSel;
        if (g_IAT_SendMessageA(*this_ptr->m_ppTreeView, 0x110c, 0, (LPARAM)&item) == 0) {
            return 0;
        }

        // 0x00418fc4: if item.lParam == -1, get parent item
        if (item.lParam == -1) {
            // 0x00418fc9: TVM_GETNEXTITEM (0x110a), TVGN_PARENT (3)
            HTREEITEM hParent = (HTREEITEM)g_IAT_SendMessageA(*this_ptr->m_ppTreeView, 0x110a, 3, (LPARAM)hSel);
            if (hParent == NULL) {
                return 0;
            }
            memset(&item, 0, sizeof(item));
            item.mask = 4;
            item.hItem = hParent;
            if (g_IAT_SendMessageA(*this_ptr->m_ppTreeView, 0x110c, 0, (LPARAM)&item) == 0) {
                return 0;
            }
        }

        // 0x0041901d: join session
        void *pSession = CNetProviderFactory_JoinGameSession(
            this_ptr->m_pLobby,
            this_ptr->m_pSessionList,
            (int)item.lParam,
            this_ptr->m_szPlayerName,
            this_ptr->m_szPlayerName);
        this_ptr->m_pResultSession = pSession;

        if (pSession == NULL) {
            // 0x00419039
            HWND hParentWnd = g_IAT_GetParent(hDlg);
            if (this_ptr->m_pfnErrorCallback != NULL) {
                // 0x0041904b
                this_ptr->m_pfnErrorCallback(kStr_5421f8, 0x10);
                return 0;
            }
            // 0x00419063: "Cannot connect to game.", "Network Error"
            g_IAT_MessageBoxA(hParentWnd, (LPCSTR)0x005421f8, (LPCSTR)0x00542120, 0x10);
            return 0;
        }

        // 0x00419082: WM_GETTEXT (0xd), cchTextMax = 0x3f (63)
        g_IAT_SendDlgItemMessageA(hDlg, 0x3ef, 0x0d, 0x3f, (LPARAM)this_ptr->m_szPlayerName);
    }

    // 0x00419097
    DPGameSessionList_Destroy(this_ptr->m_pLobby, &this_ptr->m_pSessionList, 1);

    // 0x004190a8
    while (*(volatile int *)&this_ptr->m_bEnumInProgress != 0) {
        g_IAT_Sleep(0x32);
    }

    // 0x004190c6
    if (this_ptr->m_pNewSessionList != NULL) {
        DPGameSessionList_Destroy(this_ptr->m_pLobby, &this_ptr->m_pNewSessionList, 1);
    }

    // 0x004190e3
    if (this_ptr->m_bIsIPXorTCP != 0) {
        g_IAT_KillTimer(hDlg, 1);
    }

    // 0x004190f8
    if (bJoin == 0) {
        CDirectPlayLobby_ReleaseDirectPlayInstance(this_ptr->m_pLobby);
    }

    // 0x00419106
    if (this_ptr->m_ppTreeView != NULL) {
        Mem_Free(this_ptr->m_ppTreeView);
    }
    this_ptr->m_ppTreeView = NULL;

    // 0x00419119
    if (this_ptr->m_ppImageList != NULL) {
        Mem_Free(this_ptr->m_ppImageList);
    }
    this_ptr->m_ppImageList = NULL;

    return 1;
}
RE_REPLACE_SIG(0x00418f50, CNetConnectionWizard_CleanupOrFinishJoinGame, "d3dapp.cpp", "8b44240883");

#undef CNetConnectionWizard_SaveTreeViewSelection

// 0x00419150: __thiscall(CNetConnectionWizard *this_ptr), RET 0. Saves the currently selected session/player text from the TreeView.
int __attribute__((thiscall)) CNetConnectionWizard_SaveTreeViewSelection(CNetConnectionWizard *this_ptr) {
    // 0x0041915d: TVM_GETNEXTITEM (0x110a), TVGN_CARET (9)
    HTREEITEM hSel = (HTREEITEM)g_IAT_SendMessageA(*this_ptr->m_ppTreeView, 0x110a, 9, 0);
    if (hSel == NULL) {
        // 0x00419277
        this_ptr->m_nSavedSelectionIndex = 0;
        return 1;
    }

    // 0x0041917d: TVM_GETITEMA (0x110c), TVIF_PARAM (4)
    TVITEMA item;
    memset(&item, 0, sizeof(item));
    item.mask = 4;
    item.hItem = hSel;
    if (g_IAT_SendMessageA(*this_ptr->m_ppTreeView, 0x110c, 0, (LPARAM)&item) == 0) {
        // 0x00419271
        hSel = NULL;
    } else {
        // 0x004191b4
        this_ptr->m_nSavedSelectionIndex = (int)item.lParam;
        memset(&item, 0, sizeof(item));
        this_ptr->m_szSavedItemText[0] = '\0';
        item.mask = 1; // TVIF_TEXT
        item.hItem = hSel;
        item.pszText = this_ptr->m_szSavedItemText;
        item.cchTextMax = 0x7f;
        if (g_IAT_SendMessageA(*this_ptr->m_ppTreeView, 0x110c, 0, (LPARAM)&item) == 0) {
            // 0x00419271
            hSel = NULL;
        } else if (this_ptr->m_nSavedSelectionIndex == -1) {
            // 0x00419207: if selection is a player (index == -1), get parent session item
            // 0x00419210: TVM_GETNEXTITEM (0x110a), TVGN_PARENT (3)
            hSel = (HTREEITEM)g_IAT_SendMessageA(*this_ptr->m_ppTreeView, 0x110a, 3, (LPARAM)hSel);
            this_ptr->m_szSavedParentText[0] = '\0';
            if (hSel != NULL) {
                memset(&item, 0, sizeof(item));
                item.mask = 1; // TVIF_TEXT
                item.hItem = hSel;
                item.pszText = this_ptr->m_szSavedParentText;
                item.cchTextMax = 0x7f;
                if (g_IAT_SendMessageA(*this_ptr->m_ppTreeView, 0x110c, 0, (LPARAM)&item) == 0) {
                    // 0x00419271
                    hSel = NULL;
                }
            } else {
                hSel = NULL;
            }
        }
    }

    // 0x00419273
    if (hSel == NULL) {
        // 0x00419277
        this_ptr->m_nSavedSelectionIndex = 0;
    }
    return 1;
}
RE_REPLACE_SIG(0x00419150, CNetConnectionWizard_SaveTreeViewSelection, "d3dapp.cpp", "83ec28538b");

typedef BOOL (__stdcall *IAT_GetWindowRect_t)(HWND hWnd, LPRECT lpRect);
typedef BOOL (__stdcall *IAT_SetWindowPos_t)(HWND hWnd, HWND hWndInsertAfter, int X, int Y, int cx, int cy, UINT uFlags);
typedef int (__stdcall *IAT_GetSystemMetrics_t)(int nIndex);

#ifndef g_IAT_GetWindowRect
#define g_IAT_GetWindowRect           GetWindowRect
#endif
#ifndef g_IAT_SetWindowPos
#define g_IAT_SetWindowPos            SetWindowPos
#endif
#ifndef g_IAT_GetSystemMetrics
#define g_IAT_GetSystemMetrics        GetSystemMetrics
#endif

#undef CNetConnectionWizard_RestoreTreeViewSelection

// 0x00419290: __thiscall(CNetConnectionWizard *this_ptr), RET 0. Restores the previously selected session or player node in the TreeView.
int __attribute__((thiscall)) CNetConnectionWizard_RestoreTreeViewSelection(CNetConnectionWizard *this_ptr) {
    HTREEITEM hFound = NULL;

    // 0x004192a2: if saved index >= 0, search top-level items for m_szSavedItemText
    if (this_ptr->m_nSavedSelectionIndex >= 0) {
        for (HTREEITEM hItem = (HTREEITEM)g_IAT_SendMessageA(*this_ptr->m_ppTreeView, 0x110a, 5, 0); // TVGN_ROOT
             hItem != NULL;
             hItem = (HTREEITEM)g_IAT_SendMessageA(*this_ptr->m_ppTreeView, 0x110a, 6, (LPARAM)hItem)) { // TVGN_NEXT
            if (hFound != NULL) {
                break;
            }
            TVITEMA itemParam;
            memset(&itemParam, 0, sizeof(itemParam));
            itemParam.mask = 4; // TVIF_PARAM
            itemParam.hItem = hItem;
            if (g_IAT_SendMessageA(*this_ptr->m_ppTreeView, 0x110c, 0, (LPARAM)&itemParam) != 0 && (int)itemParam.lParam >= 0) {
                TVITEMA itemText;
                char szBuf[128];
                memset(&itemText, 0, sizeof(itemText));
                szBuf[0] = '\0';
                itemText.mask = 1; // TVIF_TEXT
                itemText.hItem = hItem;
                itemText.pszText = szBuf;
                itemText.cchTextMax = 0x7f;
                if (g_IAT_SendMessageA(*this_ptr->m_ppTreeView, 0x110c, 0, (LPARAM)&itemText) != 0) {
                    if (strcmp(szBuf, this_ptr->m_szSavedItemText) == 0) {
                        hFound = hItem;
                    }
                }
            }
        }
    }

    // 0x004193df: if saved index == -1, search children of parent matching m_szSavedParentText
    if (this_ptr->m_nSavedSelectionIndex == -1) {
        for (HTREEITEM hItem = (HTREEITEM)g_IAT_SendMessageA(*this_ptr->m_ppTreeView, 0x110a, 5, 0); // TVGN_ROOT
             hItem != NULL;
             hItem = (HTREEITEM)g_IAT_SendMessageA(*this_ptr->m_ppTreeView, 0x110a, 6, (LPARAM)hItem)) { // TVGN_NEXT
            if (hFound != NULL) {
                goto select_item;
            }
            TVITEMA itemParam;
            memset(&itemParam, 0, sizeof(itemParam));
            itemParam.mask = 4; // TVIF_PARAM
            itemParam.hItem = hItem;
            if (g_IAT_SendMessageA(*this_ptr->m_ppTreeView, 0x110c, 0, (LPARAM)&itemParam) != 0 && (int)itemParam.lParam >= 0) {
                TVITEMA itemText;
                char szBuf[128];
                memset(&itemText, 0, sizeof(itemText));
                szBuf[0] = '\0';
                itemText.mask = 1; // TVIF_TEXT
                itemText.hItem = hItem;
                itemText.pszText = szBuf;
                itemText.cchTextMax = 0x7f;
                if (g_IAT_SendMessageA(*this_ptr->m_ppTreeView, 0x110c, 0, (LPARAM)&itemText) != 0) {
                    if (strcmp(szBuf, this_ptr->m_szSavedParentText) == 0) {
                        // review 1126 #14: 0x0041950e MOV [ESP+0x1c],EBP stores the SESSION node
                        // into hFound before the child scan (the child loop only gates on the
                        // separate hFoundChild cell, [ESP+0x18] zeroed at 0041951b); a matching
                        // child overwrites hFound at the loop exit (004195ea). Without this store
                        // a matched session node with no matching child stayed NULL.
                        hFound = hItem;
                        HTREEITEM hChild = (HTREEITEM)g_IAT_SendMessageA(*this_ptr->m_ppTreeView, 0x110a, 4, (LPARAM)hItem); // TVGN_CHILD
                        HTREEITEM hFoundChild = NULL;
                        for (; hChild != NULL; hChild = (HTREEITEM)g_IAT_SendMessageA(*this_ptr->m_ppTreeView, 0x110a, 1, (LPARAM)hChild)) { // TVGN_NEXT
                            if (hFoundChild != NULL) {
                                break;
                            }
                            char szChildBuf[128];
                            szChildBuf[0] = '\0';
                            TVITEMA childItem;
                            memset(&childItem, 0, sizeof(childItem));
                            childItem.mask = 1; // TVIF_TEXT
                            childItem.hItem = hChild;
                            childItem.pszText = szChildBuf;
                            childItem.cchTextMax = 0x7f;
                            if (g_IAT_SendMessageA(*this_ptr->m_ppTreeView, 0x110c, 0, (LPARAM)&childItem) != 0) {
                                if (strcmp(szChildBuf, this_ptr->m_szSavedItemText) == 0) {
                                    hFoundChild = hChild;
                                }
                            }
                        }
                        if (hFoundChild != NULL) {
                            hFound = hFoundChild;
                        }
                    }
                }
            }
        }
    }

    // 0x00419611: default fallback to root node
    if (hFound == NULL) {
        HTREEITEM hFirst = (HTREEITEM)g_IAT_SendMessageA(*this_ptr->m_ppTreeView, 0x110a, 5, 0); // TVGN_ROOT
        if (hFirst != NULL) {
            hFound = hFirst;
        }
    }

select_item:
    // 0x00419635: TVM_SELECTITEM with TVGN_CARET
    g_IAT_SendMessageA(*this_ptr->m_ppTreeView, 0x110b, 9, (LPARAM)hFound);
    return (hFound != NULL) ? 1 : 0;
}
RE_REPLACE_SIG(0x00419290, CNetConnectionWizard_RestoreTreeViewSelection, "d3dapp.cpp", "81ec840100");

// 0x00419660: __thiscall(HWND this_hwnd), RET 0. Centers the window relative to its parent or primary screen.
void __attribute__((thiscall)) CWnd_CenterWindowOnParent(HWND this_hwnd) {
    RECT rcParent;
    RECT rcWnd;
    HWND hParent = g_IAT_GetParent(this_hwnd);
    if (hParent != NULL) {
        // 0x00419679
        g_IAT_GetWindowRect(hParent, &rcParent);
    } else {
        // 0x00419683
        rcParent.left = 0;
        rcParent.top = 0;
        rcParent.right = g_IAT_GetSystemMetrics(0); // SM_CXSCREEN
        rcParent.bottom = g_IAT_GetSystemMetrics(1); // SM_CYSCREEN
    }
    // 0x004196a9
    g_IAT_GetWindowRect(this_hwnd, &rcWnd);

    // 0x004196b1..0x004196ec: (parentDim - wndDim) / 2
    int x = (rcWnd.left - rcParent.left - rcWnd.right + rcParent.right) / 2;
    int y = (rcWnd.top - rcParent.top - rcWnd.bottom + rcParent.bottom) / 2;
    // 0x004196f2: SWP_NOSIZE | SWP_NOZORDER = 5
    g_IAT_SetWindowPos(this_hwnd, NULL, x, y, 0, 0, 5);
}
RE_REPLACE_SIG(0x00419660, CWnd_CenterWindowOnParent, "d3dapp.cpp", "83ec205356");

#undef CNetConnectionWizard_ReportError

// 0x00419700: __thiscall(CNetConnectionWizard *this_ptr, LPCSTR lpText, HWND hWnd, UINT uType), RET 0xc. Reports a network error via custom callback or MessageBoxA.
void __attribute__((thiscall)) CNetConnectionWizard_ReportError(CNetConnectionWizard *this_ptr, LPCSTR lpText, HWND hWnd, UINT uType) {
    if (this_ptr->m_pfnErrorCallback != NULL) {
        // 0x00419707
        this_ptr->m_pfnErrorCallback(lpText, uType);
        return;
    }
    // 0x00419714: title at 0x00542120 is "Network Error"
    g_IAT_MessageBoxA(hWnd, lpText, (LPCSTR)0x00542120, uType);
}
RE_REPLACE_SIG(0x00419700, CNetConnectionWizard_ReportError, "d3dapp.cpp", "8b416c85c0");

// ---------------------------------------------------------------------------
// Milestone I98: P085a (0x004198e0, 0x004199f0, 0x00419aa0, 0x00419bd0)
// ---------------------------------------------------------------------------

struct SSlabBlockArray {
    void **ppBlocks;        // +0x00
    int32_t nCount;         // +0x04
    int32_t nGrowStep;      // +0x08
    int32_t nCapacity;      // +0x0c
    int32_t nInitialCap;    // +0x10
    int32_t unk_14;         // +0x14
};
static_assert(sizeof(SSlabBlockArray) == 0x18, "SSlabBlockArray size");
static_assert(offsetof(SSlabBlockArray, ppBlocks) == 0x00, "SSlabBlockArray::ppBlocks");
static_assert(offsetof(SSlabBlockArray, nCount) == 0x04, "SSlabBlockArray::nCount");
static_assert(offsetof(SSlabBlockArray, nGrowStep) == 0x08, "SSlabBlockArray::nGrowStep");
static_assert(offsetof(SSlabBlockArray, nCapacity) == 0x0c, "SSlabBlockArray::nCapacity");
static_assert(offsetof(SSlabBlockArray, nInitialCap) == 0x10, "SSlabBlockArray::nInitialCap");
static_assert(offsetof(SSlabBlockArray, unk_14) == 0x14, "SSlabBlockArray::unk_14");

// SNetPacketNode (with its pack(1) pair), CNetMessageQueueEntry and
// CNetMessageQueueMap: ONE definition each in src/game/shared_structs.h
// (H2, session 186). SSlabBlockArray (above, this TU) is only pointed to by
// CNetMessageQueueMap and is forward-declared there.

#ifndef CRT_malloc
#define CRT_malloc crt_malloc  // M124i bridge (was RE_FUNC at 0x005230f0)
#endif
#ifndef Mem_Free
#define Mem_Free crt_free  // M124i bridge (was RE_FUNC at 0x00523220)
#endif
#ifndef CNetTransformBST_FreeSubtreeToPool
#define CNetTransformBST_FreeSubtreeToPool RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *), 0x00406a90)
#endif
#ifndef Net_MsgEntryScalarDtor
#define Net_MsgEntryScalarDtor RE_FUNC(void *(__attribute__((thiscall)) *)(void *, uint8_t), 0x00419cb0)
#endif
void __attribute__((thiscall)) CFreeListPool_ReturnNode(void **ppFreeHead, void *pNode);

// 0x004198e0: __thiscall(CNetMessageQueueMap *this_ptr, void *pOwner), RET 0x4. Initializes CNetMessageQueueMap (0x28 bytes) with two slab-backed pools and a 512-bucket hash table.
CNetMessageQueueMap * __attribute__((thiscall)) CNetMessageQueueMap_Ctor(CNetMessageQueueMap *this_ptr, void *pOwner) {
    this_ptr->pOwner = pOwner;
    this_ptr->uEntryBlockCap = 0x80;
    this_ptr->pFreeEntryHead = NULL;

    SSlabBlockArray *pEntrySlabs = (SSlabBlockArray *)CRT_malloc(sizeof(SSlabBlockArray));
    if (pEntrySlabs == NULL) {
        pEntrySlabs = NULL;
    } else {
        void **ppBlocks = (void **)CRT_malloc(0x20);
        pEntrySlabs->ppBlocks = ppBlocks;
        if (ppBlocks == NULL) {
            Mem_Free(pEntrySlabs);
            pEntrySlabs = NULL;
        } else {
            pEntrySlabs->nCount = 0;
            pEntrySlabs->nGrowStep = 4;
            pEntrySlabs->nCapacity = 8;
            pEntrySlabs->nInitialCap = 4;
            pEntrySlabs->unk_14 = 0;
        }
    }
    this_ptr->pEntrySlabs = pEntrySlabs;

    this_ptr->uPacketBlockCap = 0x80;
    this_ptr->pFreePacketHead = NULL;

    SSlabBlockArray *pPacketSlabs = (SSlabBlockArray *)CRT_malloc(sizeof(SSlabBlockArray));
    if (pPacketSlabs == NULL) {
        pPacketSlabs = NULL;
    } else {
        void **ppBlocks = (void **)CRT_malloc(0x20);
        pPacketSlabs->ppBlocks = ppBlocks;
        if (ppBlocks == NULL) {
            Mem_Free(pPacketSlabs);
            pPacketSlabs = NULL;
        } else {
            pPacketSlabs->nCount = 0;
            pPacketSlabs->nGrowStep = 4;
            pPacketSlabs->nCapacity = 8;
            pPacketSlabs->nInitialCap = 4;
            pPacketSlabs->unk_14 = 0;
        }
    }
    int32_t nBuckets = 0x200;
    this_ptr->pPacketSlabs = pPacketSlabs;
    this_ptr->uBucketCount = (uint32_t)nBuckets;

    CNetMessageQueueEntry **ppBuckets = (CNetMessageQueueEntry **)CRT_malloc(0x800);
    this_ptr->ppBuckets = ppBuckets;
    memset(ppBuckets, 0, 0x800);

    do {
        nBuckets >>= 1;
    } while ((nBuckets & 1) == 0);

    if (nBuckets == 1) {
        this_ptr->uBucketMask = this_ptr->uBucketCount - 1;
        return this_ptr;
    }
    this_ptr->uBucketMask = 0;
    return this_ptr;
}
RE_REPLACE_SIG(0x004198e0, CNetMessageQueueMap_Ctor, "d3dapp.cpp", "8b44240453");

// 0x004199f0: __thiscall(CNetMessageQueueMap *this_ptr), RET 0. Frees bucket array and all slab blocks in both free-list pools.
void __attribute__((thiscall)) CNetMessageQueueMap_Dtor(CNetMessageQueueMap *this_ptr) {
    Mem_Free(this_ptr->ppBuckets);

    SSlabBlockArray *pPacketSlabs = this_ptr->pPacketSlabs;
    int32_t nPacketCount = (pPacketSlabs != NULL) ? pPacketSlabs->nCount : 0;
    void **ppPacketBlocks = (pPacketSlabs != NULL) ? pPacketSlabs->ppBlocks : NULL;
    for (int32_t i = 0; i < nPacketCount; ++i) {
        Mem_Free(ppPacketBlocks[i]);
    }
    pPacketSlabs = this_ptr->pPacketSlabs;
    if (pPacketSlabs != NULL) {
        if (pPacketSlabs->ppBlocks != NULL) {
            Mem_Free(pPacketSlabs->ppBlocks);
        }
        Mem_Free(pPacketSlabs);
    }

    SSlabBlockArray *pEntrySlabs = this_ptr->pEntrySlabs;
    int32_t nEntryCount = (pEntrySlabs != NULL) ? pEntrySlabs->nCount : 0;
    void **ppEntryBlocks = (pEntrySlabs != NULL) ? pEntrySlabs->ppBlocks : NULL;
    for (int32_t i = 0; i < nEntryCount; ++i) {
        Mem_Free(ppEntryBlocks[i]);
    }
    pEntrySlabs = this_ptr->pEntrySlabs;
    if (pEntrySlabs != NULL) {
        if (pEntrySlabs->ppBlocks != NULL) {
            Mem_Free(pEntrySlabs->ppBlocks);
        }
        Mem_Free(pEntrySlabs);
    }
}
RE_REPLACE_SIG(0x004199f0, CNetMessageQueueMap_Dtor, "d3dapp.cpp", "538bd95657");

// 0x00419aa0: __thiscall(CNetMessageQueueMap *this_ptr, uint32_t uMaxAgeTicks), RET 0x4. Purges queues whose last receive tick is <= currentTick - uMaxAgeTicks.
int32_t __attribute__((thiscall)) CNetMessageQueueMap_PurgeStaleQueues(CNetMessageQueueMap *this_ptr, uint32_t uMaxAgeTicks) {
    uint32_t uCutoffTick = 1;
    int32_t nPurged = 0;
    int32_t nDiff = *(int32_t *)((uint8_t *)this_ptr->pOwner + 0x24) - (int32_t)uMaxAgeTicks;
    if (nDiff >= 1) {
        uCutoffTick = (uint32_t)nDiff;
    }

    struct SQueueIter {
        int32_t iBucket;
        CNetMessageQueueEntry *pCurrent;
    };
    SQueueIter *pIter = (SQueueIter *)CRT_malloc(sizeof(SQueueIter));
    if (pIter == NULL) {
        return 0;
    }
    pIter->iBucket = -1;
    pIter->pCurrent = NULL;

    for (;;) {
        if (pIter->pCurrent != NULL) {
            pIter->pCurrent = pIter->pCurrent->pNextBucket;
        }
        while (pIter->pCurrent == NULL && pIter->iBucket < (int32_t)this_ptr->uBucketCount - 1) {
            int32_t iNext = pIter->iBucket + 1;
            pIter->iBucket = iNext;
            pIter->pCurrent = this_ptr->ppBuckets[iNext];
        }
        CNetMessageQueueEntry *pEntry = pIter->pCurrent;
        if (pEntry == NULL) {
            Mem_Free(pIter);
            return nPurged;
        }
        if (pEntry->uLastReceiveTick > uCutoffTick) {
            continue;
        }

        SNetPacketNode *pNode = pEntry->pHead;
        while (pNode != NULL) {
            SNetPacketNode *pNext = pNode->pNext;
            CNetTransformBST_FreeSubtreeToPool(this_ptr, pNode);
            pNode = pNext;
        }

        uint32_t uKey = pEntry->uKey;
        pEntry->pHead = NULL;
        uint32_t uBucket = (this_ptr->uBucketMask != 0) ? (uKey & this_ptr->uBucketMask) : (uKey % this_ptr->uBucketCount);
        CNetMessageQueueEntry **ppSlot = &this_ptr->ppBuckets[uBucket];
        CNetMessageQueueEntry *pCur = *ppSlot;
        CNetMessageQueueEntry *pPrev = NULL;
        while (pCur != NULL) {
            if (pCur->uKey == uKey) {
                break;
            }
            pPrev = pCur;
            pCur = pCur->pNextBucket;
        }
        if (pCur != NULL) {
            if (pPrev != NULL) {
                pPrev->pNextBucket = pCur->pNextBucket;
            } else {
                *ppSlot = pCur->pNextBucket;
            }
        }

        Net_MsgEntryScalarDtor(pEntry, 0);
        nPurged++;
        pEntry->uKey = (uint32_t)(uintptr_t)this_ptr->pFreeEntryHead;
        this_ptr->pFreeEntryHead = pEntry;
    }
}
RE_REPLACE_SIG(0x00419aa0, CNetMessageQueueMap_PurgeStaleQueues, "d3dapp.cpp", "5153558b54");

// 0x00419bd0: __thiscall(CNetMessageQueueMap *this_ptr, const uint32_t *pKey), RET 0x4. Removes and frees the queue entry matching *pKey.
uint8_t __attribute__((thiscall)) CNetMessageQueueMap_RemoveQueueByKey(CNetMessageQueueMap *this_ptr, const uint32_t *pKey) {
    uint32_t uKey = *pKey;
    uint32_t uBucket = (this_ptr->uBucketMask != 0) ? (uKey & this_ptr->uBucketMask) : (uKey % this_ptr->uBucketCount);
    CNetMessageQueueEntry *pEntry = this_ptr->ppBuckets[uBucket];
    while (pEntry != NULL) {
        if (pEntry->uKey == uKey) {
            break;
        }
        pEntry = pEntry->pNextBucket;
    }
    if (pEntry != NULL) {
        SNetPacketNode *pNode = pEntry->pHead;
        while (pNode != NULL) {
            SNetPacketNode *pNext = pNode->pNext;
            if (pNode->pLeft != NULL) {
                CNetTransformBST_FreeSubtreeToPool(this_ptr, pNode->pLeft);
            }
            if (pNode->pRight != NULL) {
                CNetTransformBST_FreeSubtreeToPool(this_ptr, pNode->pRight);
            }
            CFreeListPool_ReturnNode((void **)&this_ptr->pFreePacketHead, pNode);
            pNode = pNext;
        }

        uint32_t uRemoveKey = pEntry->uKey;
        pEntry->pHead = NULL;
        uint32_t uRemBucket = (this_ptr->uBucketMask != 0) ? (uRemoveKey & this_ptr->uBucketMask) : (uRemoveKey % this_ptr->uBucketCount);
        CNetMessageQueueEntry **ppSlot = &this_ptr->ppBuckets[uRemBucket];
        CNetMessageQueueEntry *pCur = *ppSlot;
        CNetMessageQueueEntry *pPrev = NULL;
        while (pCur != NULL) {
            if (pCur->uKey == uRemoveKey) {
                break;
            }
            pPrev = pCur;
            pCur = pCur->pNextBucket;
        }
        if (pCur != NULL) {
            if (pPrev != NULL) {
                pPrev->pNextBucket = pCur->pNextBucket;
            } else {
                *ppSlot = pCur->pNextBucket;
            }
        }

        pEntry->uKey = (uint32_t)(uintptr_t)this_ptr->pFreeEntryHead;
        this_ptr->pFreeEntryHead = pEntry;
    }
    return pEntry != NULL ? 1 : 0;
}
RE_REPLACE_SIG(0x00419bd0, CNetMessageQueueMap_RemoveQueueByKey, "d3dapp.cpp", "8b44240453");

// ---------------------------------------------------------------------------
// Milestone I98: P085b (0x00419cb0, 0x00419e70, 0x00419f80)
// ---------------------------------------------------------------------------

#undef Net_MsgEntryScalarDtor

// 0x00419cb0: __thiscall(void *this_ptr, uint8_t uFlags), RET 0x4.
// Scalar deleting destructor for CNetMessageQueueEntry.
void * __attribute__((thiscall)) Net_MsgEntryScalarDtor(void *this_ptr, uint8_t uFlags) {
    // 0x00419cb5: TEST AL, 0x1
    if ((uFlags & 1) != 0) {
        // 0x00419cbb: PUSH ESI; CALL Mem_Free
        Mem_Free(this_ptr);
    }
    // 0x00419cc4: MOV EAX, ESI; RET 0x4
    return this_ptr;
}
RE_REPLACE_SIG(0x00419cb0, Net_MsgEntryScalarDtor, "d3dapp.cpp", "8a44240456");

// SNetRateConfig (0x14): mpsetup.h (one definition, work log 11.58)

#ifndef CNetEntityProxy_SendDestroySubObject_31
#define CNetEntityProxy_SendDestroySubObject_31 RE_FUNC(void (__attribute__((thiscall)) *)(void *, uint32_t), 0x00402c70)
#endif
#ifndef CHashTable_GetBucketIndex
#define CHashTable_GetBucketIndex RE_FUNC(uint32_t (__attribute__((thiscall)) *)(void *, uint32_t), 0x00403c00)
#endif
#ifndef NetPeerMask_MaskOutPlayerSlot
#define NetPeerMask_MaskOutPlayerSlot RE_FUNC(void (__fastcall *)(int32_t), 0x00404510)
#endif
#ifndef CNetRateTimer_InitWithJitter
#define CNetRateTimer_InitWithJitter RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, uint32_t), 0x00405980)
#endif
#ifndef CNetPlayerTable_FindSlotByDPID
#define CNetPlayerTable_FindSlotByDPID RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, void *), 0x00406310)
#endif
#ifndef NetSend_TransformUpdate_08
#define NetSend_TransformUpdate_08 RE_FUNC(void (__fastcall *)(void *, uint32_t *, void *), 0x0040c7a0) // H1: was 0x0040c7a0
#endif
#ifndef CHashTable_RemoveNodeByKey
#define CHashTable_RemoveNodeByKey RE_FUNC(void (__attribute__((thiscall)) *)(void *, uint32_t), 0x004156b0)
#endif
#ifndef CFreeListPool_Alloc_0x0C_HashNode
#define CFreeListPool_Alloc_0x0C_HashNode RE_FUNC(SHashNode *(__attribute__((thiscall)) *)(void *), 0x004158f0)
#endif

#ifndef g_RingBaseTable_541320
#endif
#ifndef g_Ring2Table_541324
#endif
#ifndef g_Ring1Table_541328
#endif
#ifndef g_Ring0Table_54132c
#endif
#ifndef g_PlayerBitMaskTable_5422b8
#endif
#ifndef g_RemotePlayerActive_573c30
#endif
#ifndef g_RemotePlayerPos_573c40
#endif
#ifndef g_NetSession_574644
#endif
#ifndef g_GameMs
#endif
#ifndef g_ClockPauseCount_5bd960
#endif
#ifndef g_ClockPausedAt_5bd964
#endif
#ifndef g_ClockBaseTick_5bd968
#endif

// 0x00419e70: __thiscall(void *this_ptr, int32_t bIsLocal, uint32_t uRemoteNetId), RET 0x8.
// Assigns or binds a network ID for an effect and registers it in g_NetSession_574644.
void __attribute__((thiscall)) CProjectileOrEffect_RegisterNetworkId(void *this_ptr, int32_t bIsLocal, uint32_t uRemoteNetId) {
    uint8_t *pSelf = (uint8_t *)this_ptr;
    // 0x00419e77: MOV [EBX+0x214], ECX
    *(int32_t *)(pSelf + 0x214) = bIsLocal;

    // 0x00419e7d: MOV EAX, [0x00574644]; TEST EAX, EAX; JZ 0x00419f74
    CNetWorldSyncManager *pSyncMgr = g_NetSession_574644;
    if (pSyncMgr == NULL) {
        return;
    }

    // 0x00419e8c: TEST ECX, ECX; JZ 0x00419edb
    if (bIsLocal != 0) {
        // 0x00419e90: MOV EDI, [EAX]
        uint8_t *pSession = (uint8_t *)pSyncMgr->pSession;
        uint8_t *pPlayerTable = pSession + 0x04;
        // 0x00419e92: MOV EAX, [EDI+0x30]; TEST EAX, EAX; JGE 0x00419ebc
        if (*(int32_t *)(pSession + 0x30) < 0) {
            // 0x00419e9c: MOV ECX, [ESI+0x28]; TEST ECX, ECX; JZ 0x00419ebc
            if (*(uint32_t *)(pPlayerTable + 0x28) != 0) {
                // 0x00419ea6: PUSH EAX; MOV ECX, ESI; CALL 0x00406310
                int32_t nSlot = CNetPlayerTable_FindSlotByDPID(pPlayerTable, pPlayerTable + 0x28);
                // 0x00419eb0: MOV [ESI+0x2c], EAX
                *(int32_t *)(pPlayerTable + 0x2c) = nSlot;
                // 0x00419eb3: JL 0x00419ebc
                if (nSlot >= 0) {
                    // 0x00419eb5: MOV ECX, EAX; CALL 0x00404510
                    NetPeerMask_MaskOutPlayerSlot(nSlot);
                }
            }
        }
        // 0x00419ebc: MOV ESI, [ESI+0x2c]; MOV ECX, [EDI+0x4c]
        int32_t nLocalSlot = *(int32_t *)(pPlayerTable + 0x2c);
        uint32_t *pIdCounters = *(uint32_t **)(pSession + 0x4c);
        // 0x00419ec2: MOV EDX, [ECX+ESI*4]; MOV [EBX+0x218], EDX
        *(uint32_t *)(pSelf + 0x218) = pIdCounters[nLocalSlot];
        // 0x00419ed7: INC dword ptr [EAX]
        (*(uint32_t **)(pSession + 0x4c))[nLocalSlot]++;
    } else {
        // 0x00419edb: MOV EDX, [ESP+0x14]; MOV [EBX+0x218], EDX
        *(uint32_t *)(pSelf + 0x218) = uRemoteNetId;
    }

    // 0x00419ee5: MOV EAX, [0x00574644]; CMP [EAX], 0; JZ 0x00419f34
    pSyncMgr = g_NetSession_574644;
    if (pSyncMgr->pSession != NULL) {
        uint32_t uKey = *(uint32_t *)(pSelf + 0x218);
        // 0x00419ef5: LEA ESI, [EAX+0x38]; MOV ECX, ESI; CALL 0x004158f0
        void *pPool = (uint8_t *)pSyncMgr + 0x38;
        SHashNode *pNode = CFreeListPool_Alloc_0x0C_HashNode(pPool);
        if (pNode != NULL) {
            // 0x00419f05: MOV [ECX], EDI; MOV [ECX+0x4], EBX
            pNode->key = uKey;
            pNode->value = pSelf;
            // 0x00419f0a: MOV EAX, [ESI+0x14] (uBucketMask at +0x4c)
            uint32_t uBucketMask = *(uint32_t *)((uint8_t *)pSyncMgr + 0x4c);
            uint32_t uBucketCount = *(uint32_t *)((uint8_t *)pSyncMgr + 0x44);
            uint32_t uBucket = (uBucketMask != 0) ? (uKey & uBucketMask) : (uKey % uBucketCount);
            // 0x00419f25: MOV EDX, [ESI+0x10] (ppBuckets at +0x48)
            SHashNode **ppBuckets = *(SHashNode ***)((uint8_t *)pSyncMgr + 0x48);
            // 0x00419f28: MOV EDX, [EDX+EAX]; MOV [ECX+0x8], EDX
            pNode->pNext = ppBuckets[uBucket];
            // 0x00419f31: MOV [EDX+EAX], ECX
            ppBuckets[uBucket] = pNode;
        }
    }

    // 0x00419f34: MOV EAX, [0x005bd960]; TEST EAX, EAX; JZ 0x00419f56
    if (g_ClockPauseCount_5bd960 != 0) {
        // 0x00419f3d: MOV EAX, [0x005bd964]; LEA ECX, [EBX+0x21c]; PUSH EAX; PUSH 5; CALL 0x00405980
        CNetRateTimer_InitWithJitter(pSelf + 0x21c, 5, g_ClockPausedAt_5bd964);
        return;
    }
    // 0x00419f56: CALL [0x006007b0]; SUB EAX, [0x005bd968]
    DWORD dwNow = timeGetTime();
    CNetRateTimer_InitWithJitter(pSelf + 0x21c, 5, dwNow - g_ClockBaseTick_5bd968);
}
RE_REPLACE_SIG(0x00419e70, CProjectileOrEffect_RegisterNetworkId, "d3dapp.cpp", "538bd98b4c");

// 0x00419f80: __thiscall(void *this_ptr), RET 0.
// Unregisters effect from network tables and broadcasts destroy packet if local.
void __attribute__((thiscall)) Effect_UnregisterAndBroadcastDestroy(void *this_ptr) {
    uint8_t *pSelf = (uint8_t *)this_ptr;
    // 0x00419f86: MOV EAX, [0x00574644]; TEST EAX, EAX; JZ 0x0041a16c
    if (g_NetSession_574644 == NULL) {
        return;
    }

    // 0x00419f9d: MOV EAX, [ESI+0x214]; TEST EAX, EAX; JZ 0x00419fc3
    if (*(int32_t *)(pSelf + 0x214) != 0) {
        // 0x00419fa7: MOV EAX, [ESI+0x118]; TEST EAX, EAX; JZ 0x00419fc3
        uint8_t *pParent = *(uint8_t **)(pSelf + 0x118);
        if (pParent != NULL) {
            // 0x00419fb1: MOV ECX, [ESI+0x218]; PUSH ECX; MOV ECX, [EAX+0x4728]; CALL 0x00402c70
            CNetEntityProxy_SendDestroySubObject_31(*(void **)(pParent + 0x4728), *(uint32_t *)(pSelf + 0x218));
        }
    }

    // 0x00419fc3: MOV EBP, [0x00574644]; CMP [EBP], 0; JZ 0x0041a00e
    CNetWorldSyncManager *pSyncMgr = g_NetSession_574644;
    if (pSyncMgr->pSession != NULL) {
        uint32_t uKey = *(uint32_t *)(pSelf + 0x218);
        void *pPool = (uint8_t *)pSyncMgr + 0x38;
        void *pHash = (uint8_t *)pSyncMgr + 0x44;
        // 0x00419fd8: PUSH EDI; LEA EBX, [EBP+0xc]; MOV ECX, EBX; CALL 0x00403c00
        uint32_t uBucket = CHashTable_GetBucketIndex(pHash, uKey);
        // 0x00419fe3: MOV EDX, [EBX+0x4]; MOV ESI, [EDX+EAX*4]
        SHashNode **ppBuckets = *(SHashNode ***)((uint8_t *)pHash + 0x04);
        SHashNode *pNode = ppBuckets[uBucket];
        while (pNode != NULL) {
            if (pNode->key == uKey) {
                break;
            }
            pNode = pNode->pNext;
        }
        if (pNode != NULL) {
            // 0x00419ffc: MOV EAX, [ESI]; MOV ECX, EBX; PUSH EAX; CALL 0x004156b0
            CHashTable_RemoveNodeByKey(pHash, pNode->key);
            // 0x0041a006: PUSH ESI; MOV ECX, EBP; CALL 0x0041ab00
            CFreeListPool_ReturnNode((void **)pPool, pNode);
        }
    }

    // 0x0041a012: MOV EAX, [EDI+0x214]; TEST EAX, EAX; JNZ 0x0041a03f
    if (*(int32_t *)(pSelf + 0x214) == 0) {
        // 0x0041a01c: MOV EDX, [0x00574644]; LEA ECX, [EDI+0x218]; PUSH ECX; MOV ECX, [EDX+0x4]; CALL 0x00419bd0
        void *pQueueMap = *(void **)((uint8_t *)g_NetSession_574644 + 0x04);
        CNetMessageQueueMap_RemoveQueueByKey((CNetMessageQueueMap *)pQueueMap, (const uint32_t *)(pSelf + 0x218));
        // 0x0041a031: MOV EAX, [EDI+0x214]; TEST EAX, EAX; JZ 0x0041a16c
        if (*(int32_t *)(pSelf + 0x214) == 0) {
            return;
        }
    }

    #pragma pack(push, 1)
    struct SDestroyPacket {
        uint32_t uTimestamp;    // +0x00
        uint32_t unk_04;        // +0x04
        uint32_t uNetId;        // +0x08
        uint8_t uType;          // +0x0c
        uint8_t uSubType;       // +0x0d
        uint16_t unk_0e;        // +0x0e
        uint8_t uPayloadSize;   // +0x10
        uint8_t pad[0x5f];      // +0x11
    };
    #pragma pack(pop)

    SDestroyPacket pkt;
    int32_t bForceAllRings = 0;
    // 0x0041a046: FLD [EDI+0x16c]; FLD [EDI+0x174]
    float fPosX = *(float *)(pSelf + 0x16c);
    float fPosZ = *(float *)(pSelf + 0x174);
    // 0x0041a052: MOV [ESP+0x1c], EAX (timestamp)
    pkt.uTimestamp = g_GameMs;
    // 0x0041a056: MOV [ESP+0x24], EAX (netId)
    pkt.uNetId = *(uint32_t *)(pSelf + 0x218);
    // 0x0041a060: MOV EAX, [EDI+0x220]; DEC EAX
    uint32_t uCountdown = *(uint32_t *)(pSelf + 0x220) - 1;
    // 0x0041a067: MOV byte [ESP+0x29], 1; MOV byte [ESP+0x28], 2; MOV byte [ESP+0x2c], 0
    pkt.uSubType = 1;
    pkt.uType = 2;
    pkt.uPayloadSize = 0;
    // 0x0041a076: MOV [EDI+0x220], EAX
    *(uint32_t *)(pSelf + 0x220) = uCountdown;
    if (uCountdown == 0) {
        // 0x0041a07e: MOV ECX, [EDI+0x224]; MOV ESI, 1; MOV EDX, [ECX+0x4]; MOV [EDI+0x220], EDX
        SNetRateConfig *pCfg = *(SNetRateConfig **)(pSelf + 0x224);
        bForceAllRings = 1;
        *(uint32_t *)(pSelf + 0x220) = pCfg->uFullSyncPeriod;
    }

    uint32_t uRecipientMask = 0;
    const int32_t *pActiveSlots = &g_RemotePlayerActive_573c30;
    const float *pPlayerPos = &g_RemotePlayerPos_573c40;
    // 0x0041a09a..0x0041a14d: 4 player slots (offsets 0, 4, 8, 12)
    for (int32_t iSlotOffset = 0; iSlotOffset < 16; iSlotOffset += 4, pPlayerPos += 2) {
        if (*(const int32_t *)((const uint8_t *)pActiveSlots + iSlotOffset) != 0) {
            SNetRateConfig *pCfg = *(SNetRateConfig **)(pSelf + 0x224);
            // x87 rule (M140i-3, asm + x87expr read THIS session): the expression
            // lives in FPU registers; only dx is rounded to m32 once:
            //   0041a0c8 slot[E-0x78] = ([EDI+0x16c] - [EBX-4])   (FST dword [ESP+0x18])
            //   0041a0d0 FMUL dword ptr [ESP+0x18]  reloads that rounded slot
            //   0041a0dc compare ((([EDI+0x16c]-[EBX-4]) * slot[E-0x78]) +
            //          (([EDI+0x174]-[EBX]) * ([EDI+0x174]-[EBX]))) with [EDI+0x8]:float
            // -> dist = dx80*round32(dx) + dz80*dz80; dz is NOT rounded and the
            // sum is never stored (0041a0da FSTP ST1, 0041a0eb FSTP ST0 only pop).
            // The old C rounded every factor AND the sum (3 hidden roundings).
            long double dx80 = (long double)fPosX - pPlayerPos[0];  // FLD [EDI+0x16c]; FSUB [EBX-4]
            long double dz80 = (long double)fPosZ - pPlayerPos[1];  // FLD [EDI+0x174]; FSUB [EBX]
            volatile float dxRound = (float)dx80;                   // 0041a0c8 FST dword
            long double fDistSq = dx80 * (long double)dxRound + dz80 * dz80;
            int32_t nRingBase;
            // 0041a0dc FCOM / 0041a0e1 TEST AH,0x1 / JZ: JZ when C0=0 (dist >=
            // ring0); unordered (C0=1 with NaN) falls into THIS branch, so mirror
            // with !(dist >= ring0) instead of dist < ring0.
            if (!(fDistSq >= pCfg->fDistSqRing0)) {
                // 0x0041a0dc: FCOM [EDI+0x8]
                nRingBase = *(const int32_t *)((const uint8_t *)&g_Ring0Table_54132c + (bForceAllRings << 4));
            } else if (!(fDistSq >= (long double)pCfg->fDistSqRing1)) {
                // M143o (review 1126 CHECK row: "the fix on ring0 was not applied to
                // the subsequent two ring comparisons"): 0041a0f5 FCOM [EDI+0xc],
                // 0041a0fa TEST AH,0x1 = C0 (BELOW-or-UNORDERED), 0041a0fd JZ away ->
                // this branch also on NaN, exactly like ring0 (0041a0e1).
                // 0x0041a0f5: FCOM [EDI+0xc]
                nRingBase = *(const int32_t *)((const uint8_t *)&g_Ring1Table_541328 + (bForceAllRings << 4));
            } else if (!(fDistSq >= (long double)pCfg->fDistSqRing2)) {
                // M143o: 0041a10e FCOMP [EDI+0x10], 0041a113 TEST AH,0x1, 0041a116 JZ
                // 0x0041a125 -> C0 again (below-or-unordered takes this branch).
                // 0x0041a10e: FCOMP [EDI+0x10]
                nRingBase = *(const int32_t *)((const uint8_t *)&g_Ring2Table_541324 + (bForceAllRings << 4));
            } else {
                if (bForceAllRings == 0) {
                    continue;
                }
                // 0x0041a129: MOV EAX, [EAX+0x541320]
                nRingBase = *(const int32_t *)((const uint8_t *)&g_RingBaseTable_541320 + (bForceAllRings << 4));
            }
            // 0x0041a134: ADD EAX, EDX; OR ECX, [EAX*4 + 0x5422b8]
            uRecipientMask |= (&g_PlayerBitMaskTable_5422b8)[nRingBase + iSlotOffset];
        }
    }

    // 0x0041a158..0x0041a167: PUSH &pkt; MOV ECX, [EAX]; LEA EDX, &uRecipientMask; CALL 0x0040c7a0
    NetSend_TransformUpdate_08(g_NetSession_574644->pSession, &uRecipientMask, &pkt);
}
RE_REPLACE_SIG(0x00419f80, Effect_UnregisterAndBroadcastDestroy, "d3dapp.cpp", "81ec800000");

// ---------------------------------------------------------------------------
// Milestone I98: P085c (0x0041a180, 0x0041a320)
// ---------------------------------------------------------------------------

// CNetRateTimer (0x0c): mpsetup.h (one definition, work log 11.58)

#pragma pack(push, 1)
struct SStateUpdatePacket {
    uint32_t uTimestamp;        // +0x00 ([ESP+0x1c])
    uint32_t unk_04;            // +0x04 ([ESP+0x20])
    uint32_t uNetId;            // +0x08 ([ESP+0x24])
    uint8_t uType;              // +0x0c ([ESP+0x28])
    uint8_t uSubType;           // +0x0d ([ESP+0x29])
    int16_t nTemplateId;        // +0x0e ([ESP+0x2a])
    uint8_t uPayloadSize;       // +0x10 ([ESP+0x2c])
    uint32_t pos[3];            // +0x11 ([ESP+0x2d])
    uint32_t vel[3];            // +0x1d ([ESP+0x39])
    uint32_t unk_17c;           // +0x29 ([ESP+0x45])
    uint32_t uOwnerNetId;       // +0x2d ([ESP+0x49])
    uint8_t uTeam;              // +0x31 ([ESP+0x4d])
    uint8_t pad_32[3];          // +0x32 ([ESP+0x4e])
    uint8_t uState_1cc;         // +0x35 ([ESP+0x51])
    uint8_t uTargetType_11c;    // +0x36 ([ESP+0x52])
    uint8_t pad_37[2];          // +0x37 ([ESP+0x53])
    uint32_t uTargetNetId;      // +0x39 ([ESP+0x55])
    uint32_t targetOffset[3];   // +0x3d ([ESP+0x59])
    uint8_t pad_tail[0x27];     // +0x49
};
#pragma pack(pop)
static_assert(offsetof(SStateUpdatePacket, uTimestamp) == 0x00, "SStateUpdatePacket::uTimestamp");
static_assert(offsetof(SStateUpdatePacket, uNetId) == 0x08, "SStateUpdatePacket::uNetId");
static_assert(offsetof(SStateUpdatePacket, uType) == 0x0c, "SStateUpdatePacket::uType");
static_assert(offsetof(SStateUpdatePacket, uSubType) == 0x0d, "SStateUpdatePacket::uSubType");
static_assert(offsetof(SStateUpdatePacket, nTemplateId) == 0x0e, "SStateUpdatePacket::nTemplateId");
static_assert(offsetof(SStateUpdatePacket, uPayloadSize) == 0x10, "SStateUpdatePacket::uPayloadSize");
static_assert(offsetof(SStateUpdatePacket, pos) == 0x11, "SStateUpdatePacket::pos");
static_assert(offsetof(SStateUpdatePacket, vel) == 0x1d, "SStateUpdatePacket::vel");
static_assert(offsetof(SStateUpdatePacket, unk_17c) == 0x29, "SStateUpdatePacket::unk_17c");
static_assert(offsetof(SStateUpdatePacket, uOwnerNetId) == 0x2d, "SStateUpdatePacket::uOwnerNetId");
static_assert(offsetof(SStateUpdatePacket, uTeam) == 0x31, "SStateUpdatePacket::uTeam");
static_assert(offsetof(SStateUpdatePacket, uState_1cc) == 0x35, "SStateUpdatePacket::uState_1cc");
static_assert(offsetof(SStateUpdatePacket, uTargetType_11c) == 0x36, "SStateUpdatePacket::uTargetType_11c");
static_assert(offsetof(SStateUpdatePacket, uTargetNetId) == 0x39, "SStateUpdatePacket::uTargetNetId");
static_assert(offsetof(SStateUpdatePacket, targetOffset) == 0x3d, "SStateUpdatePacket::targetOffset");
static_assert(sizeof(SStateUpdatePacket) == 0x70, "sizeof(SStateUpdatePacket)");

#ifndef g_NetSendSuppressed_573c2c
#endif
#ifndef g_TickInFrame
#endif
#ifndef g_ClockAdjust_5bd958
#endif

void __attribute__((thiscall)) CProjectileOrEffect_InitFromTemplateIndex(void *this_ptr, int32_t nTemplateIdx, const void *pUnusedPos);
uint8_t __attribute__((thiscall)) CNetDistanceCuller_ComputeRecipientMask(CNetRateTimer *this_ptr, uint32_t *pOutMask, const float *pPosXZ, int32_t bForceAllRings);
#ifndef Proj_RegisterIncomingWarning
#define Proj_RegisterIncomingWarning            RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *), 0x0046ea70)
#endif

// 0x0041a180: __thiscall(void *this_ptr, SNetPacketNode *pPacketNode, int32_t bForceInitModel), RET 0x8.
// Applies the newest state packet in the BST to this effect.
void __attribute__((thiscall)) CProjectileOrEffect_ApplyNetworkStatePacket(void *this_ptr, SNetPacketNode *pPacketNode, int32_t bForceInitModel) {
    // 0x0041a184: EDI = this
    uint8_t *pSelf = (uint8_t *)this_ptr;

    // 0x0041a186..0x0041a1a2: traverse rightmost node in BST
    SNetPacketNode *pLatest = NULL;
    if (pPacketNode != NULL) {
        while (pPacketNode->pRight != NULL) {
            pPacketNode = pPacketNode->pRight;
        }
        pLatest = pPacketNode;
    }

    // 0x0041a1a8: EBX = &EBP->payload (EBP + 0x0e)
    uint8_t *pPayload = pLatest->payload;

    // 0x0041a1a4..0x0041a1cc: check bForceInitModel or template mismatch
    if (bForceInitModel != 0 || (uint32_t)pLatest->uTemplateId != (uint32_t)(int32_t)**(int8_t **)(pSelf + 0x144)) {
        CProjectileOrEffect_InitFromTemplateIndex(pSelf, (int32_t)(uint32_t)pLatest->uTemplateId, pPayload);
    }

    // 0x0041a1d1..0x0041a1e9: copy pos (12 bytes)
    *(uint32_t *)(pSelf + 0x16c) = *(uint32_t *)(pPayload + 0x00);
    *(uint32_t *)(pSelf + 0x170) = *(uint32_t *)(pPayload + 0x04);
    *(uint32_t *)(pSelf + 0x174) = *(uint32_t *)(pPayload + 0x08);

    // 0x0041a1ec..0x0041a203: copy vel (12 bytes)
    *(uint32_t *)(pSelf + 0x154) = *(uint32_t *)(pPayload + 0x0c);
    *(uint32_t *)(pSelf + 0x158) = *(uint32_t *)(pPayload + 0x10);
    *(uint32_t *)(pSelf + 0x15c) = *(uint32_t *)(pPayload + 0x14);

    // 0x0041a206: copy unk_17c
    *(uint32_t *)(pSelf + 0x17c) = *(uint32_t *)(pPayload + 0x18);

    // 0x0041a20f..0x0041a24e: look up owner entity by uOwnerNetId in sync manager hash table
    uint32_t uOwnerNetId = *(uint32_t *)(pPayload + 0x1c);
    void *pOwnerEntity = NULL;
    if (uOwnerNetId != 0) {
        CNetWorldSyncManager *pSyncMgr = g_NetSession_574644;
        uint32_t uBucketMask = *(uint32_t *)((uint8_t *)pSyncMgr + 0x4c); // +0x4c: uBucketMask
        uint32_t uBucketCount = *(uint32_t *)((uint8_t *)pSyncMgr + 0x44); // +0x44: uBucketCount
        SHashNode **ppBuckets = *(SHashNode ***)((uint8_t *)pSyncMgr + 0x48); // +0x48: ppBuckets
        uint32_t uBucket = (uBucketMask != 0) ? (uOwnerNetId & uBucketMask) : (uOwnerNetId % uBucketCount);
        SHashNode *pNode = ppBuckets[uBucket];
        while (pNode != NULL) {
            if (pNode->key == uOwnerNetId) {
                break;
            }
            pNode = pNode->pNext;
        }
        if (pNode != NULL) {
            pOwnerEntity = pNode->value;
        }
    }
    // 0x0041a250..0x0041a259: register incoming warning
    *(void **)(pSelf + 0x110) = pOwnerEntity;
    Proj_RegisterIncomingWarning(pSelf, pOwnerEntity);

    // 0x0041a25e: copy uTeam
    *(uint8_t *)(pSelf + 0x10c) = *(uint8_t *)(pPayload + 0x20);

    // 0x0041a261..0x0041a28a: template type dispatch
    int8_t *pTemplate = *(int8_t **)(pSelf + 0x144);
    if (pTemplate[2] == 7) {
        *(int32_t *)(pSelf + 0x1cc) = (int32_t)*(int8_t *)(pPayload + 0x24);
        *(uint32_t *)(pSelf + 0x228) = pLatest->uTimestamp;
        return;
    }

    if (pTemplate[1] == 8) {
        // 0x0041a293..0x0041a2a1: state and target type
        *(int32_t *)(pSelf + 0x1cc) = (int32_t)*(int8_t *)(pPayload + 0x24);
        *(int32_t *)(pSelf + 0x11c) = (int32_t)*(int8_t *)(pPayload + 0x25);

        // 0x0041a2a7..0x0041a2e6: look up target entity by uTargetNetId
        uint32_t uTargetNetId = *(uint32_t *)(pPayload + 0x28);
        void *pTargetEntity = NULL;
        if (uTargetNetId != 0) {
            CNetWorldSyncManager *pSyncMgr = g_NetSession_574644;
            uint32_t uBucketMask = *(uint32_t *)((uint8_t *)pSyncMgr + 0x4c); // +0x4c: uBucketMask
            uint32_t uBucketCount = *(uint32_t *)((uint8_t *)pSyncMgr + 0x44); // +0x44: uBucketCount
            SHashNode **ppBuckets = *(SHashNode ***)((uint8_t *)pSyncMgr + 0x48); // +0x48: ppBuckets
            uint32_t uBucket = (uBucketMask != 0) ? (uTargetNetId & uBucketMask) : (uTargetNetId % uBucketCount);
            SHashNode *pNode = ppBuckets[uBucket];
            while (pNode != NULL) {
                if (pNode->key == uTargetNetId) {
                    break;
                }
                pNode = pNode->pNext;
            }
            if (pNode != NULL) {
                pTargetEntity = pNode->value;
            }
        }
        // 0x0041a2eb..0x0041a304: store target entity and target offset
        *(void **)(pSelf + 0x120) = pTargetEntity;
        *(uint32_t *)(pSelf + 0x124) = *(uint32_t *)(pPayload + 0x2c);
        *(uint32_t *)(pSelf + 0x128) = *(uint32_t *)(pPayload + 0x30);
        *(uint32_t *)(pSelf + 0x12c) = *(uint32_t *)(pPayload + 0x34);
    }

    // 0x0041a307..0x0041a30a: update timestamp
    *(uint32_t *)(pSelf + 0x228) = pLatest->uTimestamp;
}
RE_REPLACE_SIG(0x0041a180, CProjectileOrEffect_ApplyNetworkStatePacket, "d3dapp.cpp", "535556578b");

// 0x0041a320: __thiscall(void *this_ptr), RET 0.
// Periodically builds and sends a network state update packet (type 2, subtype 0) for this effect.
void __attribute__((thiscall)) CProjectileOrEffect_SendNetworkStateUpdate(void *this_ptr) {
    uint8_t *pSelf = (uint8_t *)this_ptr;
    // 0x0041a320..0x0041a33e: compute current simulation tick
    uint32_t uCurTick = g_ClockAdjust_5bd958 * g_TickInFrame + g_GameMs;
    CNetRateTimer *pTimer = (CNetRateTimer *)(pSelf + 0x21c);

    // 0x0041a348: check if network send is suppressed
    if (g_NetSendSuppressed_573c2c != 0) {
        return;
    }
    // 0x0041a355..0x0041a359: check tick threshold
    uint32_t uNextTick = pTimer->uNextSendTick;
    if (uCurTick < uNextTick) {
        return;
    }

    // 0x0041a35f..0x0041a37f: advance next send tick
    uint32_t uInterval = pTimer->pConfig->uInterval;
    // A981f: the asm (LEA EDX,[EBX+EBP]; CMP EDX,EDI; JC 0x0041a371) takes the
    // catch-up DIV block only when (uCurTick + uInterval) wraps BELOW uNextTick;
    // the normal path is always uNextTick + uInterval (0x0041a36b..6d). All
    // operands are uint32_t so the wrap matches the LEA.
    if (uCurTick + uInterval < uNextTick) {
        pTimer->uNextSendTick = ((uCurTick - uNextTick) / uInterval + 1) * uInterval + uNextTick;
    } else {
        pTimer->uNextSendTick = uNextTick + uInterval;
    }

    // 0x0041a381..0x0041a391: set up XZ position for distance culling
    float posXZ[2];
    posXZ[0] = *(float *)(pSelf + 0x16c);
    posXZ[1] = *(float *)(pSelf + 0x174);

    // 0x0041a395..0x0041a3a8: compute recipient mask
    uint32_t uRecipientMask = 0;
    if (!CNetDistanceCuller_ComputeRecipientMask(pTimer, &uRecipientMask, posXZ, 0)) {
        return;
    }

    // 0x0041a3ae..0x0041a43e: populate common state packet fields
    SStateUpdatePacket pkt;
    int8_t *pTemplate = *(int8_t **)(pSelf + 0x144);
    pkt.uSubType = 0;
    pkt.uTimestamp = uCurTick;
    pkt.uType = 2;
    pkt.nTemplateId = (int16_t)pTemplate[0];
    pkt.uNetId = *(uint32_t *)(pSelf + 0x218);
    pkt.pos[0] = *(uint32_t *)(pSelf + 0x16c);
    pkt.pos[1] = *(uint32_t *)(pSelf + 0x170);
    pkt.pos[2] = *(uint32_t *)(pSelf + 0x174);
    pkt.uPayloadSize = 0x21;
    pkt.vel[0] = *(uint32_t *)(pSelf + 0x154);
    pkt.vel[1] = *(uint32_t *)(pSelf + 0x158);
    pkt.vel[2] = *(uint32_t *)(pSelf + 0x15c);
    pkt.unk_17c = *(uint32_t *)(pSelf + 0x17c);

    uint8_t *pOwner = *(uint8_t **)(pSelf + 0x110);
    pkt.uOwnerNetId = (pOwner != NULL) ? *(uint32_t *)(pOwner + 0x470c) : 0;
    pkt.uTeam = *(uint8_t *)(pSelf + 0x10c);

    // 0x0041a442..0x0041a4c3: template type specifics
    if (pTemplate[1] == 8) {
        pkt.uState_1cc = *(uint8_t *)(pSelf + 0x1cc);
        pkt.uTargetType_11c = *(uint8_t *)(pSelf + 0x11c);
        uint8_t *pTarget = *(uint8_t **)(pSelf + 0x120);
        if (*(int32_t *)(pSelf + 0x11c) == 1) {
            pkt.uTargetNetId = *(uint32_t *)(pTarget + 0x628);
        } else {
            *(int32_t *)(pSelf + 0x11c) = 2;
            pkt.uTargetNetId = *(uint32_t *)(pTarget + 0x470c);
        }
        pkt.uPayloadSize = 0x35;
        pkt.targetOffset[0] = *(uint32_t *)(pSelf + 0x124);
        pkt.targetOffset[1] = *(uint32_t *)(pSelf + 0x128);
        pkt.targetOffset[2] = *(uint32_t *)(pSelf + 0x12c);
    } else if (pTemplate[2] == 7) {
        pkt.uState_1cc = *(uint8_t *)(pSelf + 0x1cc);
        pkt.uPayloadSize = 0x22;
    }

    // 0x0041a4c7..0x0041a4d7: transmit packet via DirectPlay / CNetSession
    NetSend_TransformUpdate_08(g_NetSession_574644->pSession, &uRecipientMask, &pkt);
}
RE_REPLACE_SIG(0x0041a320, CProjectileOrEffect_SendNetworkStateUpdate, "d3dapp.cpp", "a158d95b00");

// ---------------------------------------------------------------------------
// Milestone I98: P085d (0x0041a4f0, 0x0041a5f0, 0x0041a700)
// ---------------------------------------------------------------------------

struct SModelCategoryEntry {
    void *pDefaultModel;        // +0x00
    void *pModelName;           // +0x04
    uint32_t uModelIndex;       // +0x08
    void **ppModels;            // +0x0c
    uint32_t unk_10;            // +0x10
    uint32_t unk_14;            // +0x14
    uint32_t unk_18;            // +0x18
    uint32_t unk_1c;            // +0x1c
};
static_assert(sizeof(SModelCategoryEntry) == 0x20, "sizeof SModelCategoryEntry");
static_assert(offsetof(SModelCategoryEntry, pDefaultModel) == 0x00, "offset pDefaultModel");
static_assert(offsetof(SModelCategoryEntry, pModelName) == 0x04, "offset pModelName");
static_assert(offsetof(SModelCategoryEntry, uModelIndex) == 0x08, "offset uModelIndex");
static_assert(offsetof(SModelCategoryEntry, ppModels) == 0x0c, "offset ppModels");
static_assert(offsetof(SModelCategoryEntry, unk_10) == 0x10, "offset unk_10");
static_assert(offsetof(SModelCategoryEntry, unk_14) == 0x14, "offset unk_14");
static_assert(offsetof(SModelCategoryEntry, unk_18) == 0x18, "offset unk_18");
static_assert(offsetof(SModelCategoryEntry, unk_1c) == 0x1c, "offset unk_1c");

#ifndef g_DoubleOne_53b6d0
#endif
#ifndef g_StrUnableToLoadUnit_54229c
#endif
#ifndef PROJ_ARCHETYPES
#endif
#ifndef PROJ_MODEL_DESCS
#endif

#ifndef Stratosphere_FatalErrorBox
#define Stratosphere_FatalErrorBox      RE_FUNC(void (__cdecl *)(const char *, ...), 0x00425cb0)
#endif
// H1 (2026-11-13): 0x00467620 renamed to the rebuilt name Proj_SimulateMovementStep
// (Proj_SimulateMovementStep, RE_REPLACE_SIG'd at projectile.cpp:1050).
#ifndef Proj_SimulateMovementStep
#define Proj_SimulateMovementStep     RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00467620)
#endif
#ifndef LoadModel
// 0x004cc540 is __fastcall(ECX = model name, EDX = slot index, stack: table, a0..a3),
// RET 0x14: it reads EDX at 0x004cc54c (MOV [ESP+0x30],EDX) and 0x004cc573 (CMP
// [EBP+EDX*4],0); every original caller leaves EDX = slot+0x08 live from its own
// table[index] check (e.g. 0x0041a732, 0x004729a8). Declared thiscall until
// 2026-11-08 -> EDX was garbage -> W11 crash at 0x004cc573 on mission load.
#define LoadModel                       RE_FUNC(void (__attribute__((fastcall)) *)(void *, int32_t, void *, int32_t, int32_t, int32_t, int32_t), 0x004cc540)
#endif

// 0x0041a4f0: __thiscall(CNetRateTimer *this_ptr, uint32_t *pOutMask, const float *pPosXZ, int32_t bForceAllRings), RET 0xc. Computes recipient player bitmask based on distance rings.
uint8_t __attribute__((thiscall)) CNetDistanceCuller_ComputeRecipientMask(CNetRateTimer *this_ptr, uint32_t *pOutMask, const float *pPosXZ, int32_t bForceAllRings) {
    // 0041a4f6: decrement countdown; if 0, force full sync and reload countdown from config
    uint32_t uCountdown = this_ptr->uCountdown - 1;
    this_ptr->uCountdown = uCountdown;
    if (uCountdown == 0) {
        bForceAllRings = 1;
        this_ptr->uCountdown = this_ptr->pConfig->uFullSyncPeriod;
    }

    // 0041a527: clear output bitmask
    *pOutMask = 0;
    const int32_t *pActiveSlots = &g_RemotePlayerActive_573c30;
    const float *pPlayerPos = &g_RemotePlayerPos_573c40;

    // 0041a520 - 0041a5d9: check 4 remote player slots (offsets 0, 4, 8, 12)
    for (int32_t iSlotOffset = 0; iSlotOffset < 16; iSlotOffset += 4, pPlayerPos += 2) {
        // 0041a533: check active flag
        if (*(const int32_t *)((const uint8_t *)pActiveSlots + iSlotOffset) != 0) {
            SNetRateConfig *pCfg = this_ptr->pConfig;
            // x87 rule (M140i-3, asm + x87expr read THIS session, 0x0041a4f0):
            //   0041a552 slot[E+0xc] = ([ECX]:float - [EBX + -0x4]:float)  (FST dword)
            //   0041a55a FMUL dword [ESP+0x20] reloads the rounded slot
            //   0041a566 compare ((([ECX]-[EBX-4]) * slot[E+0xc]) +
            //          (([ECX+4]-[EBX]) * ([ECX+4]-[EBX]))) with [EDI + 0x8]:float
            // -> dist = dx80*round32(dx) + dz80*dz80 (dz and the sum NEVER rounded;
            // 0041a564 FSTP ST1 / 0041a575 FSTP ST0 only pop). The FST at 0041a552
            // clobbers the arg3 stack slot (EBP already holds bForceAllRings from
            // 0041a514), harmless here. The old C rounded every factor AND the sum.
            long double dx80 = (long double)pPosXZ[0] - pPlayerPos[0];  // FLD [ECX]; FSUB [EBX-4]
            long double dz80 = (long double)pPosXZ[1] - pPlayerPos[1];  // FLD [ECX+4]; FSUB [EBX]
            volatile float dxRound = (float)dx80;                       // 0041a552 FST dword
            long double fDistSq = dx80 * (long double)dxRound + dz80 * dz80;
            int32_t nRingBase;

            // 0041a566 FCOM / 0041a56b TEST AH,0x1 / JZ: JZ when C0=0 (dist >=
            // ring0); unordered (C0=1 with NaN) falls into THIS branch -> !(>=).
            if (!(fDistSq >= pCfg->fDistSqRing0)) {
                nRingBase = *(const int32_t *)((const uint8_t *)&g_Ring0Table_54132c + (bForceAllRings << 4));
            } else if (fDistSq < pCfg->fDistSqRing1) {
                nRingBase = *(const int32_t *)((const uint8_t *)&g_Ring1Table_541328 + (bForceAllRings << 4));
            } else if (fDistSq < pCfg->fDistSqRing2) {
                nRingBase = *(const int32_t *)((const uint8_t *)&g_Ring2Table_541324 + (bForceAllRings << 4));
            } else {
                if (bForceAllRings == 0) {
                    continue;
                }
                nRingBase = *(const int32_t *)((const uint8_t *)&g_RingBaseTable_541320 + (bForceAllRings << 4));
            }

            // 0041a5be - 0041a5cb: accumulate player bitmask
            *pOutMask |= (&g_PlayerBitMaskTable_5422b8)[nRingBase + iSlotOffset];
        }
    }

    // 0041a5df - 0041a5e9: return whether any recipient bit was set
    return *pOutMask != 0 ? 1 : 0;
}
RE_REPLACE_SIG(0x0041a4f0, CNetDistanceCuller_ComputeRecipientMask, "d3dapp.cpp", "518bc15355");

// 0x0041a5f0: __thiscall(void *this_ptr, uint32_t uUnused), RET 0x4. Processes queued incoming network packets for this effect and steps movement physics.
void __attribute__((thiscall)) CProjectileOrEffect_ProcessIncomingNetPackets(void *this_ptr, uint32_t uUnused) {
    (void)uUnused;
    uint8_t *pSelf = (uint8_t *)this_ptr;

    // 0041a5f1 - 0041a617: look up queue entry in hash table by key at self+0x218
    CNetMessageQueueMap *pQueueMap = *(CNetMessageQueueMap **)((uint8_t *)g_NetSession_574644 + 0x04); // +0x04 pQueueMap
    uint32_t uKey = *(uint32_t *)(pSelf + 0x218);
    uint32_t uBucket = CHashTable_GetBucketIndex(&pQueueMap->uBucketCount, uKey);

    CNetMessageQueueEntry *pEntry = pQueueMap->ppBuckets[uBucket];
    while (pEntry != NULL) {
        if (pEntry->uKey == uKey) {
            break;
        }
        pEntry = pEntry->pNextBucket;
    }

    // 0041a635 - 0041a645: locked entries are not processed
    if (pEntry != NULL) {
        if (pEntry->bLocked != 0) {
            pEntry = NULL;
        } else {
            pEntry->pReadCursor = pEntry->pHead;
        }
    }

    if (pEntry != NULL) {
        // 0041a655 - 0041a693: process queued packets
        for (;;) {
            CNetMessageQueueMap *pMap = *(CNetMessageQueueMap **)((uint8_t *)g_NetSession_574644 + 0x04); // +0x04 pQueueMap
            SNetPacketNode *pPkt = pEntry->pReadCursor;
            if (pPkt == NULL) {
                break;
            }
            pEntry->pReadCursor = pPkt->pNext;
            pEntry->uLastReceiveTick = *(uint32_t *)((uint8_t *)pMap->pOwner + 0x24);
            if (pPkt->uSubType == 0) {
                CProjectileOrEffect_ApplyNetworkStatePacket(pSelf, pPkt, 0);
            } else {
                *(int32_t *)(pSelf + 0x1c0) = 1;
            }
        }

        // 0041a695 - 0041a6d2: free packet nodes and binary subtrees back to pools
        CNetMessageQueueMap *pMap = *(CNetMessageQueueMap **)((uint8_t *)g_NetSession_574644 + 0x04); // +0x04 pQueueMap
        SNetPacketNode *pNode = pEntry->pHead;
        while (pNode != NULL) {
            SNetPacketNode *pNext = pNode->pNext;
            if (pNode->pLeft != NULL) {
                CNetTransformBST_FreeSubtreeToPool(pMap, pNode->pLeft);
            }
            if (pNode->pRight != NULL) {
                CNetTransformBST_FreeSubtreeToPool(pMap, pNode->pRight);
            }
            CFreeListPool_ReturnNode((void **)&pMap->pFreePacketHead, pNode);
            pNode = pNext;
        }
        pEntry->pHead = NULL;
        pEntry->bLocked = 0;
    }

    // 0041a6e0: step physics
    Proj_SimulateMovementStep(pSelf);
}
RE_REPLACE_SIG(0x0041a5f0, CProjectileOrEffect_ProcessIncomingNetPackets, "d3dapp.cpp", "51a1444657");

// 0x0041a700: __thiscall(void *this_ptr, int32_t nTemplateIdx, const void *pUnusedPos), RET 0x8. Binds effect template, loads 3D model on demand, and scales physics parameters.
void __attribute__((thiscall)) CProjectileOrEffect_InitFromTemplateIndex(void *this_ptr, int32_t nTemplateIdx, const void *pUnusedPos) {
    (void)pUnusedPos;
    uint8_t *pSelf = (uint8_t *)this_ptr;

    // 0041a708 - 0041a718: template index * 0x9c + base table
    uint8_t *pTemplate = (uint8_t *)PROJ_ARCHETYPES + nTemplateIdx * 0x9c;  // globals.h: ProjArchetype * view
    *(uint8_t **)(pSelf + 0x144) = pTemplate;

    // 0041a71e - 0041a725: look up category entry (32 bytes per category)
    int32_t nCategory = (int32_t)*(int8_t *)(pTemplate + 0x01);
    SModelCategoryEntry *pCat = (SModelCategoryEntry *)PROJ_MODEL_DESCS + nCategory;

    // 0041a72b - 0041a765: load model on demand if not present
    if (pCat->ppModels != NULL && pCat->ppModels[pCat->uModelIndex] == NULL) {
        if (pCat->pModelName != NULL) {
            LoadModel(pCat->pModelName, (int32_t)pCat->uModelIndex, pCat->ppModels, pCat->unk_10, pCat->unk_14, pCat->unk_18, pCat->unk_1c);
        } else {
            Stratosphere_FatalErrorBox(g_StrUnableToLoadUnit_54229c, pCat->uModelIndex);
        }
    }

    // 0041a768 - 0041a77c: select model pointer (category model slot or default model)
    void **ppModelSlot = (pCat->ppModels != NULL) ? &pCat->ppModels[pCat->uModelIndex] : &pCat->pDefaultModel;
    *(void **)(pSelf + 0xa0) = *ppModelSlot;

    // 0041a782 - 0041a791: copy template dword +0x0c
    pTemplate = *(uint8_t **)(pSelf + 0x144);
    uint8_t *pModel = *(uint8_t **)(pSelf + 0xa0);
    *(uint32_t *)(pSelf + 0x1bc) = *(uint32_t *)(pTemplate + 0x0c);

    // 0041a797 - 0041a7a1: scale axis dimension
    int32_t nAxis = (int32_t)*(int8_t *)(pTemplate + 0x41);
    *(float *)(pSelf + 0xa4 + nAxis * 4) = *(float *)(pModel + 0x0a) * *(float *)(pTemplate + 0x48);

    // 0041a7a8 - 0041a7ba: scale self+0x188
    pTemplate = *(uint8_t **)(pSelf + 0x144);
    pModel = *(uint8_t **)(pSelf + 0xa0);
    float fModelScale = *(float *)(pModel + 0x0a);
    *(float *)(pSelf + 0x188) = *(float *)(pTemplate + 0x44) * fModelScale;

    // 0041a7c0 - 0041a7d9: self+0x18c clamped to 1.0f
    float fVal18c = *(float *)(pTemplate + 0x4c) * fModelScale;
    *(float *)(pSelf + 0x18c) = fVal18c;
    if ((double)fVal18c > g_DoubleOne_53b6d0) {
        *(uint32_t *)(pSelf + 0x18c) = 0x3f800000;
    }

    // 0041a7df - 0041a7f8: self+0x190 clamped to 1.0f
    float fVal190 = *(float *)(pTemplate + 0x50) * fModelScale;
    *(float *)(pSelf + 0x190) = fVal190;
    if ((double)fVal190 > g_DoubleOne_53b6d0) {
        *(uint32_t *)(pSelf + 0x190) = 0x3f800000;
    }

    // 0041a7fe - 0041a817: self+0x194 clamped to 1.0f
    float fVal194 = *(float *)(pTemplate + 0x54) * fModelScale;
    *(float *)(pSelf + 0x194) = fVal194;
    if ((double)fVal194 > g_DoubleOne_53b6d0) {
        *(uint32_t *)(pSelf + 0x194) = 0x3f800000;
    }

    // 0041a81d - 0041a821: self+0x198 signed byte
    *(int32_t *)(pSelf + 0x198) = (int32_t)*(int8_t *)(pTemplate + 0x58);
}
RE_REPLACE_SIG(0x0041a700, CProjectileOrEffect_InitFromTemplateIndex, "d3dapp.cpp", "8b44240453");

// Globals for remote effect management
#ifndef g_pObjListB_5acc08
#endif
#ifndef g_pProjectileList_5acc28
#endif
#ifndef g_pObjListA_5acc40
#endif
#ifndef g_ProjFree
#endif

// Callees for remote effect management
#ifndef Proj_MoveToActive
#define Proj_MoveToActive               RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00466510)
#endif
#ifndef Proj_DeactivateAndReturnToPool
#define Proj_DeactivateAndReturnToPool  RE_FUNC(void *(__attribute__((thiscall)) *)(void *, int32_t), 0x00466590)
#endif
#ifndef Proj_InitFromArchetype
#define Proj_InitFromArchetype          RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *, const void *), 0x00466a90)
#endif

// 0x0041a830: __thiscall(CNetMessageQueueEntry *this_ptr), RET 0. Spawns and initializes a remote effect if the queue entry starts with a type-2 subtype-0 packet.
int32_t __attribute__((thiscall)) CNetMessageQueueEntry_SpawnRemoteEffect(CNetMessageQueueEntry *this_ptr) {
    // 0x0041a838
    SNetPacketNode *pPkt = this_ptr->pHead;
    if (pPkt == NULL || pPkt->uType != 2) {
        return 0; // 0x0041a94f
    }
    // 0x0041a84c
    if (pPkt->uSubType == 0) {
        // 0x0041a859
        this_ptr->bHandled = 1;
        uint16_t uTemplateIdx = pPkt->uTemplateId;
        // 0x0041a86a
        uint8_t *pTemplate = (uint8_t *)PROJ_ARCHETYPES + (uint32_t)uTemplateIdx * 0x9c;
        uint8_t *pEffect = (uint8_t *)g_pProjectileList_5acc28;
        // 0x0041a875
        if ((*(uint32_t *)(pTemplate + 0x04) & 0x000f0000) == 0) {
            pEffect = (uint8_t *)g_ProjFree;
        }
        // 0x0041a887
        if (pEffect != NULL) {
            // 0x0041a89c
            Proj_InitFromArchetype(pEffect, pTemplate, pPkt->payload);
            uint32_t uNetId = this_ptr->uKey;
            *(int32_t *)(pEffect + 0x214) = 0; // 0x0041a8a3
            // 0x0041a8a9
            if (g_NetSession_574644 != NULL) {
                *(uint32_t *)(pEffect + 0x218) = uNetId; // 0x0041a8b1
                CNetWorldSyncManager *pSyncMgr = g_NetSession_574644;
                // 0x0041a8bc
                if (pSyncMgr->pSession != NULL) {
                    // 0x0041a8c5: idPool free list head at +0x38
                    SHashNode *pNode = CFreeListPool_Alloc_0x0C_HashNode((uint8_t *)pSyncMgr + 0x38);
                    if (pNode != NULL) {
                        pNode->key = uNetId;     // 0x0041a8d0
                        pNode->value = pEffect;  // 0x0041a8d2
                        // 0x0041a8d5: uBucketMask at +0x4c, uBucketCount at +0x44, ppBuckets at +0x48
                        uint32_t uBucketMask = *(uint32_t *)((uint8_t *)pSyncMgr + 0x4c);
                        uint32_t uBucketCount = *(uint32_t *)((uint8_t *)pSyncMgr + 0x44);
                        SHashNode **ppBuckets = *(SHashNode ***)((uint8_t *)pSyncMgr + 0x48);
                        uint32_t uBucket = (uBucketMask != 0) ? (uNetId & uBucketMask) : (uNetId % uBucketCount);
                        pNode->pNext = ppBuckets[uBucket];      // 0x0041a8f6
                        ppBuckets[uBucket] = pNode;             // 0x0041a8fc
                    }
                }
                // 0x0041a8ff
                uint32_t uCurTime;
                if (g_ClockPauseCount_5bd960 != 0) {
                    uCurTime = g_ClockPausedAt_5bd964; // 0x0041a90a
                } else {
                    uCurTime = timeGetTime() - g_ClockBaseTick_5bd968; // 0x0041a911
                }
                // 0x0041a926
                CNetRateTimer_InitWithJitter((uint8_t *)pEffect + 0x21c, 5, uCurTime);
            }
            *(uint32_t *)(pEffect + 0x50) = 0; // 0x0041a930
            // 0x0041a933
            CProjectileOrEffect_ApplyNetworkStatePacket(pEffect, pPkt, 1);
            // 0x0041a93a
            Proj_MoveToActive(pEffect);
            *(int32_t *)(pEffect + 0x1c0) = 0; // 0x0041a93f
        }
    }
    return 1; // 0x0041a945
}
RE_REPLACE_SIG(0x0041a830, CNetMessageQueueEntry_SpawnRemoteEffect, "d3dapp.cpp", "535556578b");

// 0x0041a960: __cdecl(void), RET 0. Scans active effect lists and deactivates remote effects whose network queues were removed or marked for destruction.
void __cdecl EffectManager_PurgeOrphanedRemoteEffects(void) {
    // 0x0041a960
    uint8_t *pCur = (uint8_t *)g_pObjListA_5acc40;
    while (pCur != NULL) {
        // 0x0041a972
        if (*(int32_t *)(pCur + 0x214) == 0) {
            uint32_t uKey = *(uint32_t *)(pCur + 0x218); // 0x0041a981
            // 0x0041a987: pQueueMap at +0x04 in CNetWorldSyncManager
            CNetMessageQueueMap *pMap = *(CNetMessageQueueMap **)((uint8_t *)g_NetSession_574644 + 0x04);
            uint32_t uBucket = (pMap->uBucketMask != 0) ? (uKey & pMap->uBucketMask) : (uKey % pMap->uBucketCount); // 0x0041a990
            CNetMessageQueueEntry *pEntry = pMap->ppBuckets[uBucket]; // 0x0041a9a0
            while (pEntry != NULL) {
                if (pEntry->uKey == uKey) { // 0x0041a9aa
                    break;
                }
                pEntry = pEntry->pNextBucket; // 0x0041a9ae
            }
            if (pEntry == NULL) {
                *(int32_t *)(pCur + 0x1c0) = 1; // 0x0041a9b9
            }
        }
        // 0x0041a9bf
        if (*(int32_t *)(pCur + 0x1c0) != 0) {
            pCur = (uint8_t *)Proj_DeactivateAndReturnToPool(pCur, 0); // 0x0041a9cb
        } else {
            pCur = *(uint8_t **)pCur; // 0x0041a9d4
        }
    }

    // 0x0041a9da
    pCur = (uint8_t *)g_pObjListB_5acc08;
    while (pCur != NULL) {
        // 0x0041a9e4
        if (*(int32_t *)(pCur + 0x214) == 0) {
            uint32_t uKey = *(uint32_t *)(pCur + 0x218); // 0x0041a9f4
            // 0x0041a9fa: pQueueMap at +0x04 in CNetWorldSyncManager
            CNetMessageQueueMap *pMap = *(CNetMessageQueueMap **)((uint8_t *)g_NetSession_574644 + 0x04);
            uint32_t uBucket = (pMap->uBucketMask != 0) ? (uKey & pMap->uBucketMask) : (uKey % pMap->uBucketCount); // 0x0041aa00
            CNetMessageQueueEntry *pEntry = pMap->ppBuckets[uBucket]; // 0x0041aa13
            while (pEntry != NULL) {
                if (pEntry->uKey == uKey) { // 0x0041aa1d
                    break;
                }
                pEntry = pEntry->pNextBucket; // 0x0041aa21
            }
            if (pEntry == NULL) {
                *(int32_t *)(pCur + 0x1c0) = 1; // 0x0041aa2c
            }
        }
        // 0x0041aa32
        if (*(int32_t *)(pCur + 0x1c0) != 0) {
            pCur = (uint8_t *)Proj_DeactivateAndReturnToPool(pCur, 0); // 0x0041aa3e
        } else {
            pCur = *(uint8_t **)pCur; // 0x0041aa47
        }
    }
}
RE_REPLACE_SIG(0x0041a960, EffectManager_PurgeOrphanedRemoteEffects, "d3dapp.cpp", "8b0d40cc5a");

// 0x0041aa60: __fastcall(void *this_ptr, int32_t nTemplateIdx, const uint8_t *pTeam, void *pOwnerEntity, const float *pPos), RET 0xc. Initializes a local effect from archetype, position, team, and owner entity.
void __fastcall CProjectileOrEffect_InitLocalEffect(void *this_ptr, int32_t nTemplateIdx, const uint8_t *pTeam, void *pOwnerEntity, const float *pPos) {
    uint8_t *pSelf = (uint8_t *)this_ptr;
    float localPos[3];
    // 0x0041aa67
    if (pPos != NULL) {
        localPos[0] = pPos[0]; // 0x0041aa6e
        localPos[1] = pPos[1]; // 0x0041aa74
        localPos[2] = pPos[2]; // 0x0041aa77
    } else {
        localPos[0] = 0.0f;    // 0x0041aa84
        localPos[1] = 0.0f;    // 0x0041aa8c
        localPos[2] = 0.0f;    // 0x0041aa94
    }

    // 0x0041aab3
    Proj_InitFromArchetype(pSelf, (uint8_t *)PROJ_ARCHETYPES + nTemplateIdx * 0x9c, localPos);

    // 0x0041aac0
    if (pTeam != NULL) {
        *(uint8_t *)(pSelf + 0x10c) = *pTeam; // 0x0041aac4
    } else if (pOwnerEntity != NULL) {
        *(uint8_t *)(pSelf + 0x10c) = *((uint8_t *)pOwnerEntity + 0x12d); // 0x0041aad2
    } else {
        *(uint8_t *)(pSelf + 0x10c) = 0xff; // 0x0041aae0
    }

    *(void **)(pSelf + 0x110) = pOwnerEntity; // 0x0041aae7
    *(uint32_t *)(pSelf + 0x114) = 0;          // 0x0041aaed
}
RE_REPLACE_SIG(0x0041aa60, CProjectileOrEffect_InitLocalEffect, "d3dapp.cpp", "8b44240c83");

// 0x0041ab00: __thiscall(void **ppFreeHead, void *pNode), RET 0x4. Pushes a freed node back onto the singly-linked free list head.
void __attribute__((thiscall)) CFreeListPool_ReturnNode(void **ppFreeHead, void *pNode) {
    // 0x0041ab04
    if (pNode != NULL) {
        *(void **)pNode = *ppFreeHead; // 0x0041ab08
        *ppFreeHead = pNode;           // 0x0041ab0c
    }
}
RE_REPLACE_SIG(0x0041ab00, CFreeListPool_ReturnNode, "d3dapp.cpp", "8b44240485");

// NEW TYPE
struct CRegistryKey {
    HKEY hKey;              // +0x00
};
static_assert(sizeof(CRegistryKey) == 0x04, "CRegistryKey size");
static_assert(offsetof(CRegistryKey, hKey) == 0x00, "CRegistryKey::hKey");

#ifdef CRegistryKey_Close
#undef CRegistryKey_Close
#endif
// 0x0041ab60: __thiscall(CRegistryKey *this_ptr), RET 0. Flushes and closes the wrapped HKEY if non-null.
void __attribute__((thiscall)) CRegistryKey_Close(CRegistryKey *this_ptr) {
    // 0x0041ab65
    if (this_ptr->hKey != NULL) {
        RegFlushKey(this_ptr->hKey); // 0x0041ab6a
        RegCloseKey(this_ptr->hKey);  // 0x0041ab73
    }
}
RE_REPLACE_SIG(0x0041ab60, CRegistryKey_Close, "d3dapp.cpp", "568bf18b06");

// 0x0041ab80: __thiscall(CRegistryKey *this_ptr, LPCSTR lpValueName, DWORD dwType, const BYTE *lpData, DWORD cbData), RET 0x10. Writes a value to the registry key via RegSetValueExA.
int32_t __attribute__((thiscall)) CRegistryKey_SetValue(CRegistryKey *this_ptr, LPCSTR lpValueName, DWORD dwType, const BYTE *lpData, DWORD cbData) {
    // 0x0041ab82
    if (this_ptr->hKey == NULL) {
        return 0; // 0x0041ab86
    }
    // 0x0041aba0
    LSTATUS lRes = RegSetValueExA(this_ptr->hKey, lpValueName, 0, dwType, lpData, cbData);
    // 0x0041aba6: NEG EAX; SBB EAX, EAX; INC EAX -> 1 if ERROR_SUCCESS (0), else 0
    return lRes == ERROR_SUCCESS ? 1 : 0;
}
RE_REPLACE_SIG(0x0041ab80, CRegistryKey_SetValue, "d3dapp.cpp", "8b0185c075");

// 0x0041abb0: __thiscall(CRegistryKey *this_ptr, LPCSTR lpValueName, DWORD dwType, void *lpData, DWORD cbData), RET 0x10.
// Queries a registry value; allocates a temporary buffer via CRT_malloc on ERROR_MORE_DATA and copies cbData bytes.
int32_t __attribute__((thiscall)) CRegistryKey_QueryValue(CRegistryKey *this_ptr, LPCSTR lpValueName, DWORD dwType, void *lpData, DWORD cbData) {
    // 0x0041abb3
    if (this_ptr->hKey == NULL) {
        return 0;
    }
    // 0x0041abc3
    DWORD dwActualSize = cbData;
    LSTATUS lRes = RegQueryValueExA(this_ptr->hKey, lpValueName, NULL, &dwType, (LPBYTE)lpData, &dwActualSize);
    if (lRes == ERROR_MORE_DATA) {
        // 0x0041abff
        void *pTmpBuf = CRT_malloc(dwActualSize);
        lRes = RegQueryValueExA(this_ptr->hKey, lpValueName, NULL, &dwType, (LPBYTE)pTmpBuf, &dwActualSize);
        if (lRes == ERROR_SUCCESS) {
            // 0x0041ac2c: REP MOVSD / REP MOVSB
            memcpy(lpData, pTmpBuf, cbData);
        }
        // 0x0041ac44
        Mem_Free(pTmpBuf);
    }
    // 0x0041ac4e
    return lRes == ERROR_SUCCESS ? 1 : 0;
}
RE_REPLACE_SIG(0x0041abb0, CRegistryKey_QueryValue, "d3dapp.cpp", "83ec088b01");

// CNetLobbyStateMachine: ONE definition in src/game/shared_structs.h (H2, session 186).

// 0x0041ae00: __thiscall(CNetLobbyStateMachine *this_ptr), RET 0.
// Resets the net lobby state machine to state 1 and returns this.
CNetLobbyStateMachine * __attribute__((thiscall)) CNetLobbyStateMachine_ResetState(CNetLobbyStateMachine *this_ptr) {
    // 0x0041ae02: MOV byte ptr [EAX], 0x1
    this_ptr->uState = 1;
    return this_ptr;
}
RE_REPLACE_SIG(0x0041ae00, CNetLobbyStateMachine_ResetState, "d3dapp.cpp", "8bc1c60001");

// Globals for net lobby state machine and loading screen
#ifndef g_PeerSlotClearMask_5423b8
#endif
#ifndef g_StrServerIsFull_542454
#endif
#ifndef g_StrServerCanceled_542464
#endif
#ifndef g_StrTimeoutConnecting_54247c
#endif
#ifndef g_StrErrorCaption_5424a0
#endif
#ifndef g_StrLoadingBg0_5424a8
#endif
#ifndef g_LastDPlayError_5743fc
#endif
#ifndef g_5745b4
#endif
#ifndef g_5745b8
#endif
#ifndef g_5745bc
#endif
#ifndef g_LoadingBitmapInfo_5745d8
#endif
#ifndef g_LoadingBitmap_57460c
#endif
#ifndef g_NetSession_574644
#endif
#ifndef g_AppHInstance_5749c0
#endif
#ifndef g_PaintCallback_574a80
#endif
#ifndef g_hasCdCheck
#endif
#ifndef g_IsSinglePlayerCustom_574b34
#endif
#ifndef g_IsMultiplayer_574b38
#endif
#ifndef g_bCutscenesEnabled_5b78cc
#endif
#ifndef g_pObj_5b7cec
#endif
#ifndef g_pD3DApp_5b89c0
#endif
#ifndef g_pMouseHookMgr_5b9cdc
#endif
#ifndef g_pMenuBg_5bc4ac
#endif
#ifndef g_mainMenuSel_5bd504
#endif
#ifndef g_GameClockObj_5bd928
#endif
#ifndef g_cdRomDriveReady_5f00bc
#endif
#ifndef g_pPrimarySurface_5fe22c
#endif
#ifndef g_pBackBuffer_5fe230
#endif

// Callees
#ifndef CNetPlayerTable_ResolveLocalPlayerSlot
#define CNetPlayerTable_ResolveLocalPlayerSlot  RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *), 0x00404960)
#endif
#ifndef CNetPlayerTable_FindSlotByDPID
#define CNetPlayerTable_FindSlotByDPID          RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, void *), 0x00406310)
#endif
#ifndef DPlay_ErrorToString
#define DPlay_ErrorToString                     RE_FUNC(const char *(__fastcall *)(HRESULT), 0x00412540)
#endif
#ifndef CMultiplayerSetupScreen_ScalarDeletingDtor
#define CMultiplayerSetupScreen_ScalarDeletingDtor                            RE_FUNC(void *(__attribute__((thiscall)) *)(void *, int32_t), 0x0041b530)
#endif
#ifndef CNetSessionFacade_Ctor
#define CNetSessionFacade_Ctor                            RE_FUNC(CNetWorldSyncManager *(__attribute__((thiscall)) *)(void *), 0x0041bff0)
#endif
#ifndef CNetWorldSyncManager_InitAndRunWizard
#define CNetWorldSyncManager_InitAndRunWizard                            RE_FUNC(int32_t (__attribute__((thiscall)) *)(CNetWorldSyncManager *, HWND, HINSTANCE, int32_t, void *, int32_t, int32_t, int32_t), 0x0041c150)
#endif
#ifndef CNetWorldSyncManager_PollConnectionStatus
#define CNetWorldSyncManager_PollConnectionStatus                            RE_FUNC(int32_t (__attribute__((thiscall)) *)(CNetWorldSyncManager *), 0x0041c7c0)
#endif
#ifndef CNetWorldSyncManager_SetPlayerSlotField0
#define CNetWorldSyncManager_SetPlayerSlotField0                            RE_FUNC(const char *(__attribute__((thiscall)) *)(CNetWorldSyncManager *, int32_t, int32_t), 0x0041ca90)
#endif
// H1 (2026-11-13): 0x0041ce00 renamed to the rebuilt function's canonical name
// (RE_REPLACE_SIG'd below at 0x0041ce00); #undef right before that definition.
#ifndef CNetWorldSyncManager_ShutdownAndDestroyGlobal
#define CNetWorldSyncManager_ShutdownAndDestroyGlobal RE_FUNC(void (__fastcall *)(CNetWorldSyncManager **, int32_t), 0x0041ce00)
#endif
// 0x00421720 was an RE_FUNC macro here; it is REBUILT in this file
// (D3DApp_SetCooperativeLevel, chunk 2) -> direct call + prototype:
int __fastcall D3DApp_SetCooperativeLevel(HWND hwnd, int isFullscreen);
#ifndef DD_SetDisplayMode
#define DD_SetDisplayMode                       RE_FUNC(int32_t (__fastcall *)(int32_t, int32_t, int32_t), 0x004217f0)
#endif
#ifndef D3DApp_RestoreDisplayMode
#define D3DApp_RestoreDisplayMode                            RE_FUNC(void (__cdecl *)(void), 0x00421870)
#endif
#ifndef Cursor_Hide
#define Cursor_Hide                             RE_FUNC(void (__cdecl *)(void), 0x00427830)
#endif
#ifndef Cursor_Restore
#define Cursor_Restore                          RE_FUNC(void (__cdecl *)(void), 0x004278d0)
#endif
#ifndef SoftwareCursor_InitAndLoadCursors
#define SoftwareCursor_InitAndLoadCursors                            RE_FUNC(int32_t (__fastcall *)(int32_t, int32_t, int32_t), 0x00427950)
#endif
#ifndef SoftwareCursor_Destroy
#define SoftwareCursor_Destroy                            RE_FUNC(void (__cdecl *)(void), 0x00428320)
#endif
#ifndef FM_ClearMouse
#define FM_ClearMouse                           RE_FUNC(int (__cdecl *)(void), 0x004e19e0)
#endif
#ifndef CMainMenuBackground_ResetState
#define CMainMenuBackground_ResetState          RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00508fb0)
#endif
#ifndef RenderMainMenuScreen
#define RenderMainMenuScreen                    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00509350)
#endif
#ifndef FlipOrBlitPrimarySurface
#define FlipOrBlitPrimarySurface                RE_FUNC(void (__cdecl *)(void), 0x0050af80)
#endif
#ifndef CMultiplayerSetupScreen_Construct
#define CMultiplayerSetupScreen_Construct       RE_FUNC(void *(__attribute__((thiscall)) *)(void *, int32_t, int32_t), 0x0050ff50)
#endif
#ifndef Mem_Alloc
#define Mem_Alloc crt_operator_new  // M124i bridge (was RE_FUNC at 0x00523420)
#endif

// Forward declarations
void __attribute__((thiscall)) NetLobby_SetupLoadingBackgroundAndCursor(void *this_ptr);
void __attribute__((thiscall)) DDraw_ClearBackBufferWithColor(void *this_ptr, RECT *pDestRect, DWORD dwFillColor);
uint8_t __attribute__((thiscall)) DDraw_BltWithRetry(void *this_ptr, IDirectDrawSurface3 *pSurface, RECT *pDestRect, IDirectDrawSurface3 *pSrcSurface, RECT *pSrcRect, DWORD dwFlags, DDBLTFX *pDDBltFx);

// 0x0041ae10: __thiscall(CNetLobbyStateMachine *this_ptr), RET 0. Steps the DirectPlay multiplayer connection wizard and lobby transition state machine.
void __attribute__((thiscall)) CNetLobbyStateMachine_Tick(CNetLobbyStateMachine *this_ptr)
{
    DDBLTFX ddbltfx;

    // 0x0041ae1d: MOVSX EAX, byte ptr [EBP]
    switch ((int8_t)this_ptr->uState) {
    case 1:
        // 0x0041ae31: case 1
        memset(&ddbltfx, 0, sizeof(ddbltfx));
        ddbltfx.dwSize = sizeof(DDBLTFX);
        ddbltfx.dwFillColor = 0;
        DDraw_BltWithRetry(this_ptr, g_pBackBuffer_5fe230, NULL, NULL, NULL, DDBLT_WAIT | DDBLT_COLORFILL, &ddbltfx);
        FlipOrBlitPrimarySurface();
        DDraw_ClearBackBufferWithColor(this_ptr, NULL, 0);
        this_ptr->bPendingWizard = 1;
        this_ptr->uState = 2;
        return;

    case 2:
        // 0x0041ae8b: case 2
        this_ptr->uState = 3;
        return;

    case 3: {
        // 0x0041ae97: case 3
        if (this_ptr->bPendingWizard == 0) {
            return;
        }
        this_ptr->bPendingWizard = 0;
        NetLobby_SetupLoadingBackgroundAndCursor(this_ptr);

        // 0x0041aeae: compute bAllowCreate (ESI)
        int32_t bAllowCreate = (g_cdRomDriveReady_5f00bc == 0 && g_hasCdCheck != 0) ? 0 : 1;
        void *pMem = Mem_Alloc(0x90);
        if (pMem != NULL) {
            g_NetSession_574644 = CNetSessionFacade_Ctor(pMem);
        } else {
            g_NetSession_574644 = NULL;
        }

        int32_t nWizResult = 0;
        if (g_NetSession_574644 != NULL) {
            nWizResult = CNetWorldSyncManager_InitAndRunWizard(g_NetSession_574644, g_pD3DApp_5b89c0, g_AppHInstance_5749c0, bAllowCreate, g_GameClockObj_5bd928, 4, 0, 0);
        }

        // 0x0041af10: check wizard result
        if (nWizResult == 0) {
            HRESULT hr = g_LastDPlayError_5743fc;
            if (hr != 0) {
                g_LastDPlayError_5743fc = 0;
                const char *pszErr = DPlay_ErrorToString(hr);
                if (pszErr != NULL && pszErr[0] != '\0') {
                    MessageBoxA(g_pD3DApp_5b89c0, pszErr, g_StrErrorCaption_5424a0, MB_ICONHAND);
                }
            }
            this_ptr->uState = 0;
            CNetWorldSyncManager_ShutdownAndDestroyGlobal(&g_NetSession_574644, 0);
        } else {
            // 0x0041af5c: poll loop with 15000 ms timeout
            DWORD dwDeadline = timeGetTime() + 15000;
            int32_t nPollStatus = CNetWorldSyncManager_PollConnectionStatus(g_NetSession_574644);
            if (nPollStatus == 0) {
                while (timeGetTime() < dwDeadline) {
                    uint8_t *pSession = (uint8_t *)g_NetSession_574644->pSession;
                    uint8_t *pPlayerTable = pSession + 0x04;
                    int32_t checkVal = *(int32_t *)(pSession + 0x30);
                    if (checkVal < 0) {
                        if (*(uint32_t *)(pPlayerTable + 0x28) != 0) {
                            int32_t nSlot = CNetPlayerTable_FindSlotByDPID(pPlayerTable, pPlayerTable + 0x28);
                            *(int32_t *)(pPlayerTable + 0x2c) = nSlot;
                            if (nSlot >= 0) {
                                uint32_t uMask = g_PeerSlotClearMask_5423b8[nSlot];
                                g_5745b4 &= uMask;
                                g_5745b8 &= uMask;
                                g_5745bc &= uMask;
                            }
                        }
                        checkVal = *(int32_t *)(pPlayerTable + 0x2c);
                    }
                    if (checkVal == 0) {
                        CNetWorldSyncManager_SetPlayerSlotField0(g_NetSession_574644, 0, 0);
                    }
                    nPollStatus = CNetWorldSyncManager_PollConnectionStatus(g_NetSession_574644);
                    if (nPollStatus != 0) {
                        break;
                    }
                }
            }

            // 0x0041b00d - 0x0041b08b: handle poll outcome
            if (nPollStatus == 0) {
                if (g_StrTimeoutConnecting_54247c != NULL && g_StrTimeoutConnecting_54247c[0] != '\0') {
                    MessageBoxA(g_pD3DApp_5b89c0, g_StrTimeoutConnecting_54247c, g_StrErrorCaption_5424a0, MB_ICONHAND);
                }
            } else if (nPollStatus == 2) {
                if (g_StrServerCanceled_542464 != NULL && g_StrServerCanceled_542464[0] != '\0') {
                    MessageBoxA(g_pD3DApp_5b89c0, g_StrServerCanceled_542464, g_StrErrorCaption_5424a0, MB_ICONHAND);
                }
            } else if (nPollStatus == 3) {
                if (g_StrServerIsFull_542454 != NULL && g_StrServerIsFull_542454[0] != '\0') {
                    MessageBoxA(g_pD3DApp_5b89c0, g_StrServerIsFull_542454, g_StrErrorCaption_5424a0, MB_ICONHAND);
                }
            }

            if (nPollStatus != 1) {
                CNetWorldSyncManager_ShutdownAndDestroyGlobal(&g_NetSession_574644, 0);
            }
            this_ptr->uState = 0;
        }

        // 0x0041b0a3: restore display / cleanup cursor
        Cursor_Hide();
        if (g_bCutscenesEnabled_5b78cc != 0) {
            D3DApp_SetCooperativeLevel(g_pD3DApp_5b89c0, 1);
            DD_SetDisplayMode(640, 480, 16);

            if (g_pPrimarySurface_5fe22c->IsLost() != 0) {
                g_pPrimarySurface_5fe22c->Restore();
            }
            if (g_pBackBuffer_5fe230->IsLost() != 0) {
                g_pBackBuffer_5fe230->Restore();
            }

            memset(&ddbltfx, 0, sizeof(ddbltfx));
            ddbltfx.dwSize = sizeof(DDBLTFX);
            ddbltfx.dwFillColor = 0;

            int32_t nRetries = 0x20;
            do {
                HRESULT hrBlt = g_pBackBuffer_5fe230->Blt(NULL, NULL, NULL, DDBLT_WAIT | DDBLT_COLORFILL, &ddbltfx);
                if (hrBlt == 0) {
                    break;
                }
                Sleep(0x21);
                if (hrBlt == 0) {
                    break;
                }
                nRetries--;
            } while (nRetries > 0);

            FlipOrBlitPrimarySurface();
        }

        SoftwareCursor_InitAndLoadCursors(1, 1, 1);
        g_PaintCallback_574a80 = 0;
        if (g_LoadingBitmap_57460c != NULL) {
            DeleteObject(g_LoadingBitmap_57460c);
            g_LoadingBitmap_57460c = NULL;
        }
        return;
    }

    case 4:
        // 0x0041b19a: case 4
        this_ptr->uState = 0;
        // fall through
    case 0:
        // 0x0041b19e: case 0
        if (g_NetSession_574644 == NULL) {
            FM_ClearMouse();
            CMainMenuBackground_ResetState(g_pMenuBg_5bc4ac);
            RenderMainMenuScreen(g_pBackBuffer_5fe230);
            FlipOrBlitPrimarySurface();
            RenderMainMenuScreen(g_pBackBuffer_5fe230);
            g_mainMenuSel_5bd504 = 0;
            return;
        }

        g_IsSinglePlayerCustom_574b34 = 0;
        g_IsMultiplayer_574b38 = 1;
        if (g_pObj_5b7cec != NULL) {
            CMultiplayerSetupScreen_ScalarDeletingDtor(g_pObj_5b7cec, 1);
            g_pObj_5b7cec = NULL;
        }

        {
            void *pSetupMem = Mem_Alloc(0x2dc8);
            if (pSetupMem != NULL) {
                int32_t nSlot = CNetPlayerTable_ResolveLocalPlayerSlot((uint8_t *)g_NetSession_574644->pSession + 0x04);
                g_pObj_5b7cec = (char *)CMultiplayerSetupScreen_Construct(pSetupMem, nSlot, 1);
                g_mainMenuSel_5bd504 = 0x0b;
                return;
            }
            g_pObj_5b7cec = NULL;
            g_mainMenuSel_5bd504 = 0x0b;
        }
        break;

    default:
        break;
    }
}
RE_REPLACE_SIG(0x0041ae10, CNetLobbyStateMachine_Tick, "d3dapp.cpp", "83ec685355");

// 0x0041b280: __thiscall(void *this_ptr), RET 0. Restores windowed/GDI display mode, loads LOADINGBACKGROUND0, registers paint callback 0x41b3a0, and centers the system arrow cursor.
void __attribute__((thiscall)) NetLobby_SetupLoadingBackgroundAndCursor(void *this_ptr)
{
    (void)this_ptr;
    RECT rcWindow;
    char szBgName[256];

    SoftwareCursor_Destroy();
    if (g_bCutscenesEnabled_5b78cc != 0) {
        D3DApp_SetCooperativeLevel(g_pD3DApp_5b89c0, 0);
        D3DApp_RestoreDisplayMode();
    }

    int32_t nPlanes = 0;
    int32_t nBitsPixel = 0;
    HDC hDC = GetDC(NULL);
    if (hDC != NULL) {
        nBitsPixel = GetDeviceCaps(hDC, BITSPIXEL);
        nPlanes = GetDeviceCaps(hDC, PLANES);
        ReleaseDC(NULL, hDC);
    }

    strcpy(szBgName, g_StrLoadingBg0_5424a8);
    if (nPlanes * nBitsPixel <= 8) {
        g_LoadingBitmap_57460c = NULL;
    } else {
        HMODULE hMod = (HMODULE)Strat_GetResourceModule(GetModuleHandleA(NULL));
        g_LoadingBitmap_57460c = (HGDIOBJ)LoadImageA(hMod, szBgName, IMAGE_BITMAP, 0, 0, LR_CREATEDIBSECTION);
    }

    if (g_LoadingBitmap_57460c != NULL) {
        GetObjectA(g_LoadingBitmap_57460c, sizeof(BITMAP), &g_LoadingBitmapInfo_5745d8);
    }

    g_PaintCallback_574a80 = CB_PAINT_0041B3A0;
    Cursor_Restore();
    HCURSOR hCur = LoadCursorA(NULL, (LPCSTR)0x7f00);
    SetCursor(hCur);
    GetWindowRect(g_pD3DApp_5b89c0, &rcWindow);
    SetCursorPos((rcWindow.right - rcWindow.left) >> 1, (rcWindow.bottom - rcWindow.top) >> 1);
}
RE_REPLACE_SIG(0x0041b280, NetLobby_SetupLoadingBackgroundAndCursor, "d3dapp.cpp", "81ec100100");

// 0x0041b460: __thiscall(void *this_ptr, RECT *pDestRect, DWORD dwFillColor), RET 0x8. Color-fills pDestRect on the back buffer with up to 32 retries.
void __attribute__((thiscall)) DDraw_ClearBackBufferWithColor(void *this_ptr, RECT *pDestRect, DWORD dwFillColor)
{
    (void)this_ptr;
    DDBLTFX ddbltfx;
    memset(&ddbltfx, 0, sizeof(ddbltfx));
    IDirectDrawSurface3 *pBack = g_pBackBuffer_5fe230;
    ddbltfx.dwSize = sizeof(DDBLTFX);
    ddbltfx.dwFillColor = dwFillColor;

    int32_t nRetries = 0x20;
    for (;;) {
        void **pVtbl = *(void ***)pBack;
        HRESULT hr = ((Surf_Blt_t)pVtbl[5])(pBack, pDestRect, NULL, NULL, DDBLT_WAIT | DDBLT_COLORFILL, &ddbltfx);
        if (hr == 0) {
            break;
        }
        Sleep(0x21);
        if (hr == 0) {
            break;
        }
        nRetries--;
        if (nRetries <= 0) {
            break;
        }
    }
}
RE_REPLACE_SIG(0x0041b460, DDraw_ClearBackBufferWithColor, "d3dapp.cpp", "83ec645355");

// 0x0041b4d0: __thiscall(void *this_ptr, IDirectDrawSurface3 *pSurface, RECT *pDestRect, IDirectDrawSurface3 *pSrcSurface, RECT *pSrcRect, DWORD dwFlags, DDBLTFX *pDDBltFx), RET 0x18. Wraps IDirectDrawSurface3::Blt with up to 32 retries (33ms sleep).
uint8_t __attribute__((thiscall)) DDraw_BltWithRetry(void *this_ptr, IDirectDrawSurface3 *pSurface, RECT *pDestRect, IDirectDrawSurface3 *pSrcSurface, RECT *pSrcRect, DWORD dwFlags, DDBLTFX *pDDBltFx)
{
    (void)this_ptr;
    int32_t nRetries = 0x20;
    HRESULT hr;
    for (;;) {
        void **pVtbl = *(void ***)pSurface;
        hr = ((Surf_Blt_t)pVtbl[5])(pSurface, pDestRect, pSrcSurface, pSrcRect, dwFlags, pDDBltFx);
        if (hr == 0) {
            break;
        }
        Sleep(0x21);
        if (hr == 0) {
            break;
        }
        nRetries--;
        if (nRetries <= 0) {
            break;
        }
    }
    return hr == 0 ? 1 : 0;
}
RE_REPLACE_SIG(0x0041b4d0, DDraw_BltWithRetry, "d3dapp.cpp", "51538b5c24");

// ============================================================================
// Milestone I99: P086a / P086b (0x0041b530, 0x0041bff0, 0x0041c4f0)
// ============================================================================

#ifndef CMultiplayerSetupScreen_Destruct
#define CMultiplayerSetupScreen_Destruct RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00510970)
#endif
#ifndef Mem_Free
#define Mem_Free crt_free  // M124i bridge (was RE_FUNC at 0x00523220)
#endif

// 0x0041b530: __thiscall(void *this_, uint32_t uFlags), RET 0x4. Destructs CMultiplayerSetupScreen and frees memory if (uFlags & 1).
#undef CMultiplayerSetupScreen_ScalarDeletingDtor  // M132b: thunk macro ends; rebuilt body (RE_REPLACE_SIG :4062) follows
void * __attribute__((thiscall)) CMultiplayerSetupScreen_ScalarDeletingDtor(void *this_, uint32_t uFlags)
{
    // 0x0041b531 - 0x0041b533
    CMultiplayerSetupScreen_Destruct(this_);

    // 0x0041b538 - 0x0041b545
    if ((uFlags & 1) != 0) {
        Mem_Free(this_);
    }

    // 0x0041b548 - 0x0041b54b
    return this_;
}
RE_REPLACE_SIG(0x0041b530, CMultiplayerSetupScreen_ScalarDeletingDtor, "d3dapp.cpp", "568bf1e838");

// NEW TYPE
typedef uint32_t PeerSlotMaskArray4[4];
static_assert(sizeof(PeerSlotMaskArray4) == 0x10, "PeerSlotMaskArray4 size");

// NEW TYPE
struct CNetObjectHashBucketNode {
    uint32_t unk_00;                  // +0x00
    uint32_t unk_04;                  // +0x04
    int32_t bHandled;                 // +0x08
    uint8_t unk_0C[0x10];             // +0x0C
    CNetObjectHashBucketNode *pNext;  // +0x1C
};
static_assert(sizeof(CNetObjectHashBucketNode) == 0x20, "CNetObjectHashBucketNode size");

// CNetObjectHashTable (0x18, facade +0x38): mpsetup.h (work log 11.60).

// CNetPlayerTable (0x48) and its slot record SNetPlayerTableEntry (0x20) are in
// mpsetup.h (one definition, work log 11.55). Old names here: nMaxSlots =
// nMaxPlayers, nDefaultPlayerNumber = nSlotFieldDefault, uLocalDPID =
// dpidLocalPlayer, nLocalSlot = nLocalPlayerSlot, csLock = cs; slot record
// SNetPlayerTableEntry: bActive = dpid (nonzero = slot in use), nPlayerNumber =
// aSlotField[0].

// CNetTransport (0x454): net_transport.h (one definition, work log 11.56);
// pDispatcher here = pPacketDispatcher there.

// NEW TYPE
struct CNetPacketLogger {
    void *vtable;             // +0x00
    void *pOwner;             // +0x04
    uint32_t unk_08;          // +0x08
};
static_assert(sizeof(CNetPacketLogger) == 0x0C, "CNetPacketLogger size");

// 0x0041df80 (M142l-6 gap LAB; asm 39756-39774 read IN FULL this session): slot 0 of
// the CNetPacketLogger vtable 0x0053b708 (that rdata dword IS 0x0041df80 - rdata.c:509
// and gen_data image.c row 23190; object created at 0x0041cf0d-31 above, unk_08 = 0).
// Throttled transport pump: if timeGetTime() (IAT [0x006007b0], CALL EDI
// @0041df8a; RE_NOTES names the IAT) is NOT <= unk_08 (unsigned JBE @0041df8f), take
// ECX = *(void **)pOwner and, when non-NULL, call CNetTransport_UpdateAndDispatchQueues
// (0x0040ffe0, rebuilt net_transport.cpp:1291); then always re-arm (only after the
// take, per the 0041df9f second CALL EDI) unk_08 = timeGetTime() + 50 (ADD EAX,0x32).
void __attribute__((thiscall)) CNetPacketLogger_Tick(CNetPacketLogger *self, uint32_t a1, uint32_t a2, uint32_t a3) {
    (void)a1; (void)a2; (void)a3;                      // never read; RET 0xc pops them (0041dfa9)
    uint32_t now = (uint32_t)timeGetTime();            // 0041df82 MOV EDI,[0x006007b0] / CALL EDI
    if (now <= self->unk_08)                           // CMP EAX,[ESI+8] / JBE @0041df8c
        return;
    void *owner = self->pOwner;                        // MOV EAX,[ESI+4] @0041df91
    if (*(void **)owner != NULL)                       // MOV ECX,[EAX] / TEST / JZ @0041df94-98
        RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x0040ffe0)(*(void **)owner); // CALL 0x0040ffe0 @0041df9a
    self->unk_08 = (uint32_t)timeGetTime() + 50u;      // CALL EDI @0041df9f / ADD EAX,0x32 / MOV [ESI+8]
}
RE_REPLACE_SIG(0x0041df80, CNetPacketLogger_Tick, "d3dapp.cpp", "56578b3db0");

// NetOn*CallbackFn and CNetSessionFacade (0x90): mpsetup.h (one definition,
// work log 11.60).

#ifndef g_PeerSlotExcludeMasks
#define g_PeerSlotExcludeMasks g_PeerSlotClearMask_5423b8
#endif
#ifndef g_NetPeerMaskA
#define g_NetPeerMaskA         g_5745b4
#endif
#ifndef g_NetPeerMaskB
#define g_NetPeerMaskB         g_5745b8
#endif
#ifndef g_NetPeerMaskC
#define g_NetPeerMaskC         g_5745bc
#endif

#ifndef NetPeerMask_MaskOutPlayerSlot
#define NetPeerMask_MaskOutPlayerSlot                    RE_FUNC(void (__fastcall *)(int32_t), 0x00404510)
#endif
#ifndef CNetPlayerTable_FindSlotByDPID
#define CNetPlayerTable_FindSlotByDPID                   RE_FUNC(int32_t (__attribute__((thiscall)) *)(CNetPlayerTable *, uint32_t *), 0x00406310)
#endif
#ifndef NetSend_BroadcastPing_0B
#define NetSend_BroadcastPing_0B                                     RE_FUNC(void (__fastcall *)(void *, int32_t), 0x0040eb70)
#endif
#ifndef CDynArray_Create
#define CDynArray_Create                                 RE_FUNC(CDynArray *(__fastcall *)(int32_t, int32_t, int32_t, int32_t), 0x0040f900)
#endif
#ifndef CNetTransport_UpdateAndDispatchQueues
#define CNetTransport_UpdateAndDispatchQueues            RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x0040ffe0)
#endif
#ifndef CNetWorldSyncManager_ResetWorldState
#define CNetWorldSyncManager_ResetWorldState             RE_FUNC(int32_t (__attribute__((thiscall)) *)(CNetSessionFacade *), 0x0041cba0)
#endif
#ifndef CNetWorldSyncManager_AppendStatusDialogText
#define CNetWorldSyncManager_AppendStatusDialogText      RE_FUNC(void (__cdecl *)(CNetSessionFacade *, const char *, ...), 0x0041d860)
#endif
#ifndef CFreeListPool_ResetAndClear
#define CFreeListPool_ResetAndClear                                     RE_FUNC(void (__attribute__((thiscall)) *)(CNetObjectHashTable *), 0x0041dfb0)
#endif
#ifndef CNetPlayerTable_SetPlayerSlotField
#define CNetPlayerTable_SetPlayerSlotField               RE_FUNC(int32_t (__attribute__((thiscall)) *)(CNetPlayerTable *, int32_t, int32_t, uint32_t), 0x00412b30)
#endif
#ifndef CRT_malloc
#define CRT_malloc crt_malloc  // M124i bridge (was RE_FUNC at 0x005230f0)
#endif
#ifndef Mem_Free
#define Mem_Free crt_free  // M124i bridge (was RE_FUNC at 0x00523220)
#endif

// 0x0041bff0: __thiscall(CNetSessionFacade *this_), RET 0. Constructs the 0x90-byte CNetSessionFacade instance.
#undef CNetSessionFacade_Ctor  // M132b: thunk macro ends; rebuilt body (RE_REPLACE_SIG :4239) follows
CNetSessionFacade * __attribute__((thiscall)) CNetSessionFacade_Ctor(CNetSessionFacade *this_) {
    // 0041bff9: LEA EBP,[ESI + 0x38]
    CNetObjectHashTable *pHash = &this_->objectHash;
    // 0041c009: MOV dword ptr [EBP + 0x4],0x10
    pHash->nBlockCount = 0x10;
    // 0041c010: MOV dword ptr [EBP],EBX
    pHash->nElemSize = 0;
    // 0041c013: CALL 0x0040f900 (CDynArray_Create(4, 8, 4, 0))
    pHash->pSlabs = CDynArray_Create(4, 8, 4, 0);

    // 0041c018: MOV EDI,0x200
    int32_t nBuckets = 0x200;
    pHash->nBucketCount = 0x200;
    // 0041c02c: CALL 0x005230f0 (CRT_malloc(0x800))
    void *pBuckets = CRT_malloc(0x800);
    pHash->pBuckets = pBuckets;
    // 0041c03f: STOSD.REP ES:EDI (0x200 DWORDs = 0x800 bytes)
    memset(pBuckets, 0, 0x800);

    // 0041c041-0041c04d: determine power-of-two mask
    int32_t nTemp = nBuckets;
    do {
        nTemp >>= 1;
    } while ((nTemp & 1) == 0);

    // 0041c04f-0041c061
    if (nTemp == 1) {
        pHash->uBucketMask = (uint32_t)(pHash->nBucketCount - 1);
    } else {
        pHash->uBucketMask = 0;
    }

    // 0041c064-0041c0a6: clear session state fields
    this_->unk_08 = 0;
    this_->pTransport = NULL;
    this_->pMessageQueueMap = NULL;
    this_->bHostConfigured = 0;
    this_->nGameParamA = 0;
    this_->bIsTeamGame = 0;
    this_->nSavedMaxPlayers = 0;
    this_->hStatusDlg = NULL;
    this_->pCommandQueue36 = NULL;
    this_->pWorldSyncMgr = NULL;
    this_->pIgnoredDPIDs = NULL;
    this_->nConnectedPlayers = 0;
    this_->nMaxPlayers = 0;
    this_->bRejectNewPlayers = 0;
    this_->bManualStart = 0;
    this_->nConnectionStatus = 0;
    this_->bServerDown = 0;
    this_->bServerDownNotified = 0;

    // 0041c0ac: CALL 0x005230f0 (CRT_malloc(0x18))
    CDynArray *pIgnored = (CDynArray *)CRT_malloc(sizeof(CDynArray));
    if (pIgnored != NULL) {
        // 0041c0bc: CALL 0x005230f0 (CRT_malloc(0x20))
        void *pData = CRT_malloc(0x20);
        pIgnored->pData = pData;
        if (pData == NULL) {
            // 0041c0cd: CALL 0x00523220 (Mem_Free(pIgnored))
            Mem_Free(pIgnored);
            pIgnored = NULL;
        } else {
            // 0041c0de-0041c0fd: EDI = 1, initialize 8-element capacity array
            pIgnored->bZeroInit = 1;
            pIgnored->nCount = 0;
            pIgnored->nElemSize = 4;
            pIgnored->nCapacity = 8;
            pIgnored->nGrowBy = 2;
            memset(pData, 0, 0x20);
        }
    }
    // 0041c0ff: MOV [ESI + 0x34], EBX
    this_->pIgnoredDPIDs = pIgnored;

    // 0041c102-0041c119: clear bucket pointers table
    memset(pHash->pBuckets, 0, (size_t)pHash->nBucketCount * 4);
    // 0041c11d: CALL 0x0041dfb0
    CFreeListPool_ResetAndClear(pHash);
    // 0041c124: CALL 0x0041cba0
    CNetWorldSyncManager_ResetWorldState(this_);

    // 0041c12c-0041c13b: clear logger and callbacks
    this_->pPacketLogger = NULL;
    this_->pCallbackContext = NULL;
    this_->pfnOnJoin = NULL;
    this_->pfnOnLeave = NULL;
    this_->pfnOnServerDown = NULL;
    return this_;
}
RE_REPLACE_SIG(0x0041bff0, CNetSessionFacade_Ctor, "d3dapp.cpp", "515355568b");

#ifndef CNetWorldSyncManager_DisconnectSession
#define CNetWorldSyncManager_DisconnectSession           RE_FUNC(void (__attribute__((thiscall)) *)(CNetSessionFacade *, int32_t), 0x0041cd30)
#endif
#ifndef CDirectPlayLobby_Ctor
// rebuilt in src/game/net_transport.cpp:6181 (thiscall, RET 0xc); cross-TU RE_FUNC
#define CDirectPlayLobby_Ctor                            RE_FUNC(void *(__attribute__((thiscall)) *)(void *, void *, void *, void *), 0x00415f70)
#endif
#ifndef CNetPlayerTable_RegisterCallbacks
// rebuilt in src/game/net_transport.cpp:3577 (thiscall(table, ctx, cb0, cb1, cb2), RET 0x10)
#define CNetPlayerTable_RegisterCallbacks                RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *, void *, void *, void *), 0x00412a10)
#endif
#ifndef g_NetMessageQueueMapPtr
#endif


// 0x0041c150: __thiscall(CNetSessionFacade *this_, HWND hWndParent, HINSTANCE hInstance, uint32_t uWizardFlags, int32_t bShowDialog, int32_t nMaxPlayers, int32_t bAutoStart, uint32_t uJoinOnly), RET 0x1c. Resets the session, recreates the ignored-DPID array and message queue map, creates the DirectPlay lobby, reads the player name from the registry (fallback GetUserNameA, then "Player"), runs the connection wizard property sheet, saves the name back if it changed, creates the modeless status dialog (template 0x64, DLGPROC 0x0041d8e0 kept original), and registers the player-table callbacks. asm-checked IN FULL this session (all cites below).
#undef CNetWorldSyncManager_InitAndRunWizard  // M132b: thunk macro ends; rebuilt body (RE_REPLACE_SIG :4389) follows
int32_t __attribute__((thiscall)) CNetWorldSyncManager_InitAndRunWizard(
    CNetSessionFacade *this_,
    HWND hWndParent,        // arg1 [ESP+0xa4]
    HINSTANCE hInstance,    // arg2 [ESP+0xa8]
    uint32_t uWizardFlags,  // arg3 -> wizard ctor bAllowHost
    int32_t bShowDialog,    // arg4 [ESP+0xb0]
    int32_t nMaxPlayers,    // arg5 [ESP+0xb4]
    int32_t bAutoStart,     // arg6 [ESP+0xb8]
    uint32_t uJoinOnly)     // arg7 [ESP+0xbc] -> wizard ctor pfnErrorCallback
{
    CNetWorldSyncManager_DisconnectSession(this_, 0);   // 0041c15e-5f: PUSH 0; CALL 0x0041cd30 (thiscall RET 4)

    CDynArray *pOldIgnored = this_->pIgnoredDPIDs;      // 0041c16b: MOV ESI,[EBP+0x34]
    this_->nMaxPlayers = nMaxPlayers;                   // 0041c164-75: [ESP+0xb4] -> +0x1c
    this_->unk_08 = bShowDialog;                        // 0041c16e-83: [ESP+0xb0] -> +0x8
    this_->nConnectedPlayers = 0;                       // 0041c18b
    this_->bRejectNewPlayers = 0;                       // 0041c18e
    this_->bManualStart = (bAutoStart == 0) ? 1 : 0;    // 0041c178-91: [ESP+0xb8]; SETZ -> +0x28
    this_->nConnectionStatus = 0;                       // 0041c194
    this_->bServerDown = 0;                             // 0041c197 -> +0x7c
    this_->bServerDownNotified = 0;                     // 0041c19a -> +0x80

    if (pOldIgnored != NULL) {                          // 0041c1a0
        if (pOldIgnored->pData != NULL) {               // 0041c1a2-a6
            Mem_Free(pOldIgnored->pData);               // 0041c1a8-ae
        }
        Mem_Free(pOldIgnored);                          // 0041c1b1-b7
    }
    this_->pIgnoredDPIDs = CDynArray_Create(4, 8, 2, 1); // 0041c1ba-cd: ECX=4, EDX=8, PUSH 2,1; CALL 0x0040f900

    CNetObjectHashTable *pHash = &this_->objectHash;    // 0041c1cd: LEA EDX,[EBP+0x38]
    memset(pHash->pBuckets, 0, (size_t)pHash->nBucketCount * 4); // 0041c1d5-ea: REP STOSD + STOSB remainder
    CFreeListPool_ResetAndClear(pHash);                                // 0041c1ee: CALL 0x0041dfb0 (thiscall hash)
    CNetWorldSyncManager_ResetWorldState(this_);        // 0041c1f5: CALL 0x0041cba0

    void *pMapMem = Mem_Alloc(sizeof(CNetMessageQueueMap)); // 0041c1fa-01: PUSH 0x28; CALL 0x00523420
    CNetMessageQueueMap *pMap = (pMapMem != NULL)
        ? CNetMessageQueueMap_Ctor((CNetMessageQueueMap *)pMapMem, (void *)(uintptr_t)bShowDialog)
        : NULL;                                         // 0041c208-19: pOwner = arg4; CALL 0x004198e0 (RET 4)
    this_->pMessageQueueMap = pMap;                     // 0041c21d
    if (pMap == NULL) {                                 // 0041c220
        return 0;                                       // 0041c222-2e: RET 0x1c
    }
    g_NetMessageQueueMapPtr = pMap;                     // 0041c233: MOV [0x00574120],EAX

    void *pLobbyMem = Mem_Alloc(0x14);                    // 0041c231-38
    void *pLobby = (pLobbyMem != NULL)
        ? CDirectPlayLobby_Ctor(pLobbyMem, (void *)(uintptr_t)bShowDialog, g_p_574648, (void *)0x33)
        : NULL;                                         // 0041c244-55: PUSH 0x33, 0x574648, arg4; CALL 0x00415f70 (RET 0xc)
    if (pLobby == NULL) {                               // 0041c266
        CNetMessageQueueMap *pCurMap = this_->pMessageQueueMap;
        if (pCurMap != NULL) {                          // 0041c26d
            CNetMessageQueueMap_Dtor(pCurMap);          // 0041c273: CALL 0x004199f0
            Mem_Free(pCurMap);                          // 0041c278-7e
        }
        this_->pMessageQueueMap = NULL;                 // 0041c281
        return 0;                                       // 0041c288-94
    }

    // player name: registry "My name" (0x542524) under "Software\Kodiak...\1.00.000" (0x54252c),
    // else GetUserNameA, else "Player" (0x54251c); CRegistryKey (4 bytes) on the stack
    uint32_t regKey[2];
    Hook_RegCreateKey(regKey, SZ_SUBKEY_PATH, (HKEY)0x80000002); // 0041c297-a5: CALL 0x0041ab20 (RET 8)

    char szInitialName[64];                             // stack buffer [ESP+0x20]
    szInitialName[0] = '\0';                            // 0041c2bc
    if (CRegistryKey_QueryValue((CRegistryKey *)regKey, kStr_542524, 1, szInitialName, 0x3f) == 0) {
        DWORD dwSize = 0x3f;                            // 0041c2c4 [ESP+0x1c]
        GetUserNameA(szInitialName, &dwSize);           // 0041c2ca-dc: CALL [0x00600488]
    }                                                   // 0041c2c6: TEST EAX; JNZ skip on nonzero
    if (szInitialName[0] == '\0') {                     // 0041c2e2-e8
        strcpy(szInitialName, kStr_54251c); // 0041c2ea-0e: inline strlen + REP MOVSD/MOVSB
    } else {
        szInitialName[63] = '\0';                       // 0041c312: MOV byte [ESP+0x5f],0
    }
    CRegistryKey_Close((CRegistryKey *)regKey);         // 0041c317-1b: CALL 0x0041ab60

    void *pWizMem = Mem_Alloc(0x1f8);                     // 0041c320-2a
    CNetConnectionWizard *pWizard = (pWizMem != NULL)
        ? CNetConnectionWizard_Ctor((CNetConnectionWizard *)pWizMem, (CNetProviderFactory *)pLobby,
            g_p_5424d0, (int)uWizardFlags, this_->nMaxPlayers, szInitialName,
            0, SZ_SUBKEY_PATH, (NetErrorCallbackFn)(uintptr_t)uJoinOnly)
        : NULL;                                         // 0041c331-62: CALL 0x004172c0; arg order PUSH order
                                                        // pLobby, 0x5424d0, arg3, nMax, name, 0, 0x54252c, arg7

    char szOutName[64];                                 // stack buffer [ESP+0x60]
    typedef void *(__attribute__((thiscall)) *ScalarDtorFn)(void *, uint32_t); // same local typedef as DisconnectSession below
    if (pWizard != NULL) {                              // 0041c368
        void *pTransport = CNetConnectionWizard_RunPropertySheet(pWizard, hInstance, hWndParent, szOutName, 0x40);
                                                        // 0041c36a-83: PUSH 0x40, szOutName, arg1, arg2; CALL 0x00417410
        this_->pTransport = (CNetTransport *)pTransport; // 0041c38a-8d: store BEFORE test
        if (pTransport != NULL) {                       // 0041c38d
            if (strcmp(szOutName, szInitialName) != 0) { // 0041c3ca-3fd: inline byte-wise strcmp
                Hook_RegCreateKey(regKey, SZ_SUBKEY_PATH, (HKEY)0x80000002); // 0041c3ff-0d
                CRegistryKey_SetValue((CRegistryKey *)regKey, kStr_542524, 1,
                    (const BYTE *)szOutName, (DWORD)strlen(szOutName) + 1); // 0041c412-30: strlen via SCASB (incl NUL)
                CRegistryKey_Close((CRegistryKey *)regKey); // 0041c435-39
            }
            (*(ScalarDtorFn **)pWizard)[0](pWizard, 1); // 0041c43e-44: vtable[0](obj, 1)
            (*(ScalarDtorFn **)pLobby)[0](pLobby, 1);   // 0041c446-4e
            if (this_->hStatusDlg == NULL) {            // 0041c450-55
                // CreateDialogParamA(hInstance=arg2, 0x64, hWndParent=arg1, 0x0041d8e0 DLGPROC, 0) - Ghidra
                // swaps the first two; the push order at 0041c457-70 is right-to-left (PUSH 0, DLGPROC,
                // [ESP+0xa4]=arg1, 0x64, [ESP+0xa8]=arg2; CALL [0x00600718])
                this_->hStatusDlg = CreateDialogParamA(Strat_GetResourceModule(hInstance), MAKEINTRESOURCEA(0x64), hWndParent,
                    CB_STATUSDLG_0041D8E0, 0);
            }
            if (bAutoStart != 0) {                      // 0041c479-82: [ESP+0xb8]=arg6, NOT arg4
                ShowWindow(this_->hStatusDlg, SW_SHOWDEFAULT); // 0041c484-8a: PUSH 0xa; CALL [0x006006e4]
            }
            CNetWorldSyncManager_AppendStatusDialogText(this_, kStr_542504); // 0041c490-9b "Stratosphere startup.\n"
            if (this_->pTransport->bIsHost != 0) {      // 0041c49b-a9: [[EBP]+0x138]
                CNetWorldSyncManager_AppendStatusDialogText(this_, kStr_5424e0, this_->nMaxPlayers); // 0041c4ab-ba "Server started for %d players.\n"
            }
            this_->nSavedMaxPlayers = this_->nMaxPlayers; // 0041c4c0-d6
            CNetPlayerTable_RegisterCallbacks(&this_->pTransport->playerTable, this_,
                CB_JOIN_0041D650, CB_LEAVE_0041D670, CB_SRVDOWN_0041D690);
                                                        // 0041c4bd-d9: ECX=[EBP]+4; PUSH cb2,cb1,cb0,this_; CALL 0x00412a10 (RET 0x10)
            return 1;                                   // 0041c4e1: MOV EAX,1
        }
        (*(ScalarDtorFn **)pWizard)[0](pWizard, 1);     // 0041c38f-95: transport NULL path
    }
    (*(ScalarDtorFn **)pLobby)[0](pLobby, 1);           // 0041c397-9f: also reached when pWizard == NULL (JZ at 0041c368)

    CNetMessageQueueMap *pCurMap = this_->pMessageQueueMap; // 0041c3a1
    if (pCurMap != NULL) {
        CNetMessageQueueMap_Dtor(pCurMap);              // 0041c3aa
        Mem_Free(pCurMap);                              // 0041c3af-b5
    }
    this_->pMessageQueueMap = NULL;                     // 0041c3b8
    return 0;                                           // 0041c3bb-c7
}
RE_REPLACE_SIG(0x0041c150, CNetWorldSyncManager_InitAndRunWizard, "d3dapp.cpp", "81ec900000"); // exe bytes 81 ec 90 00 00 00 (SUB ESP,0x90)

// 0x0041c4f0: __thiscall(CNetSessionFacade *this_, int32_t *pInOutParamA, int32_t *pInOutIndividualMode), RET 0x8. Runs modal message/network loop waiting for players to connect and start the session.
int32_t __attribute__((thiscall)) CNetWorldSyncManager_WaitForHostStart(
    CNetSessionFacade *this_,
    int32_t *pInOutParamA,
    int32_t *pInOutIndividualMode)
{
    // 0041c4fb: MOV ECX,dword ptr [EAX + 0x138]
    if (this_->pTransport->bIsHost != 0) {
        if (pInOutParamA != NULL) {
            this_->nGameParamA = *pInOutParamA;
        }
        if (pInOutIndividualMode != NULL) {
            this_->bIsTeamGame = (*pInOutIndividualMode == 0) ? 1 : 0;
        }
        this_->bHostConfigured = 1;
        // 0041c532-0041c539: pick string based on bIsTeamGame
        const char *szMode = (this_->bIsTeamGame != 0) ? kStr_541660 : kStr_54166c;
        // 0041c549: CALL 0x0041d860 ("World %d %s.\r\n")
        CNetWorldSyncManager_AppendStatusDialogText(this_, kStr_542584, this_->nGameParamA, szMode);
    }

    // 0041c557: CALL 0x0041d860 ("Waiting for other players...")
    CNetWorldSyncManager_AppendStatusDialogText(this_, kStr_542564);
    uint32_t uNextDotTick = timeGetTime() + 500;
    MSG msg;

    for (;;) {
        // 0041c57a-0041c586: check connection status and host configuration
        if (this_->nConnectionStatus != 0 && this_->bHostConfigured != 0) {
            CNetPlayerTable *pTable = &this_->pTransport->playerTable;
            if (pTable->nLocalPlayerSlot >= 0) {
                break;
            }
            if (pTable->dpidLocalPlayer != 0) {
                // 0041c5a5: CALL 0x00406310 (FindSlotByDPID)
                int32_t nSlot = CNetPlayerTable_FindSlotByDPID(pTable, &pTable->dpidLocalPlayer);
                pTable->nLocalPlayerSlot = nSlot;
                if (nSlot >= 0) {
                    // 0041c5b3: CALL 0x00404510
                    NetPeerMask_MaskOutPlayerSlot(nSlot);
                }
            }
            if (pTable->nLocalPlayerSlot >= 0) {
                break;
            }
        }

        // 0041c5c5: CALL 0x0040ffe0
        CNetTransport_UpdateAndDispatchQueues(this_->pTransport);
        // 0041c5d7-0041c607: message pump
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }

        // 0041c613: CALL IsWindow(this_->hStatusDlg)
        if (!IsWindow(this_->hStatusDlg)) {
            break;
        }

        // 0041c619-0041c640: dot print tick
        if (timeGetTime() >= uNextDotTick) {
            CNetWorldSyncManager_AppendStatusDialogText(this_, kStr_542560);
            // A981j: 0x0041c634 MOV EAX,[ESP+0x18] + 0x0041c638 ADD ESP,8 name the SAME
            // local slot as the 0x0041c61f CMP EAX,[ESP+0x10] (IsWindow import pops its own
            // arg, timeGetTime none): uNextDotTick += 500, no second timeGetTime() call.
            uNextDotTick += 500;
        }
    }

    // 0041c64f-0041c665: verify dialog window and connection status != 2
    if (IsWindow(this_->hStatusDlg) && this_->nConnectionStatus != 2) {
        if (pInOutParamA != NULL) {
            *pInOutParamA = this_->nGameParamA;
        }
        if (pInOutIndividualMode != NULL) {
            *pInOutIndividualMode = (this_->bIsTeamGame == 0) ? 1 : 0;
        }

        CNetPlayerTable *pTable = &this_->pTransport->playerTable;
        int32_t nSlot = pTable->nLocalPlayerSlot;
        if (nSlot < 0) {
            if (pTable->dpidLocalPlayer != 0) {
                nSlot = CNetPlayerTable_FindSlotByDPID(pTable, &pTable->dpidLocalPlayer);
                pTable->nLocalPlayerSlot = nSlot;
                if (nSlot >= 0) {
                    uint32_t uMask = g_PeerSlotExcludeMasks[nSlot];
                    g_NetPeerMaskA &= uMask;
                    g_NetPeerMaskB &= uMask;
                    g_NetPeerMaskC &= uMask;
                }
            }
            nSlot = pTable->nLocalPlayerSlot;
        }

        // 0041c6e7: if nLocalSlot == 0, flush messages for 750 ms
        if (nSlot == 0) {
            uint32_t uEndTick = timeGetTime() + 750;
            while (timeGetTime() < uEndTick) {
                CNetTransport_UpdateAndDispatchQueues(this_->pTransport);
                while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
                    if (msg.message == WM_QUIT) {
                        break;
                    }
                    TranslateMessage(&msg);
                    DispatchMessageA(&msg);
                }
            }
        }

        // 0041c751-0041c76d: destroy dialog window
        if (this_->hStatusDlg != NULL) {
            if (IsWindow(this_->hStatusDlg)) {
                DestroyWindow(this_->hStatusDlg);
            }
            this_->hStatusDlg = NULL;
        }
        return 1;
    }

    // 0041c783-0041c792: failure path
    if (this_->pTransport->bIsHost != 0) {
        NetSend_BroadcastPing_0B(this_->pTransport, 2);
    }
    if (this_->hStatusDlg != NULL) {
        if (IsWindow(this_->hStatusDlg)) {
            DestroyWindow(this_->hStatusDlg);
        }
        this_->hStatusDlg = NULL;
    }
    return 0;
}
RE_REPLACE_SIG(0x0041c4f0, CNetWorldSyncManager_WaitForHostStart, "d3dapp.cpp", "83ec205355");

// 0x0041c7c0: __thiscall(CNetSessionFacade *this_), RET 0. Polls connection status and pumps network/Win32 messages during session startup.
#undef CNetWorldSyncManager_PollConnectionStatus  // M132b: thunk macro ends; rebuilt body (RE_REPLACE_SIG :4609) follows
int32_t __attribute__((thiscall)) CNetWorldSyncManager_PollConnectionStatus(CNetSessionFacade *this_)
{
    // asm 0x0041c7c0
    CNetPlayerTable *pTable = &this_->pTransport->playerTable;
    if (pTable->nLocalPlayerSlot < 0 && pTable->dpidLocalPlayer != 0) {
        int32_t nSlot = CNetPlayerTable_FindSlotByDPID(pTable, &pTable->dpidLocalPlayer);
        pTable->nLocalPlayerSlot = nSlot;
        if (nSlot >= 0) {
            uint32_t uMask = g_PeerSlotExcludeMasks[nSlot];
            g_NetPeerMaskA &= uMask;
            g_NetPeerMaskB &= uMask;
            g_NetPeerMaskC &= uMask;
        }
    }

    int32_t nLocalSlot = pTable->nLocalPlayerSlot;
    int32_t nPlayerNumber = -1;
    if (nLocalSlot >= 0 && this_->pTransport != NULL) {
        CNetPlayerTable *pTbl = &this_->pTransport->playerTable;
        int32_t bSlotActive = 0;
        int32_t nNum = 0;
        if (nLocalSlot < pTbl->nMaxPlayers) {
            EnterCriticalSection(&pTbl->cs);
            SNetPlayerTableEntry *pEntry = &pTbl->pSlots[nLocalSlot];
            nNum = pEntry->aSlotField[0];
            bSlotActive = (pEntry->dpid != 0) ? 1 : 0;
            LeaveCriticalSection(&pTbl->cs);
        } else {
            nNum = pTbl->nSlotFieldDefault;
            bSlotActive = 0;
        }
        if (bSlotActive != 0) {
            nPlayerNumber = nNum;
        }
    }

    if (this_->nConnectionStatus == 0 || nLocalSlot < 0 || nPlayerNumber < 0) {
        CNetTransport_UpdateAndDispatchQueues(this_->pTransport);
        MSG msg;
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
    }

    int32_t nStatus = this_->nConnectionStatus;
    if (nStatus == 2) {
        if (this_->pTransport->bIsHost != 0) {
            NetSend_BroadcastPing_0B(this_->pTransport, 2);
        }
        if (this_->hStatusDlg != NULL) {
            if (IsWindow(this_->hStatusDlg)) {
                DestroyWindow(this_->hStatusDlg);
            }
            this_->hStatusDlg = NULL;
        }
    } else if (nStatus == 1 && nLocalSlot >= 0) {
        if (this_->hStatusDlg != NULL) {
            if (IsWindow(this_->hStatusDlg)) {
                DestroyWindow(this_->hStatusDlg);
            }
            this_->hStatusDlg = NULL;
        }
    } else if (nStatus == 3) {
        if (this_->hStatusDlg != NULL) {
            if (IsWindow(this_->hStatusDlg)) {
                DestroyWindow(this_->hStatusDlg);
            }
            this_->hStatusDlg = NULL;
        }
    }

    if ((nLocalSlot < 0 || nPlayerNumber < 0) && this_->nConnectionStatus == 1) {
        return 0;
    }
    return this_->nConnectionStatus;
}
RE_REPLACE_SIG(0x0041c7c0, CNetWorldSyncManager_PollConnectionStatus, "d3dapp.cpp", "83ec245355");

// 0x0041c990: __thiscall(CNetSessionFacade *this_, void *pContext, NetOnJoinCallbackFn pfnOnJoin, NetOnLeaveCallbackFn pfnOnLeave, NetOnServerDownCallbackFn pfnOnServerDown), RET 0x10. Stores player join/leave/server-down callbacks and context pointer.
void __attribute__((thiscall)) CNetWorldSyncManager_SetCallbacks(
    CNetSessionFacade *this_,
    void *pContext,
    NetOnJoinCallbackFn pfnOnJoin,
    NetOnLeaveCallbackFn pfnOnLeave,
    NetOnServerDownCallbackFn pfnOnServerDown)
{
    // asm 0x0041c990
    this_->pCallbackContext = pContext;
    this_->pfnOnJoin = pfnOnJoin;
    this_->pfnOnLeave = pfnOnLeave;
    this_->pfnOnServerDown = pfnOnServerDown;
}
RE_REPLACE_SIG(0x0041c990, CNetWorldSyncManager_SetCallbacks, "d3dapp.cpp", "8b4424048b");

// 0x0041c9b0: __thiscall(CNetSessionFacade *this_, int32_t nPlayerNumber), RET 0x4. Searches the 4 player slots thread-safely for a matching player number.
int32_t __attribute__((thiscall)) CNetWorldSyncManager_FindSlotByPlayerNumber(
    CNetSessionFacade *this_,
    int32_t nPlayerNumber)
{
    // asm 0x0041c9b0
    if (this_->pTransport != NULL) {
        int32_t nSlot = 0;
        int32_t nByteOffset = 0;
        do {
            CNetPlayerTable *pTable = &this_->pTransport->playerTable;
            int32_t nNum;
            int32_t bActive;
            if (nByteOffset < 0 || nSlot >= pTable->nMaxPlayers) {
                nNum = pTable->nSlotFieldDefault;
                bActive = 0;
            } else {
                EnterCriticalSection(&pTable->cs);
                SNetPlayerTableEntry *pEntry = (SNetPlayerTableEntry *)((uint8_t *)pTable->pSlots + nByteOffset);
                nNum = pEntry->aSlotField[0];
                bActive = (pEntry->dpid != 0) ? 1 : 0;
                LeaveCriticalSection(&pTable->cs);
            }
            if (bActive != 0 && nNum == nPlayerNumber) {
                return nSlot;
            }
            nByteOffset += 0x20;
            nSlot++;
        } while (nByteOffset < 0x80);
    }
    return -1;
}
RE_REPLACE_SIG(0x0041c9b0, CNetWorldSyncManager_FindSlotByPlayerNumber, "d3dapp.cpp", "83ec088b01");

// 0x0041ca30: __thiscall(CNetSessionFacade *this_, int32_t nSlot), RET 0x4. Thread-safely retrieves the player number for a slot index (0..3).
int32_t __attribute__((thiscall)) CNetWorldSyncManager_GetPlayerNumberBySlot(
    CNetSessionFacade *this_,
    int32_t nSlot)
{
    // asm 0x0041ca30
    CNetTransport *pTransport = this_->pTransport;
    if (pTransport != NULL) {
        CNetPlayerTable *pTable = &pTransport->playerTable;
        int32_t nNum;
        int32_t bActive;
        if (nSlot < 0 || nSlot >= pTable->nMaxPlayers) {
            nNum = pTable->nSlotFieldDefault;
            bActive = 0;
        } else {
            EnterCriticalSection(&pTable->cs);
            SNetPlayerTableEntry *pEntry = &pTable->pSlots[nSlot];
            int32_t nEntryActive = pEntry->dpid;
            nNum = pEntry->aSlotField[0];
            bActive = (nEntryActive != 0) ? 1 : 0;
            LeaveCriticalSection(&pTable->cs);
        }
        if (bActive != 0) {
            return nNum;
        }
    }
    return -1;
}
RE_REPLACE_SIG(0x0041ca30, CNetWorldSyncManager_GetPlayerNumberBySlot, "d3dapp.cpp", "5356578b39");

// 0x0041ca90: __thiscall(CNetSessionFacade *this_, int32_t nSlot, uint32_t uValue), RET 0x8. Forwards field 0 update on a player slot to CNetPlayerTable_SetPlayerSlotField.
#undef CNetWorldSyncManager_SetPlayerSlotField0  // M132b: thunk macro ends; rebuilt body (RE_REPLACE_SIG :4703) follows
int32_t __attribute__((thiscall)) CNetWorldSyncManager_SetPlayerSlotField0(
    CNetSessionFacade *this_,
    int32_t nSlot,
    uint32_t uValue)
{
    // asm 0x0041ca90
    if (this_->pTransport != NULL) {
        return CNetPlayerTable_SetPlayerSlotField(&this_->pTransport->playerTable, nSlot, 0, uValue);
    }
    return 0;
}
RE_REPLACE_SIG(0x0041ca90, CNetWorldSyncManager_SetPlayerSlotField0, "d3dapp.cpp", "8b0185c074");

// 0x0041cac0: __fastcall(char *szOutBuffer, uint32_t uBufferSize), RET 0. Reads "My name" from HKLM registry, falling back to GetUserNameA or "Player".
int32_t __fastcall NetConfig_LoadPlayerNameFromRegistry(char *szOutBuffer, uint32_t uBufferSize)
{
    // asm 0x0041cac0
    uint32_t regKey[2];
    Hook_RegCreateKey(regKey, SZ_SUBKEY_PATH, (HKEY)0x80000002);
    szOutBuffer[0] = '\0';
    if (CRegistryKey_QueryValue((CRegistryKey *)regKey, kStr_542524, 1, szOutBuffer, uBufferSize) == 0) {
        DWORD dwSize = uBufferSize;
        GetUserNameA(szOutBuffer, &dwSize);
    }
    if (szOutBuffer[0] == '\0') {
        strcpy(szOutBuffer, kStr_54251c);
    } else {
        szOutBuffer[uBufferSize] = '\0';
    }
    CRegistryKey_Close((CRegistryKey *)regKey);
    return 1;
}
RE_REPLACE_SIG(0x0041cac0, NetConfig_LoadPlayerNameFromRegistry, "d3dapp.cpp", "83ec0c5356");

#ifndef g_NetSendSuppressed_573c2c
#endif
#ifndef g_bNetOpcodeTableInit_573d38
#endif
#ifndef g_abyWireOpcodeTable_573d3c
#endif
#ifndef imp_Sleep
typedef void (WINAPI *SleepFn)(DWORD);
#define imp_Sleep                    Sleep
#endif
#ifndef g_pfnTimeGetTime_6007b0
typedef DWORD (WINAPI *FnTimeGetTime)(void);
#define g_pfnTimeGetTime_6007b0      timeGetTime
#endif

#ifndef NetOpcodeTable_Initialize
#define NetOpcodeTable_Initialize                        RE_FUNC(void (__cdecl *)(void), 0x00407520)
#endif
#ifndef CNetPacketDispatcher_DestroyHandlerAt
#define CNetPacketDispatcher_DestroyHandlerAt            RE_FUNC(void (__attribute__((thiscall)) *)(CNetPacketDispatcher *, int32_t), 0x00411060)
#endif
#ifndef CRT_qsort
#define CRT_qsort crt_qsort  // M124i bridge (was RE_FUNC at 0x00528530)
#endif
// qsort comparator 0x00407850, rebuilt below (M127d-4); declared here because the
// qsort site at 0x0041cc4e (line ~4223) precedes the definition.
int __cdecl CNetHandlerEntry_Compare(const void *a, const void *b);
#ifndef CNetPacketDispatcher_InstantiateAllHandlers
#define CNetPacketDispatcher_InstantiateAllHandlers      RE_FUNC(void (__attribute__((thiscall)) *)(CNetPacketDispatcher *), 0x00413360)
#endif
#ifndef CNetPacketDispatcher_BinarySearchHandlerByOpcode
#define CNetPacketDispatcher_BinarySearchHandlerByOpcode RE_FUNC(CNetPacketHandlerEntry *(__attribute__((thiscall)) *)(CNetPacketDispatcher *, uint32_t), 0x00410fb0)
#endif
#ifndef CNetCommandQueue_Clear
#define CNetCommandQueue_Clear                           RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x0040e0b0)
#endif
#ifndef CNetWorldSyncManager_Dtor
#define CNetWorldSyncManager_Dtor                        RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00401350)
#endif
#ifndef CNetWorldSyncManager_Ctor
#define CNetWorldSyncManager_Ctor                        RE_FUNC(void *(__attribute__((thiscall)) *)(void *), 0x004011e0)
#endif
#ifndef CNetTransport_ClearAllUnreliableQueues
#define CNetTransport_ClearAllUnreliableQueues           RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004143c0)
#endif
#ifndef CNetTransport_CountPendingReliablePackets
#define CNetTransport_CountPendingReliablePackets        RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, int32_t), 0x00415230)
#endif
#ifndef VFS_RemoveListener
#define VFS_RemoveListener                               RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004de310)
#endif

// 0x0041cb50: __thiscall(const char *this_), RET 0. Writes player name string in ECX to "My name" under HKLM registry.
int32_t __attribute__((thiscall)) NetConfig_SavePlayerNameToRegistry(const char *this_) {
    // 0x0041cb50: SUB ESP, 8
    uint32_t regKey[2];
    // 0x0041cb57 - 0x0041cb65
    Hook_RegCreateKey(regKey, SZ_SUBKEY_PATH, (HKEY)0x80000002);
    // 0x0041cb6a - 0x0041cb82: SCASB.REPNE to get strlen, then SetValue "My name" (0x00542524)
    int32_t nResult = CRegistryKey_SetValue((CRegistryKey *)regKey, kStr_542524, 1, (const BYTE *)this_, (DWORD)strlen(this_) + 1);
    // 0x0041cb87 - 0x0041cb8d: Close key
    CRegistryKey_Close((CRegistryKey *)regKey);
    // 0x0041cb92: return nResult
    return nResult;
}
RE_REPLACE_SIG(0x0041cb50, NetConfig_SavePlayerNameToRegistry, "d3dapp.cpp", "83ec085657");

#ifdef CNetWorldSyncManager_ResetWorldState
#undef CNetWorldSyncManager_ResetWorldState
#endif

// 0x0041cba0: __thiscall(CNetSessionFacade *this_), RET 0. Resets pre-game sync state, resolves opcode 0x36 handler queue, and recreates CNetWorldSyncManager (+0x84).
int32_t __attribute__((thiscall)) CNetWorldSyncManager_ResetWorldState(CNetSessionFacade *this_) {
    // 0x0041cba5 - 0x0041cbc5
    this_->bPreGameSyncPaused = 1;
    this_->bLocalReadySent = 0;
    this_->anPlayerReady[0] = 0;
    this_->anPlayerReady[1] = 0;
    this_->anPlayerReady[2] = 0;
    this_->anPlayerReady[3] = 0;
    this_->uBattleStartTime = 0;
    g_NetSendSuppressed_573c2c = 1;

    // 0x0041cbca - 0x0041cbdb: check if pCommandQueue36 == NULL && pTransport != NULL
    if (this_->pCommandQueue36 == NULL && this_->pTransport != NULL) {
        // 0x0041cbe1 - 0x0041cbe9: initialize opcodes if needed
        if (g_bNetOpcodeTableInit_573d38 == 0) {
            NetOpcodeTable_Initialize();
        }
        // 0x0041cbee - 0x0041cbf7: lookup opcode 0x36 wire opcode
        uint8_t uWireOpcode = g_abyWireOpcodeTable_573d3c[0x36];
        // 0x0041cbfb - 0x0041cc04: pDispatcher (+0x8c)
        CNetPacketDispatcher *pDisp = this_->pTransport->pPacketDispatcher;
        void *pHandler = NULL;
        if (pDisp != NULL) {
            // 0x0041cc0c: check if dirty / needs rebuild
            if (pDisp->bNeedsRebuild != 0) {
                // 0x0041cc15 - 0x0041cc39: refresh entries from factory array
                CDynArray *pArr = pDisp->pArray;
                pDisp->pSortedTable = (pArr != NULL) ? (CNetPacketHandlerEntry *)pArr->pData : NULL;
                int32_t nCount = (pArr != NULL) ? pArr->nCount : 0;
                pDisp->nSortedCount = nCount;
                pDisp->bHasPreSendHooks = 0;
                pDisp->bHasPostSendHooks = 0;
                // 0x0041cc3e - 0x0041cc4c: destroy existing handlers
                for (int32_t i = 0; i < pDisp->nSortedCount; i++) {
                    CNetPacketDispatcher_DestroyHandlerAt(pDisp, i);
                }
                // 0x0041cc4e - 0x0041cc62: sort entries by opcode
                CRT_qsort(pDisp->pSortedTable, (size_t)pDisp->nSortedCount, sizeof(CNetPacketHandlerEntry), CNetHandlerEntry_Compare);
                // 0x0041cc65 - 0x0041cc67: instantiate all handlers
                CNetPacketDispatcher_InstantiateAllHandlers(pDisp);
                // 0x0041cc6c - 0x0041cca7: scan handler flags
                for (int32_t i = 0; i < pDisp->nSortedCount; i++) {
                    // 0x0041cc7b/0x0041cc89: MOV EDI,[EAX]; CMP [EDI+8],EBX / CMP
                    // [EDI+0xc],EBX with no TEST EDI,EDI - the original dereferences
                    // the handler object unconditionally (faults if it is NULL).
                    uint8_t *pInst = (uint8_t *)pDisp->pSortedTable[i].pHandlerObj;
                    if (*(uint32_t *)(pInst + 0x08) != 0) {
                        pDisp->bHasPreSendHooks = 1;
                    }
                    if (*(uint32_t *)(pInst + 0x0c) != 0) {
                        pDisp->bHasPostSendHooks = 1;
                    }
                    if (pDisp->bHasPreSendHooks != 0 && pDisp->bHasPostSendHooks != 0) {
                        break;
                    }
                }
                // 0x0041cca9
                pDisp->bNeedsRebuild = 0;
            }
            // 0x0041ccac - 0x0041ccc4: binary search handler by opcode
            CNetPacketHandlerEntry *pFound = CNetPacketDispatcher_BinarySearchHandlerByOpcode(pDisp, uWireOpcode);
            if (pFound != NULL) {
                pHandler = pFound->pHandlerObj;
            }
        }
        // 0x0041ccc8
        this_->pCommandQueue36 = pHandler;
    }

    // 0x0041ccce - 0x0041ccdd
    if (this_->pCommandQueue36 != NULL) {
        CNetCommandQueue_Clear(this_->pCommandQueue36);
    }

    // 0x0041ccdd - 0x0041ccf4: destroy old world sync manager
    if (this_->pWorldSyncMgr != NULL) {
        CNetWorldSyncManager_Dtor(this_->pWorldSyncMgr);
        Mem_Free(this_->pWorldSyncMgr);
    }

    // 0x0041ccf7 - 0x0041cd10: allocate and construct new world sync manager (size 0x34)
    void *pMem = Mem_Alloc(0x34);
    void *pNewSyncMgr = (pMem != NULL) ? CNetWorldSyncManager_Ctor(pMem) : NULL;
    this_->pWorldSyncMgr = pNewSyncMgr;
    // 0x0041cd12 - 0x0041cd24: return non-null status
    return (pNewSyncMgr != NULL) ? 1 : 0;
}
RE_REPLACE_SIG(0x0041cba0, CNetWorldSyncManager_ResetWorldState, "d3dapp.cpp", "5153558be9");

#ifdef CNetWorldSyncManager_DisconnectSession
#undef CNetWorldSyncManager_DisconnectSession   // RE_FUNC macro used by InitAndRunWizard; real body follows
#endif
// 0x0041cd30: __thiscall(CNetSessionFacade *this_, int32_t bFlushOutgoing), RET 0x4. Flushes pending reliable packets if requested, disables packet logger, closes transport, and frees message queue map.
int32_t __attribute__((thiscall)) CNetWorldSyncManager_DisconnectSession(
    CNetSessionFacade *this_,
    int32_t bFlushOutgoing)
{
    // 0x0041cd37 - 0x0041cd41: flush outgoing reliable packets if requested
    if (bFlushOutgoing != 0 && this_->pTransport != NULL) {
        // 0x0041cd43 - 0x0041cd4f
        g_NetSendSuppressed_573c2c = 1;
        CNetTransport_ClearAllUnreliableQueues(this_->pTransport);
        // 0x0041cd54 - 0x0041cd68: loop timeout 8000 ms (0x1f40)
        uint32_t uEndTick = g_pfnTimeGetTime_6007b0() + 8000;
        while (g_pfnTimeGetTime_6007b0() < uEndTick) {
            // 0x0041cd70 - 0x0041cd7b
            if (CNetTransport_CountPendingReliablePackets(this_->pTransport, 0) <= 0) {
                break;
            }
            // 0x0041cd7d - 0x0041cd86: pump queues and sleep 100 ms (0x64)
            CNetTransport_UpdateAndDispatchQueues(this_->pTransport);
            imp_Sleep(100);
        }
    }

    // 0x0041cd8e - 0x0041cdae: teardown packet logger (+0x8c)
    if (this_->pPacketLogger != NULL) {
        VFS_RemoveListener(this_->pPacketLogger);
        Mem_Free(this_->pPacketLogger);
        this_->pPacketLogger = NULL;
    }

    // 0x0041cdb4 - 0x0041cdcb: close and destroy transport (+0x00)
    if (this_->pTransport != NULL) {
        typedef void (__attribute__((thiscall)) *CloseFn)(void *);
        typedef void *(__attribute__((thiscall)) *ScalarDtorFn)(void *, uint32_t);
        ((CloseFn)(((void **)this_->pTransport->vtable)[1]))(this_->pTransport);
        if (this_->pTransport != NULL) {
            ((ScalarDtorFn)(((void **)this_->pTransport->vtable)[0]))(this_->pTransport, 1);
        }
        this_->pTransport = NULL;
    }

    // 0x0041cdcd - 0x0041cdea: teardown message queue map (+0x04)
    CNetMessageQueueMap *pMap = this_->pMessageQueueMap;
    this_->pCommandQueue36 = NULL;
    if (pMap != NULL) {
        CNetMessageQueueMap_Dtor(pMap);
        Mem_Free(pMap);
    }
    this_->pMessageQueueMap = NULL;
    // 0x0041cdf0: return 1
    return 1;
}
RE_REPLACE_SIG(0x0041cd30, CNetWorldSyncManager_DisconnectSession, "d3dapp.cpp", "8b44240453");

// ---- Milestone I99 chunk P086e: CNetSessionFacade shutdown/pump/sync cluster ----
// (prepared by AI Studio P086e_prep.txt, each fn asm-checked IN FULL against
//  decomp/strat_all.asm THIS session; all 7 NOT TESTABLE -> no self-tests)

#ifndef VFS_AddListener
#define VFS_AddListener                                      RE_FUNC(void (__attribute__((fastcall)) *)(void *), 0x004de2f0) // stats.cpp:224; RET 0 at 0041cf3b
#endif
#ifndef CNetWorldSyncManager_UpdatePreGameSync
#define CNetWorldSyncManager_UpdatePreGameSync                                         RE_FUNC(int32_t (__attribute__((thiscall)) *)(CNetSessionFacade *), 0x0041d920) // pre-game sync update; RET 0 (CALL 0041cf98, no ADD ESP)
#endif
#ifndef CNetWorldSyncManager_FlushInitialSpawns
#define CNetWorldSyncManager_FlushInitialSpawns              RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00401420) // rebuilt net_sync.cpp:486
#endif

#undef CNetWorldSyncManager_ShutdownAndDestroyGlobal  // H1: macro (d3dapp.cpp:3226) vs this definition
// 0x0041ce00: __fastcall(CNetSessionFacade **ppFacade, int32_t bFlushOutgoing), RET 0.
// Disconnects twice, then frees the facade: CALL 0x0041cd30 at 0041ce13 (PUSH EBX =
// callee-saved reg save popped at 0041cee7, PUSH EDX = flag; RET 0x4 cleans one arg) and
// at 0041ce27 with 0. +0x84 world-sync mgr: Dtor 0x00401350 (0041ce38) then Mem_Free;
// +0x34 pIgnoredDPIDs pair (0041ce46-62); +0x30 hStatusDlg: IsWindow [0x600714] then
// DestroyWindow [0x6006cc] iff nonzero, NULLed on BOTH paths (0041ce81); Mem_Free([+0x48]
// = objectHash.pBuckets) UNCONDITIONAL (0041ce84, no NULL gate - heap ptr always valid);
// +0x40 pSlabs: nCount=[+0x44] EDI, ppData EAX (0041ce8d-9e, NULL -> count 0), loop
// 0041cea6 frees ppData[i] i<count; then the pSlabs CDynArray pair (0041ceb7 reload);
// free(facade) 0041ced7; *ppFacade=NULL 0041cee0.
void __attribute__((fastcall)) CNetWorldSyncManager_ShutdownAndDestroyGlobal(
    CNetSessionFacade **ppFacade,
    int32_t bFlushOutgoing)
{
    if (*ppFacade != NULL) {                                            // 0041ce06-0b
        CNetWorldSyncManager_DisconnectSession(*ppFacade, bFlushOutgoing); // 0041ce11-13
        CNetSessionFacade *pFacade = *ppFacade;                         // 0041ce18 RE-READ
        if (pFacade != NULL) {                                          // 0041ce1b-1d
            CNetWorldSyncManager_DisconnectSession(pFacade, 0);         // 0041ce24-27
            if (pFacade->pWorldSyncMgr != NULL) {                       // 0041ce2c-34
                CNetWorldSyncManager_Dtor(pFacade->pWorldSyncMgr);      // 0041ce36-38 ECX=mgr
                Mem_Free(pFacade->pWorldSyncMgr);                       // 0041ce3d
            }
            CDynArray *pIgnored = pFacade->pIgnoredDPIDs;               // 0041ce46 [EBX+0x34]
            if (pIgnored != NULL) {
                if (pIgnored->pData != NULL) {                          // 0041ce4d
                    Mem_Free(pIgnored->pData);                          // 0041ce53
                }
                Mem_Free(pIgnored);                                     // 0041ce5c
            }
            if (pFacade->hStatusDlg != NULL) {                          // 0041ce65
                if (IsWindow(pFacade->hStatusDlg)) {                    // 0041ce6d
                    DestroyWindow(pFacade->hStatusDlg);                 // 0041ce7b
                }
                pFacade->hStatusDlg = NULL;                             // 0041ce81 both paths
            }
            Mem_Free(pFacade->objectHash.pBuckets);                     // 0041ce84 [+0x48] unguarded
            CDynArray *pSlabs = pFacade->objectHash.pSlabs;             // 0041ce8d [+0x40]
            int32_t nSlabCount = (pSlabs != NULL) ? pSlabs->nCount : 0; // 0041ce97 [pSlabs+4]
            void **ppSlabData = (pSlabs != NULL) ? (void **)pSlabs->pData : NULL; // 0041ce9e [pSlabs]
            for (int32_t i = 0; i < nSlabCount; i++) {                  // 0041cea0 TEST EDI JLE
                Mem_Free(ppSlabData[i]);                                // 0041cea6-eb
            }
            pSlabs = pFacade->objectHash.pSlabs;                        // 0041ceb7 RE-READ
            if (pSlabs != NULL) {
                if (pSlabs->pData != NULL) {                            // 0041cebe
                    Mem_Free(pSlabs->pData);                            // 0041cec4
                }
                Mem_Free(pSlabs);                                       // 0041cecd
            }
            Mem_Free(pFacade);                                          // 0041ced7
        }
        *ppFacade = NULL;                                               // 0041cee0
    }
    // 0041cee7 POP EBX / 0041cee8 POP EDI / POP EBP / RET: plain RET 0, ECX+EDX fastcall
}
RE_REPLACE_SIG(0x0041ce00, CNetWorldSyncManager_ShutdownAndDestroyGlobal, "d3dapp.cpp", "558be95733");
// H1: re-activate the renamed macro (same text as d3dapp.cpp:3226) right after the
// definition, so the later uses in this file keep calling the 0x0041ce00 VA (= A/B-able)
// and the machine code stays identical.
#define CNetWorldSyncManager_ShutdownAndDestroyGlobal RE_FUNC(void (__fastcall *)(CNetWorldSyncManager **, int32_t), 0x0041ce00)

// 0x0041cef0: __thiscall(CNetSessionFacade *this_), RET 0.
// MOV ECX,[ECX] (+0x00 pTransport); TEST/JZ 0041cef4; tail JMP 0x0040ffe0
// CNetTransport_UpdateAndDispatchQueues when non-NULL, else plain RET.
void __attribute__((thiscall)) CNetWorldSyncManager_PumpNetwork(CNetSessionFacade *this_) {
    if (this_->pTransport != NULL) {                        // 0041cef2-0x0041cef4
        CNetTransport_UpdateAndDispatchQueues(this_->pTransport); // 0041cef6 JMP (tail)
    }
}
RE_REPLACE_SIG(0x0041cef0, CNetWorldSyncManager_PumpNetwork, "d3dapp.cpp", "8b0985c974");

// 0x0041cf00: __thiscall(CNetSessionFacade *this_), RET 0.
// Gate +0x8c (JNZ 0041cf0b). Mem_Alloc(0xc) 0041cf0d-14; on NULL -> logger=NULL (0041cf2d);
// else vtable=0x0053b708 (+0x00, 0041cf1b), pOwner=this (+0x04, ESI), unk_08=0 (+0x08).
// Store +0x8c happens BEFORE the NULL test (0041cf2f-31); CALL 0x004de2f0 VFS_AddListener
// with ECX=logger only when non-NULL (0041cf39-3b). Plain RET (VFS_AddListener is RET 0).
void __attribute__((thiscall)) CNetWorldSyncManager_EnablePacketLogger(CNetSessionFacade *this_) {
    if (this_->pPacketLogger == NULL) {                                 // 0041cf03-0b
        CNetPacketLogger *pLogger = (CNetPacketLogger *)Mem_Alloc(sizeof(CNetPacketLogger)); // 0041cf0d
        if (pLogger != NULL) {                                          // 0041cf17-19
            pLogger->vtable = g_p_53b708;                       // 0041cf1b
            pLogger->pOwner = this_;                                    // 0041cf21
            pLogger->unk_08 = 0;                                        // 0041cf24
        } else {
            pLogger = NULL;                                             // 0041cf2d
        }
        this_->pPacketLogger = pLogger;                                 // 0041cf31 store-then-test
        if (pLogger != NULL) {                                          // 0041cf37
            VFS_AddListener(pLogger);                                   // 0041cf3b ECX=logger
        }
    }
}
RE_REPLACE_SIG(0x0041cf00, CNetWorldSyncManager_EnablePacketLogger, "d3dapp.cpp", "568bf18b86");

// 0x0041cf50: __thiscall(CNetSessionFacade *this_), RET 0.
// ECX=[+0x8c] once for gate+call (0041cf53-5b CALL 0x004de310 VFS_RemoveListener RET 0);
// free arg is a RE-READ of +0x8c (0041cf62); then +0x8c=0 (0041cf71).
void __attribute__((thiscall)) CNetWorldSyncManager_DisablePacketLogger(CNetSessionFacade *this_) {
    if (this_->pPacketLogger != NULL) {            // 0041cf53-5b
        VFS_RemoveListener(this_->pPacketLogger);  // 0041cf5d ECX=logger
        Mem_Free(this_->pPacketLogger);            // 0041cf62-69 RE-READ slot
        this_->pPacketLogger = NULL;               // 0041cf71
    }
}
RE_REPLACE_SIG(0x0041cf50, CNetWorldSyncManager_DisablePacketLogger, "d3dapp.cpp", "568bf18b8e");

// 0x0041cf80: __thiscall(CNetSessionFacade *this_), RET 0, EAX = result (caller
// renderqueue 004d0385 stores EAX -> g_nNetSyncResult_5be2f0). EBX=this.
// +0x00 pTransport NULL -> XOR EAX return 0 (0041cf85-8b). UpdateAndDispatchQueues
// (0041cf91). CNetWorldSyncManager_UpdatePreGameSync(this): EAX!=0 -> return 1 (0041cf9d-0041cfa9).
// CRT_malloc(8) iterator {nBucket@0 = -1, pNode@4 = 0}; NULL -> return 0 (0041cfb6-b8;
// the second CMP ESI,EDI @0041cfba feeds the JZ @0041cfc5, same NULL exit).
// Outer re-reads pMap = [EBX+0x4] each spawn (0041cfc7). Bucket-chain walk over
// CNetMessageQueueEntry (NEXT = +0x1C pNextBucket, 0041cfd1): if node NULL, advance
// while node==NULL && nBucket < (int)[EDX+0x1C]-1 (DEC ECX + signed JGE 0041cfe4,
// uBucketCount cast), ppBuckets = [EDX+0x20] re-read per step (0041cfe9).
// Node NULL -> free(ESI) + XOR EAX return 0 (0041d014). [+0x08] != 0 -> skip, back to
// 0041cfca (0041cffe JNZ; slot named uLastReceiveTick in this TU but used here as the
// "not yet spawned" marker). Else store 0 to +0x08 (no-op quirk, 0041d008) and CALL
// 0x0041a830 (ECX=node) = CNetMessageQueueEntry_SpawnRemoteEffect, then JMP outer.
struct CNetHashIter8 { int32_t nBucket; CNetMessageQueueEntry *pNode; }; // CRT_malloc(8) 0041cfaa
int32_t __attribute__((thiscall)) CNetWorldSyncManager_TickWorldSync(CNetSessionFacade *this_) {
    if (this_->pTransport == NULL) {                           // 0041cf85-8b
        return 0;
    }
    CNetTransport_UpdateAndDispatchQueues(this_->pTransport);  // 0041cf91
    if (CNetWorldSyncManager_UpdatePreGameSync(this_) != 0) {                            // 0041cf96-9f
        return 1;
    }
    CNetHashIter8 *pIter = (CNetHashIter8 *)CRT_malloc(8);     // 0041cfaa
    if (pIter == NULL) {                                       // 0041cfb6
        return 0;
    }
    pIter->nBucket = -1;                                       // 0041cfbc
    pIter->pNode = NULL;                                       // 0041cfc2
    for (;;) {
        CNetMessageQueueMap *pMap = this_->pMessageQueueMap;   // 0041cfc7 RE-READ
        do {
            if (pIter->pNode != NULL) {                        // 0041cfcd
                pIter->pNode = pIter->pNode->pNextBucket;      // 0041cfd1-74 [+0x1C]
            }
            while (pIter->pNode == NULL &&
                   pIter->nBucket < (int32_t)pMap->uBucketCount - 1) { // 0041cfdc-e4
                pIter->nBucket++;                              // 0041cfe6-67
                pIter->pNode = pMap->ppBuckets[pIter->nBucket]; // 0041cfe9-ef [+0x20]
            }
            if (pIter->pNode == NULL) {                        // 0041cff6-9b
                Mem_Free(pIter);                               // 0041d014
                return 0;
            }
        } while (pIter->pNode->uLastReceiveTick != 0);         // 0041cffe-00 [+0x08]
        pIter->pNode->uLastReceiveTick = 0;                    // 0041d008 (already 0)
        CNetMessageQueueEntry_SpawnRemoteEffect(pIter->pNode); // 0041d00d ECX=node
    }
}
RE_REPLACE_SIG(0x0041cf80, CNetWorldSyncManager_TickWorldSync, "d3dapp.cpp", "538bd95657");

// 0x0041d030: __thiscall(CNetSessionFacade *this_), RET 0.
// CMP [ECX],0 gate +0x00 pTransport (0041d030-33); [ECX+0x60] bPreGameSyncPaused must be
// 0 (0041d035-3a); ECX=[ECX+4] pMessageQueueMap, PUSH 0x20, CALL 0x00419aa0 (RET 0x4, no
// ADD ESP) = CNetMessageQueueMap_PurgeStaleQueues; JLE done iff EAX <= 0 (0041d046-48);
// tail JMP 0x0041a960 = EffectManager_PurgeOrphanedRemoteEffects.
void __attribute__((thiscall)) CNetWorldSyncManager_PurgeStaleObjects(CNetSessionFacade *this_) {
    if (this_->pTransport != NULL && this_->bPreGameSyncPaused == 0) { // 0041d030-3a
        if (CNetMessageQueueMap_PurgeStaleQueues(this_->pMessageQueueMap, 0x20) > 0) { // 0041d03c-48
            EffectManager_PurgeOrphanedRemoteEffects();                 // 0041d04a JMP (tail)
        }
    }
}
RE_REPLACE_SIG(0x0041d030, CNetWorldSyncManager_PurgeStaleObjects, "d3dapp.cpp", "833900741a");

// 0x0041d050: __thiscall(CNetSessionFacade *this_, int32_t bFlushAndActivate), RET 0x4,
// EAX ALWAYS 1 (MOV EAX,1 at 0041d063 and 0041d077). Canonical name per
// docs/ai_analysis_index.md:128 (SetWorldSyncActive, NOT EnableChat; explore.cpp:4420
// macro still says CNetWorldSyncManager_EnableChat - rename at next explore merge).
// Non-zero path: ECX=[this+0x84] pWorldSyncMgr, CALL 0x00401420 FlushInitialSpawns
// (REPLACEd in net_sync.cpp:486; RET 0, no ADD ESP at 0041d05e).
// Zero path: EAX=[this+0x84]; MOV [EAX],0 clears the manager's FIRST DWORD (+0x00, the
// sync-active flag) with NO NULL gate - faithful AV quirk (0041d06b-71).
int32_t __attribute__((thiscall)) CNetWorldSyncManager_SetWorldSyncActive(
    CNetSessionFacade *this_,
    int32_t bFlushAndActivate)
{
    if (bFlushAndActivate != 0) {                                       // 0041d050-56
        CNetWorldSyncManager_FlushInitialSpawns(this_->pWorldSyncMgr);  // 0041d058-5e
    } else {
        *(int32_t *)this_->pWorldSyncMgr = 0;                           // 0041d06b-71 unguarded
    }
    return 1;                                                           // 0041d063 / 0041d077
}
RE_REPLACE_SIG(0x0041d050, CNetWorldSyncManager_SetWorldSyncActive, "d3dapp.cpp", "8b44240485");

#ifndef CNetPacketDispatcher_InstantiateHandlerAt
#define CNetPacketDispatcher_InstantiateHandlerAt  RE_FUNC(void (__attribute__((thiscall)) *)(CNetPacketDispatcher *, int32_t), 0x00411000)
#endif
// M127d-4: rebuilt qsort comparator at 0x00407850 (asm label LAB_00407850; Ghidra made no
// function because every reference is a PUSH imm, not a CALL). asm 00407850-5e:
//   MOV EAX,[ESP+0x4]; MOV ECX,[ESP+0x8]; MOV EAX,[EAX]; MOV EDX,[ECX]; SUB EAX,EDX; RET
// = compare the first dword of the two elements and return the wrapped 32-bit difference.
// Works for stride 0xc CNetPacketHandlerEntry (uWireOpcode at +0x00) and for the stride-4
// key arrays (terrain.cpp 0x00460692, mpsetup, scriptvm): the key is always at +0x00.
// NOT HOOKED: check_hooks.py rule (a) rejects a hook at a VA that is not a function entry
// in decomp/functions.tsv / tools/scripts/extra_entries.tsv, and that TSV is owner-only
// (RE_NOTES "Checker proposals" asks for 6 rows there). Every rebuilt caller in src/ calls
// this function by C name instead (M127d-4 option (b) wiring); the still-original code
// paths keep using the 1998 machine code, which this body reproduces.
int __cdecl CNetHandlerEntry_Compare(const void *a, const void *b)
{
    return (int)(*(const uint32_t *)a - *(const uint32_t *)b);   // 00407858-5c
}
#ifndef CNetFileTransferManager_SendFile
// thiscall ECX=handler, 6 stack args, RET 0x18 (no ADD ESP after CALL at 0041d210)
#define CNetFileTransferManager_SendFile           RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, void *, const uint32_t *, void *, void *, const char *, const char *), 0x00409820)
#endif

// 0x0041d080: __thiscall(CNetSessionFacade *this_, const uint32_t *pPeerMask, const char *pszFile,
// int32_t flag), RET 0xc. Sends a file through the opcode-0x32 packet handler and blocks,
// pumping the network queues, until the transfer's status resolves.
int32_t __attribute__((thiscall)) CNetWorldSyncManager_SendFileBlocking(
    CNetSessionFacade *this_,
    const uint32_t *pPeerMask,
    const char *pszFile,
    int32_t flag)
{
    if (this_->pTransport == NULL) {                 // 0041d08b-9f
        return 0;
    }
    if (*pPeerMask == 0) {                           // 0041d0a2-b6
        return 1;
    }
    if (g_bNetOpcodeTableInit_573d38 == 0) {          // 0041d0b9-bf
        NetOpcodeTable_Initialize();                 // 0041d0c1
    }
    // 0041d0c6-d7: wire opcode for slot 0x32 (MOV BL -> EBX, zero-extended byte),
    // dispatcher = pTransport->+0x8c
    uint32_t uWireOpcode = g_abyWireOpcodeTable_573d3c[0x32];
    CNetPacketDispatcher *pDisp = this_->pTransport->pPacketDispatcher;
    void *pHandler = NULL;
    if (pDisp != NULL) {                             // 0041d0da JZ -> 0041d1d4
        if (pDisp->bNeedsRebuild != 0) {            // 0041d0e2 CMP [ESI+0xc]
            // 0041d0eb-10d: unpack the factory CDynArray into the cached view
            CDynArray *pArr = pDisp->pArray;
            pDisp->pSortedTable = (pArr != NULL) ? (CNetPacketHandlerEntry *)pArr->pData : NULL; // 0041d0f1-0f9
            pDisp->nSortedCount = (pArr != NULL) ? pArr->nCount : 0;                             // 0041d0fc-107
            pDisp->bHasPreSendHooks = 0;                     // 0041d10a
            pDisp->bHasPostSendHooks = 0;                     // 0041d10d
            for (int32_t i = 0; i < pDisp->nSortedCount; i++) {           // 0041d110 JLE guard
                CNetPacketDispatcher_DestroyHandlerAt(pDisp, i);          // 0041d112-115
            }
            // 0041d122-139: sort the 0xc-stride entries by wire opcode
            CRT_qsort(pDisp->pSortedTable, (size_t)pDisp->nSortedCount, 0xc, CNetHandlerEntry_Compare);
            for (int32_t i = 0; i < pDisp->nSortedCount; i++) {           // 0041d13e JLE guard
                CNetPacketDispatcher_InstantiateHandlerAt(pDisp, i);      // 0041d142-145
            }
            // 0041d152-92: scan instantiated handlers; the instance (entry->pHandlerObj)
            // is dereferenced +8/+0xc UNGUARDED (faithful, like the asm)
            for (int32_t i = 0; i < pDisp->nSortedCount; i++) {
                int32_t *pInst = (int32_t *)pDisp->pSortedTable[i].pHandlerObj;
                if (pInst[2] != 0) { pDisp->bHasPreSendHooks = 1; }                          // 0041d168-16e
                if (pInst[3] != 0) { pDisp->bHasPostSendHooks = 1; }                          // 0041d171-179
                if (pDisp->bHasPreSendHooks != 0 && pDisp->bHasPostSendHooks != 0) break;               // 0041d17c-188
            }
            pDisp->bNeedsRebuild = 0;             // 0041d196
        }
        // 0041d19d-1cb: unsigned binary search over pSortedTable[nSortedCount] on entry.opcode
        int32_t nLow = 0;
        int32_t nHigh = pDisp->nSortedCount - 1;   // 0041d1a2 DEC; JS guard 0041d1a3
        CNetPacketHandlerEntry *pFound = NULL;
        while (nLow <= nHigh) {                    // 0041d1c5-1c7 JGE
            int32_t nMid = (nHigh + nLow) >> 1;    // 0041d1a8-lea/SAR
            uint32_t uMidOp = pDisp->pSortedTable[nMid].uWireOpcode; // 0041d1b0 [ESI+mid*0xc]
            if (uMidOp == uWireOpcode) {           // 0041d1b3-1b5 (d255: &entry)
                pFound = &pDisp->pSortedTable[nMid];
                break;
            }
            if (uMidOp < uWireOpcode) {            // 0041d1bb JNC: >= -> shrink high
                nLow = nMid + 1;
            } else {
                nHigh = nMid - 1;
            }
        }
        if (pFound != NULL) {
            pHandler = pFound->pHandlerObj;        // 0041d1cb-d2 MOV ECX,[EAX+8]
        }
    }
    if (pHandler == NULL) {                        // 0041d1d6-e3
        return 0;
    }
    // 0041d1e6-210: push (pTransport, pPeerMask, cb, &nStatus, pszFile, flag); the cb
    // 0x0041d260 is a 32-byte stub (if arg1<0: *ECX=(arg2!=0); RET 8) left ORIGINAL -
    // it sits at 0x41d260, past this hook's 5 patched bytes.
    int32_t nStatus = -1;                          // 0041d203 MOV [ESP+0x28],-1
    if (CNetFileTransferManager_SendFile(pHandler, this_->pTransport, pPeerMask,
            CB_FILESTATUS_0041D260, &nStatus, pszFile, (const char *)(intptr_t)flag) == 0) {
        return 0;                                  // 0041d214-1b
    }
    // 0041d21e-40: block until the stub resolves the status slot, pumping the queues
    while (nStatus == -1) {
        CNetTransport_UpdateAndDispatchQueues(this_->pTransport); // 0041d230 CALL 0x40ffe0
        imp_Sleep(50);                             // 0041d235-37 PUSH 0x32; CALL [0x600570]
    }
    return (nStatus != 0) ? 1 : 0;                 // 0041d242-52 XOR ECX; TEST/SETNZ
}
RE_REPLACE_SIG(0x0041d080, CNetWorldSyncManager_SendFileBlocking, "d3dapp.cpp", "83ec085355");

#ifndef NetSend_BroadcastOpcode_0A
#define NetSend_BroadcastOpcode_0A                 RE_FUNC(void (__fastcall *)(void *, uint32_t, void *), 0x0040f260)
#endif
#ifndef NetSend_DirectDPIDPing_0B
#define NetSend_DirectDPIDPing_0B                               RE_FUNC(void (__fastcall *)(void *, uint32_t, int32_t), 0x0040ebc0)
#endif

// 0x0041d280: __thiscall(CNetSessionFacade *this_, int32_t nSlot, uint32_t uDPID,
// const char *szPlayerName, int32_t bIsSpectator), RET 0x10. Host-side join handling:
// runs the on-join callback, rejects (DPID -> pIgnoredDPIDs + notify 3) or counts the
// player in, may start the game, and logs the join.
void __attribute__((thiscall)) CNetWorldSyncManager_OnPlayerJoined(
    CNetSessionFacade *this_,
    int32_t nSlot,
    uint32_t uDPID,
    const char *szPlayerName,
    int32_t bIsSpectator)
{
    if (bIsSpectator != 0) {                       // 0041d280-8c
        return;
    }
    int32_t bRejectedByCallback = 0;               // 0041d292-2b1 NEG/SBB/INC
    if (this_->pfnOnJoin != NULL) {                // +0x50
        int32_t nAllowed = this_->pfnOnJoin(this_->pCallbackContext, nSlot, szPlayerName);
        bRejectedByCallback = (nAllowed == 0) ? 1 : 0;
    }
    // 0041d2b2-cd: reject if callback denied, bRejectNewPlayers(+0x24), or full
    if (bRejectedByCallback != 0 || this_->bRejectNewPlayers != 0 ||
        this_->nConnectedPlayers == this_->nMaxPlayers) {
        // 0041d36e-79: EDX = uDPID VALUE (MOV EDX,EDI), ECX=pIgnoredDPIDs(+0x34), idx -1
        CDynArray_InsertAt(this_->pIgnoredDPIDs, (const void *)(uintptr_t)uDPID, -1);
        if (this_->pTransport->bIsHost != 0) {     // 0041d37e-88
            NetSend_DirectDPIDPing_0B(this_->pTransport, uDPID, 3); // 0041d38a-8e
        }
        return;
    }
    // 0041d2d3-d6: nConnectedPlayers++ (value+1 kept in EAX, nMax in EDX)
    int32_t nConnected = this_->nConnectedPlayers + 1;
    this_->nConnectedPlayers = nConnected;
    if (this_->pTransport->bIsHost != 0) {         // 0041d2d9-e1
        int32_t bManual = this_->bManualStart;     // +0x28
        if (bManual != 0 || nConnected == this_->nMaxPlayers) { // 0041d2e3-f4
            if (bManual == 0 || nConnected == this_->nMaxPlayers) {
                CNetWorldSyncManager_AppendStatusDialogText(this_, kStr_5425d4); // 0041d2f6-301
            }
            NetSend_BroadcastPing_0B(this_->pTransport, 1);    // 0041d304-0b
            this_->nConnectionStatus = 1;          // 0041d310 +0x2c
        }
    }
    // 0041d317-2e: server slot message and early return
    if (nSlot == 0) {
        CNetWorldSyncManager_AppendStatusDialogText(this_, kStr_5425bc, szPlayerName);
        return;
    }
    // 0041d331-39
    CNetWorldSyncManager_AppendStatusDialogText(this_, kStr_542594, szPlayerName, nSlot);
    if (this_->pTransport->bIsHost == 0) {         // 0041d33e-4b
        return;
    }
    if (this_->bManualStart != 0) {                // 0041d34d-52
        return;
    }
    // 0041d354-62: fastcall ECX=pTransport (unchanged since 0041d33e), EDX=uDPID
    // ([ESP+0x1c] after the PUSH = arg2), stack = g_NetSession_574644 value + 0xc BYTES
    NetSend_BroadcastOpcode_0A(this_->pTransport, uDPID, (char *)g_NetSession_574644 + 0x0C);
}
RE_REPLACE_SIG(0x0041d280, CNetWorldSyncManager_OnPlayerJoined, "d3dapp.cpp", "8b44241053");

#ifndef g_pModal573bbc
#endif
#ifndef g_GameMode_5ba2dc
#endif
#ifndef g_GameStats_5bc4a8
#endif
#ifndef CNetChatManager_FormatAndDisplayChat
#define CNetChatManager_FormatAndDisplayChat RE_FUNC(int (__attribute__((thiscall)) *)(void *, int32_t, int32_t, const char *), 0x00403f70)
#endif
#ifndef NetObserverCamera_SetSlotActive
#define NetObserverCamera_SetSlotActive      RE_FUNC(void (__fastcall *)(int32_t, int32_t), 0x00405a70)
#endif

// 0x0041d3a0: __thiscall(CNetSessionFacade *this_, int32_t nSlot, const uint32_t *pDPID,
// const char *szPlayerName, int32_t bIsSpectator), RET 0x10. Leave handling: ignored-DPID
// bookkeeping, leave callback, count--, status/chat log ("server is down" for slot 0),
// observer-camera slot, game-stats entry clear, and the server-down callback.
void __attribute__((thiscall)) CNetWorldSyncManager_OnPlayerLeft(
    CNetSessionFacade *this_,
    int32_t nSlot,
    const uint32_t *pDPID,
    const char *szPlayerName,
    int32_t bIsSpectator)
{
    if (bIsSpectator != 0) {                        // 0041d3a0-8c (before SUB ESP,0xa4)
        return;
    }
    int32_t bIsHostSlot = (nSlot == 0) ? 1 : 0;     // 0041d3b8-c6 TEST arg1; SETZ BL
    // 0041d3bf-f9: linear search of pIgnoredDPIDs(+0x34) for *pDPID at FIXED 4-byte
    // stride (ADD ECX,0x4 - not nElemSize; faithful). nCount/pData NULL-guarded.
    CDynArray *pIgn = this_->pIgnoredDPIDs;
    int32_t nCount = (pIgn != NULL) ? pIgn->nCount : 0;   // 0041d3cd
    uint32_t *pData = (pIgn != NULL) ? (uint32_t *)pIgn->pData : NULL; // 0041d3dc
    int32_t nFoundIdx = -1;
    if (nCount > 0) {                               // 0041d3e2 JLE
        for (int32_t i = 0; i < nCount; i++) {
            if (pData[i] == *pDPID) { nFoundIdx = i; break; } // 0041d3ed-ef
        }
    }
    int32_t bWasIgnored = (nFoundIdx >= 0) ? 1 : 0; // 0041d3f9 SETGE
    // 0041d40f-2a: leave callback only if set, NOT ignored, and not the host slot
    if (this_->pfnOnLeave != NULL && bWasIgnored == 0 && nSlot != 0) {
        this_->pfnOnLeave(this_->pCallbackContext, szPlayerName); // thiscall RET 4
    }
    // 0041d42c-35: nConnectedPlayers-- UNCONDITIONALLY (+0x20)
    this_->nConnectedPlayers--;
    if (bWasIgnored == 0) {                         // 0041d435 JNZ -> 0041d4cf
        if (IsWindow(this_->hStatusDlg)) {          // 0041d43b-48 CALL [0x00600714]
            // 0041d447-55: (this, 0x542640 "\n%s has left the game.", name)
            CNetWorldSyncManager_AppendStatusDialogText(this_, kStr_542640, szPlayerName);
            if (bIsHostSlot != 0) {                 // 0041d458-67
                CNetWorldSyncManager_AppendStatusDialogText(this_, kStr_542628);
            }
        } else {
            char szMsg[160];                        // 0041d46c LEA EAX,[ESP+0x18] frame buf
            wsprintfA(szMsg, kStr_542610, szPlayerName); // CALL [0x00600728]
            // 0041d47c-8e: thiscall ECX=g_pModal573bbc, (-1, 2, szMsg)
            CNetChatManager_FormatAndDisplayChat(g_pModal573bbc, -1, 2, szMsg);
            if (bIsHostSlot != 0) {                 // 0041d493
                CNetChatManager_FormatAndDisplayChat(g_pModal573bbc, -1, 2, kStr_5425ec);
                this_->bServerDown = 1;             // 0041d4b3 STORED even if pfn NULL (quirk)
                this_->bServerDownNotified = 0;     // 0041d4b8
                if (this_->pfnOnServerDown != NULL) {
                    this_->bServerDownNotified = 1; // 0041d4c4
                    this_->pfnOnServerDown(this_->pCallbackContext); // 0041d4ca-cd
                }
            }
        }
    }
    // 0041d4cf-568: observer camera slot 0..3, and (g_GameMode_5ba2dc==8) game-stats clear
    if (nSlot >= 0 && nSlot < 4) {                  // 0041d4d8 JL / d4e1 JGE
        NetObserverCamera_SetSlotActive(nSlot, 0);  // 0041d4e7-4e9 fastcall ECX,EDX
        if (g_GameMode_5ba2dc == 8 && g_GameStats_5bc4a8 != NULL) { // 0041d4ee-4fe
            int32_t nPlayerNumber = -1;
            CNetTransport *pT = this_->pTransport;  // 0041d500
            if (pT != NULL) {
                CNetPlayerTable *pTable = &pT->playerTable; // csLock = transport+0x34
                int32_t nNum, bActive;
                if (nSlot < pTable->nMaxPlayers) {    // 0041d511 JGE -> d540
                    EnterCriticalSection(&pTable->cs);   // CALL [0x0060058c]
                    SNetPlayerTableEntry *pE = &pTable->pSlots[nSlot]; // 0x20 stride
                    bActive = (pE->dpid != 0) ? 1 : 0;
                    nNum = pE->aSlotField[0];       // +0x18
                    LeaveCriticalSection(&pTable->cs);   // CALL [0x00600618]
                } else {
                    nNum = pTable->nSlotFieldDefault; // transport+0x18
                    bActive = 0;
                }
                if (bActive != 0) { nPlayerNumber = nNum; } // 0041d545-4b
            }
            if (nPlayerNumber >= 0) {               // 0041d550-552 JL skip
                uint8_t *pStatTable = *(uint8_t **)((uint8_t *)g_GameStats_5bc4a8 + 0x28);
                pStatTable[nPlayerNumber * 0xB4 + 0x55] = 0xFF; // 0041d554-63
            }
        }
    }
    // 0041d568-607: if ignored: SEARCH AGAIN fresh, then erase that element
    // (memmove tail, nCount--, zero the tail slot iff bZeroInit)
    if (bWasIgnored != 0) {
        pIgn = this_->pIgnoredDPIDs;                // 0041d570 re-read
        nCount = (pIgn != NULL) ? pIgn->nCount : 0;
        pData = (pIgn != NULL) ? (uint32_t *)pIgn->pData : NULL;
        nFoundIdx = -1;
        if (nCount > 0) {                           // 0041d58c JLE
            for (int32_t i = 0; i < nCount; i++) {
                if (pData[i] == *pDPID) { nFoundIdx = i; break; } // 0041d597-99 (d645)
            }
        }
        if (nFoundIdx >= 0 && pIgn != NULL && nFoundIdx < pIgn->nCount) { // 0041d5aa-b7
            int32_t nElem = pIgn->nElemSize;        // 0041d5b9
            uint8_t *pElem = (uint8_t *)pIgn->pData + (size_t)nFoundIdx * (size_t)nElem;
            int32_t nTail = pIgn->nCount - nFoundIdx - 1; // 0041d5c3-2bca/49
            if (nTail > 0) {                        // 0041d5ca JLE
                CRT_memmove(pElem, pElem + nElem, (size_t)(nTail * nElem)); // memmove
            }
            pIgn->nCount--;                         // 0041d5e3-e6
            if (pIgn->bZeroInit != 0) {             // 0041d5e9-eb, REP STOSD/STOSB
                memset((uint8_t *)pIgn->pData + (size_t)pIgn->nCount * (size_t)nElem, 0, (size_t)nElem);
            }
        }
    }
    // 0041d609-36: host slot left -> server down
    if (nSlot == 0) {
        this_->bServerDown = 1;                     // stored unguarded (quirk, as above)
        this_->bServerDownNotified = 0;
        if (this_->pfnOnServerDown != NULL) {
            this_->bServerDownNotified = 1;
            this_->pfnOnServerDown(this_->pCallbackContext);
        }
    }
}
RE_REPLACE_SIG(0x0041d3a0, CNetWorldSyncManager_OnPlayerLeft, "d3dapp.cpp", "8b44241081");

#ifndef CNetWorldSyncManager_CreateEntityProxy
// already REBUILT in net_sync.cpp:619 (thiscall ECX=mgr, RET 4) - cross-TU pointer
#define CNetWorldSyncManager_CreateEntityProxy  RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, void *), 0x00401600)
#endif
#ifndef CNetCommandQueue_SendAndEnqueue_36
// already REBUILT in net_sync.cpp:5407; proto per net_sync.cpp:5348 asm comment, RET 0xc
#define CNetCommandQueue_SendAndEnqueue_36      RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *, const uint32_t *, int32_t), 0x0040df50)
#endif

// NEW TYPE: 0x0041d816-4a on-stack Cmd36 payload (5 dwords at [ESP+0x14..0x2c] post-pushes)
struct Cmd36Payload {
    uint32_t uOneFloat; // +0x00 = 0x3f800000 (1.0f bits)
    float    fFreq;     // +0x04 FLD/FSTP of [entity+0x4704]
    uint32_t uZero1;    // +0x08
    uint32_t uZero2;    // +0x0C
    uint32_t uZero3;    // +0x10
};
static_assert(sizeof(Cmd36Payload) == 0x14, "Cmd36Payload size");
static_assert(offsetof(Cmd36Payload, uOneFloat) == 0x00, "Cmd36Payload::uOneFloat");
static_assert(offsetof(Cmd36Payload, fFreq) == 0x04, "Cmd36Payload::fFreq");
static_assert(offsetof(Cmd36Payload, uZero1) == 0x08, "Cmd36Payload::uZero1");
static_assert(offsetof(Cmd36Payload, uZero2) == 0x0c, "Cmd36Payload::uZero2");
static_assert(offsetof(Cmd36Payload, uZero3) == 0x10, "Cmd36Payload::uZero3");

// 0x0041d6c0: __thiscall(CNetSessionFacade *this_, void *pEntity), RET 0x4. Creates the
// entity proxy via WorldSyncManager(+0x84); when entity+0x4700 != 0, finds/creates the
// opcode-0x36 command handler into +0x88 and sends the initial frequency Cmd36 payload.
int32_t __attribute__((thiscall)) CNetWorldSyncManager_RegisterReplicatedEntity(
    CNetSessionFacade *this_,
    void *pEntity)
{
    int32_t nProxy = CNetWorldSyncManager_CreateEntityProxy(this_->pWorldSyncMgr, pEntity); // 0041d6cc-700
    if (nProxy == 0) {                                   // 0041d6da-e0
        return 0;
    }
    if (*(int32_t *)((uint8_t *)pEntity + 0x4700) == 0) { // 0041d6e6-ee
        return nProxy;
    }
    // 0041d6f4-706: skip the lookup iff +0x88 already set OR pTransport NULL
    if (this_->pCommandQueue36 == NULL && this_->pTransport != NULL) {
        if (g_bNetOpcodeTableInit_573d38 == 0) {          // 0041d70c-15
            NetOpcodeTable_Initialize();
        }
        uint32_t uWireOpcode = g_abyWireOpcodeTable_573d3c[0x36]; // 0041d71a-25 byte -> AND 0xff at d7f3
        CNetPacketDispatcher *pDisp = this_->pTransport->pPacketDispatcher; // 0041d729
        void *pHandler = NULL;
        if (pDisp != NULL) {                             // 0041d731 JZ -> d80a
            if (pDisp->bNeedsRebuild != 0) {            // 0041d737-3c
                // 0041d742-5e: same factory-CDynArray unpack as 0x0041d080
                CDynArray *pArr = pDisp->pArray;
                pDisp->pSortedTable = (pArr != NULL) ? (CNetPacketHandlerEntry *)pArr->pData : NULL;
                pDisp->nSortedCount = (pArr != NULL) ? pArr->nCount : 0;
                pDisp->bHasPreSendHooks = 0;                       // 0041d763
                pDisp->bHasPostSendHooks = 0;                       // 0041d76a
                for (int32_t i = 0; i < pDisp->nSortedCount; i++) { // 0041d771 JLE guard
                    CNetPacketDispatcher_DestroyHandlerAt(pDisp, i); // 0041d773-76
                }
                // 0041d783-97: sort by wire opcode (comparator 0x00407850)
                CRT_qsort(pDisp->pSortedTable, (size_t)pDisp->nSortedCount, 0xc, CNetHandlerEntry_Compare);
                // 0041d79c: InstantiateAllHandlers(pDisp) ONE call - differs from
                // 0x0041d080's per-index 0x00411000 loop (faithful to each asm)
                CNetPacketDispatcher_InstantiateAllHandlers(pDisp);
                for (int32_t i = 0; i < pDisp->nSortedCount; i++) { // 0041d7a8 JLE guard
                    int32_t *pInst = (int32_t *)pDisp->pSortedTable[i].pHandlerObj; // UNGUARDED
                    if (pInst[2] != 0) { pDisp->bHasPreSendHooks = 1; } // 0041d7b2-b8
                    if (pInst[3] != 0) { pDisp->bHasPostSendHooks = 1; } // 0041d7bf-c7
                    if (pDisp->bHasPreSendHooks != 0 && pDisp->bHasPostSendHooks != 0) break; // 0041d7ce-da
                }
                pDisp->bNeedsRebuild = 0;               // 0041d7e8
            }
            // 0041d7ef-7fc: thiscall ECX=pDisp, PUSH (opcode & 0xff)
            CNetPacketHandlerEntry *pFound =
                CNetPacketDispatcher_BinarySearchHandlerByOpcode(pDisp, uWireOpcode);
            if (pFound != NULL) {
                pHandler = pFound->pHandlerObj;          // 0041d805
            }
        }
        this_->pCommandQueue36 = pHandler;               // 0041d810 stores NULL too
    }
    // 0041d816-4f: payload + thiscall ECX = +0x88 RE-READ (may be NULL: faithful call)
    Cmd36Payload payload;
    payload.uOneFloat = 0x3F800000u;                     // 0041d83b
    payload.fFreq = *(float *)((uint8_t *)pEntity + 0x4704); // 0041d826 FLD / d84a FSTP
    payload.uZero1 = 0;                                  // 0041d81e
    payload.uZero2 = 0;                                  // 0041d832
    payload.uZero3 = 0;                                  // 0041d837 (d83b/d843 zero rest)
    CNetCommandQueue_SendAndEnqueue_36(this_->pCommandQueue36, this_->pTransport,
                                       (const uint32_t *)&payload, 1);
    return nProxy;                                       // 0041d854 MOV EAX,ESI
}
RE_REPLACE_SIG(0x0041d6c0, CNetWorldSyncManager_RegisterReplicatedEntity, "d3dapp.cpp", "83ec1c5556");

#ifdef CNetWorldSyncManager_AppendStatusDialogText
#undef CNetWorldSyncManager_AppendStatusDialogText   // macro at line 3845 -> real definition below
#endif

// 0x0041d860: __cdecl(CNetSessionFacade *this_, const char *szFormat, ...), RET (caller
// cleans - callers use ADD ESP 8/c). Appends vararg-formatted text to the status dialog's
// edit control 0x3EC at the caret end. NO check on the GetDlgItem result (faithful).
void __cdecl CNetWorldSyncManager_AppendStatusDialogText(
    CNetSessionFacade *this_,
    const char *szFormat,
    ...)
{
    if (this_->hStatusDlg == NULL) {               // 0041d864-6f
        return;
    }
    HWND hEdit = GetDlgItem(this_->hStatusDlg, 0x3EC); // 0041d873-79 IAT [0x006006b4]
    // 0041d87f-8e: SendMessageA(hEdit, WM_GETTEXTLENGTH=0xE, 0, 0) via IAT [0x006006b8]
    LRESULT lLen = SendMessageA(hEdit, WM_GETTEXTLENGTH, 0, 0);
    SendMessageA(hEdit, EM_SETSEL, (WPARAM)lLen, (LPARAM)lLen);        // 0041d890-98 0xB1
    SendMessageA(hEdit, EM_SCROLLCARET, 0, 0);                         // 0041d89a-a4 0xB7
    // 0041d8a6-7f: wvsprintfA(buf, fmt, <first vararg address>) - buf = SUB ESP,0x100 slot
    char szBuf[256];
    va_list args;
    va_start(args, szFormat);
    wvsprintfA(szBuf, szFormat, args);             // IAT [0x0060072c]
    va_end(args);
    SendMessageA(hEdit, EM_REPLACESEL, 0, (LPARAM)szBuf);              // 0041d8c1-ce 0xC2
}
RE_REPLACE_SIG(0x0041d860, CNetWorldSyncManager_AppendStatusDialogText, "d3dapp.cpp", "8b44240481");

// ===========================================================================
// Milestone I100 chunk 1 (M087a reply, PREP files P087a / P087b / P087c):
// the pre-game sync driver and the CFortressComponent net-id helpers.
// FAST PATH (context pack): 0x0041d920, 0x0041dbe0, 0x0041dda0, 0x0041df00,
// 0x0041dfb0, 0x0041e220 and 0x0041e390 were audited against the whole asm by
// the Argon audit ("audit OK"); their bodies below are the replies' code adapted
// to the repo's own structs and canonical names (CNetSessionFacade here, mpsetup
// CNetSession / SNetPlayerTableEntry / CNetIdPool / CNetIdHash / CNetIdHashNode,
// containers.h CDynArray / SHashNode, component.h CFortress / CFortressComponent /
// CProjectileOrEffect, this file's CNetRateTimer / SNetRateConfig). No struct was
// copied from the replies. THIS session also read the four NetSend call sites
// inside 0x0041d920 (decomp/strat_all.asm 39212-39246, 39298-39312, 39384-39398)
// to pin their fastcall prototypes: 0041d9d5 MOV ECX,[EBP] / PUSH EBX / MOV EDX,ESI
// / CALL 0x0040d620 (result stored to +0x64 at 0041d9e2), 0041da03-0e (PUSH EDI=1),
// 0041dab9-9e XOR EDX,EDX / CALL 0x0040d670 (TEST EAX at 0041dac3) and 0041dba7-b1
// (MOV EDX,1 / CALL 0x0040d670). 0x0041e410 is NOT in the fast path and is checked
// against asm in the section after this one.
// ===========================================================================

// --- callees / globals for this chunk (canonical names, #ifndef-guarded) -----
#ifndef SoundPlayChannel
#define SoundPlayChannel   RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x005220f0) // RET 4 (dialogs.cpp:116, camera.cpp:1496)
#endif
#ifndef g_SoundMgr_5b78c8
#endif
#ifndef CNetKeepAliveTimer_IsHostAlive
#define CNetKeepAliveTimer_IsHostAlive RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *), 0x00407410) // RET 0; body in net_sync.cpp:4682
#endif
#ifndef CNetKeepAliveTimer_IsPeerAlive
#define CNetKeepAliveTimer_IsPeerAlive RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, int32_t), 0x00407430) // RET 4; body in net_opcodes.cpp:72
#endif
#ifndef NetSend_BroadcastOpcode_0C
// 0x0040d620: fastcall ECX = transport ([facade+0x00]), EDX = first payload byte,
// stack = second payload byte, RET 4 (epilogue 0x0040d668-6a keeps the EAX of
// CALL 0x00414650 - the caller at 0x0041d9e0 tests it). Body in net_sync.cpp:5076.
#define NetSend_BroadcastOpcode_0C RE_FUNC(int32_t (__attribute__((fastcall)) *)(void *, uint8_t, uint32_t), 0x0040d620)
#endif
#ifndef NetSend_ResetOpcode_0C
// 0x0040d670: fastcall ECX = transport, EDX = second payload byte (first is 0xFF),
// ADD ESP,8/RET at 0x0040d6b7-bb keeps EAX; caller 0x0041dac3 tests it. net_sync.cpp:5103.
#define NetSend_ResetOpcode_0C RE_FUNC(int32_t (__attribute__((fastcall)) *)(void *, uint8_t), 0x0040d670)
#endif
// 0x0041ed20 is now rebuilt in this TU (I100 chunk 3, session 513): forward decl, the
// old RE_FUNC macro is gone; call sites bind directly, callers in other TUs (their own
// RE_FUNC macros at 0x0041ed20) keep working through the installed hook. RET 4.
int32_t __attribute__((thiscall)) CFreeListPool_GrowByChunk(void *pPool, int32_t nNodes);
#ifndef CGameEntity_AllocateSubObjectNetId
#define CGameEntity_AllocateSubObjectNetId RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *, uint32_t *), 0x004070c0) // RET 4 (net_sync.cpp:4586)
#endif
#ifndef g_pEntityListHead_574c80
#endif
#ifndef k_szPrepareForBattle
#endif
#ifndef k_szStandsReady
#endif

// 0041da57-7e / 0041db44-67 / 0041dd23-40 / 0041de6f-96: is slot nSlot occupied?
// The original first compares the index with -1 (-1 counts as active) and otherwise
// reads the entry dpid under the player-table lock (CALL [0x0060058c]/[0x00600618]).
static int32_t CNetSession_IsSlotOccupied(CNetSession *pSession, int32_t nSlot)
{
    if (nSlot == -1) {
        return 1;
    }
    EnterCriticalSection(&pSession->csLock);
    uint32_t dpid = pSession->pPlayers[nSlot].dpid;
    LeaveCriticalSection(&pSession->csLock);
    return dpid != 0 ? 1 : 0;
}

void __attribute__((thiscall)) CNetWorldSyncManager_SetPlayerReady(CNetSessionFacade *this_, int32_t nPlayerSlot, int32_t bNotReady);
int32_t __attribute__((thiscall)) CNetWorldSyncManager_AreAllEntitiesSynchronized(CNetSessionFacade *this_);
#undef CFreeListPool_ResetAndClear  // M132b: thunk macro ends; prototype + rebuilt body (RE_REPLACE_SIG :5993) follow
void __attribute__((thiscall)) CFreeListPool_ResetAndClear(CNetIdPool *pPool);

// 0x0041d920: __thiscall(CNetSessionFacade *this_ /*EBP*/), RET 0. Pre-game sync
// driver: resolves the local slot, sends the ready record, watches the host and the
// peers' keep-alives, and starts the battle when the countdown expired.
#undef CNetWorldSyncManager_UpdatePreGameSync  // M132b: thunk macro ends; rebuilt body (RE_REPLACE_SIG :5791) follows
int32_t __attribute__((thiscall)) CNetWorldSyncManager_UpdatePreGameSync(CNetSessionFacade *this_)
{
    // 0041d928: CMP dword ptr [EBP+0x60], EBX
    if (this_->bPreGameSyncPaused == 0) {
        return 0;                                                   // 0041d92d
    }

    // 0041d934: MOV ESI,[EBP] - the object at +0x00 is the net session: mpsetup.h
    // names its player-table view CNetSession, this file names its transport view
    // CNetTransport (the same object; NetSend_* take it in ECX).
    CNetSession *pSession = (CNetSession *)this_->pTransport;

    // 0041d93a: CMP [ESI+0x4+0x2c],EBX (nLocalPlayerSlot) / [ESI+0x4+0x28] (dpid)
    if (pSession->nLocalPlayerSlot < 0 && pSession->dpidLocalPlayer != 0) {
        // 0041d942-4a: LEA EAX,[ESI+0x28]; MOV ECX,ESI+0x4; CALL 0x00406310
        int32_t nSlot = CNetPlayerTable_FindSlotByDPID((uint8_t *)pSession + 0x04,
                                                       &pSession->dpidLocalPlayer);
        pSession->nLocalPlayerSlot = nSlot;
        if (nSlot >= 0) {
            // 0041d95b-75: AND the three peer masks with the slot's clear mask
            uint32_t uClear = g_PeerSlotClearMask_5423b8[nSlot];
            g_5745b4 &= uClear;
            g_5745b8 &= uClear;
            g_5745bc &= uClear;
        }
    }

    const int32_t nLocalSlot = pSession->nLocalPlayerSlot;          // 0041d98c

    // 0041d989: CMP [EBP+0x7c],EBX - sync aborted?
    if (this_->bServerDown != 0) {
        if (this_->bServerDownNotified == 0) {                      // 0041d993
            NetOnServerDownCallbackFn pfn = this_->pfnOnServerDown; // 0041d99b
            this_->bServerDown = 1;                                 // 0041d9a5
            this_->bServerDownNotified = 0;                         // 0041d9a8
            if (pfn != NULL) {
                this_->bServerDownNotified = 1;                     // 0041d9b0
                pfn(this_->pCallbackContext);                       // 0041d9b6 (thiscall ECX = context)
            }
        }
        return 1;                                                   // 0041d9bb
    }

    // 0041d9c5: CMP [EBP+0x64],EBX - ready record already sent?
    if (this_->bLocalReadySent == 0) {
        if (CNetWorldSyncManager_AreAllEntitiesSynchronized(this_) != 0) {  // 0041d9ca-cc
            int32_t nSent = NetSend_BroadcastOpcode_0C(this_->pTransport, (uint8_t)nLocalSlot, 0); // 0041d9d5-d9
            this_->bLocalReadySent = nSent;                         // 0041d9e2
            if (nSent != 0) {                                       // 0041d9e5
                CNetWorldSyncManager_SetPlayerReady(this_, nLocalSlot, 0); // 0041d9e7-eb
            }
        }
    }

    // 0041d9f0: CMP ESI,EBX - the host (slot 0) has no host keep-alive to watch
    if (nLocalSlot != 0) {
        // 0041d9f4-97: MOV ECX,[EBP]; ADD ECX,0x54 (keep-alive timer in the session)
        if (CNetKeepAliveTimer_IsHostAlive((uint8_t *)pSession + 0x54) == 0) {  // 0041d9fa
            NetSend_BroadcastOpcode_0C(this_->pTransport, (uint8_t)nLocalSlot, 1); // 0041da03-0e
            NetOnServerDownCallbackFn pfn = this_->pfnOnServerDown; // 0041da13
            this_->bServerDown = 1;                                 // 0041da16
            this_->bServerDownNotified = 0;                         // 0041da1b
            if (pfn != NULL) {
                this_->bServerDownNotified = 1;                     // 0041da26
                pfn(this_->pCallbackContext);                       // 0041da23
            }
            return 1;                                               // 0041da2e
        }
    }

    // 0041da35/da40: only the host checks the peers and opens the battle
    if (this_->bPreGameSyncPaused != 0 && nLocalSlot == 0) {
        for (int32_t nPeerSlot = 0; nPeerSlot < 4; ++nPeerSlot) {
            if (nPeerSlot != 0) {                                   // 0041da48
                if (CNetSession_IsSlotOccupied(pSession, nPeerSlot) != 0) {
                    if (CNetKeepAliveTimer_IsPeerAlive((uint8_t *)pSession + 0x54, nPeerSlot) == 0) { // 0041da8c
                        NetSend_ResetOpcode_0C(this_->pTransport, 1); // 0041dba7-b1
                        NetOnServerDownCallbackFn pfn = this_->pfnOnServerDown; // 0041dbb6
                        this_->bServerDown = 1;                     // 0041dbb9
                        this_->bServerDownNotified = 0;             // 0041dbbe
                        if (pfn != NULL) {
                            this_->bServerDownNotified = 1;         // 0041dbcd
                            pfn(this_->pCallbackContext);           // 0041dbca
                        }
                        return 1;                                   // 0041dbd5
                    }
                }
            }
        }

        // 0041da9f-aa4: uBattleStartTime != 0; 0041daaa-0x0041dab3: timeGetTime() > it
        uint32_t uBattleStart = (uint32_t)this_->uBattleStartTime;
        if (uBattleStart != 0 && timeGetTime() > uBattleStart &&
            NetSend_ResetOpcode_0C(this_->pTransport, 0) != 0) {    // 0041dab9-be
            // 0041dacb-0x0041dae9: drop and free the VFS file-read listener (+0x8c)
            if (this_->pPacketLogger != NULL) {
                VFS_RemoveListener(this_->pPacketLogger);           // 0041dad5
                Mem_Free(this_->pPacketLogger);                     // 0041dade
                this_->pPacketLogger = NULL;                        // 0041dae9
            }
            this_->bPreGameSyncPaused = 0;                          // 0041daf3

            for (int32_t i = 0; i < 4; ++i) {
                // 0041db02-24: resolve the local slot again (this time via 0x00404510)
                if (pSession->nLocalPlayerSlot < 0 && pSession->dpidLocalPlayer != 0) {
                    int32_t nSlot = CNetPlayerTable_FindSlotByDPID((uint8_t *)pSession + 0x04,
                                                                   &pSession->dpidLocalPlayer);
                    pSession->nLocalPlayerSlot = nSlot;
                    if (nSlot >= 0) {
                        NetPeerMask_MaskOutPlayerSlot(nSlot);       // 0041db24
                    }
                }
                int32_t bActive = 0;
                if (i != pSession->nLocalPlayerSlot) {              // 0041db29
                    bActive = CNetSession_IsSlotOccupied(pSession, i);
                }
                NetObserverCamera_SetSlotActive(i, bActive);        // 0041db72 (fastcall ECX,EDX)
            }

            g_NetSendSuppressed_573c2c = 0;                               // 0041db90
            CNetChatManager_FormatAndDisplayChat(g_pModal573bbc, -1, 2, k_szPrepareForBattle); // 0041db9a
        }
    }

    return this_->bPreGameSyncPaused;                               // 0041db9f
}
RE_REPLACE_SIG(0x0041d920, CNetWorldSyncManager_UpdatePreGameSync, "d3dapp.cpp", "53558be933");

// 0x0041dbe0: __thiscall(CNetSessionFacade *this_ /*EBP*/, int32_t nPlayerSlot,
// int32_t bNotReady), RET 0x8. Marks nPlayerSlot ready, announces "<name> stands
// ready.", plays cue 0x98 and (host) schedules the battle 250 ms out.
void __attribute__((thiscall)) CNetWorldSyncManager_SetPlayerReady(CNetSessionFacade *this_, int32_t nPlayerSlot, int32_t bNotReady)
{
    char szMsg[84];                                                 // 0041dbe0: SUB ESP,0x58
    int32_t nFound = -1;                                            // 0041dbfb: MOV EDI,-1
    CNetSession *pSession = (CNetSession *)this_->pTransport;       // 0041dbe9

    // 0041dbef: resolve the local slot by scanning the player table under its lock
    if (pSession->nLocalPlayerSlot < 0 && pSession->dpidLocalPlayer != 0) {
        EnterCriticalSection(&pSession->csLock);                    // 0041dc01
        for (int32_t i = 0; i < pSession->nMaxPlayers; ++i) {       // 0041dc07
            if (pSession->dpidLocalPlayer == pSession->pPlayers[i].dpid) { // 0041dc16
                LeaveCriticalSection(&pSession->csLock);            // 0041dd88
                nFound = i;                                         // 0041dd90
                goto slot_resolved;                                 // -> 0041dc30
            }
        }
        LeaveCriticalSection(&pSession->csLock);                    // 0041dc27
slot_resolved:
        pSession->nLocalPlayerSlot = nFound;                        // 0041dc32
        if (nFound >= 0) {
            NetPeerMask_MaskOutPlayerSlot(nFound);                  // 0041dc37
        }
    }

    const int32_t nLocalSlot = pSession->nLocalPlayerSlot;          // 0041dc40

    if (bNotReady != 0) {                                           // 0041dc43
        return;                                                     // 0041dc49 -> 0041dd7d
    }

    this_->anPlayerReady[nPlayerSlot] = 1;                          // 0041dc55: MOV [EBP+EDI*4+0x68],1

    if (nPlayerSlot != nLocalSlot) {                                // 0041dc53
        // M144-2 (row 0x0041dbe0, LOAD_BEFORE_LOCK): the 1998 order is
        // 0x0041dc63-69 `MOV ESI,[EBP]` / `ADD ESI,0x4` / `LEA EBX,[ESI+0x30]` /
        // PUSH EBX, 0x0041dc6d `CALL [0x0060058c]` (EnterCriticalSection), and only
        // THEN 0x0041dc73 `MOV EAX,[ESI+0x8]` (pPlayers) + 0x0041dc79 SHL EDI,0x5 +
        // 0x0041dc81 `LEA EDI,[EAX+EDI+0x4]` (the entry's name, entry size 0x20) +
        // 0x0041dc87-9d the SCASB/REP copy into szMsg, with
        // 0x0041dc9f `CALL [0x00600618]` (LeaveCriticalSection) last. The player table
        // is mutated by the net thread under that lock, so the pointer read belongs
        // inside it: the load below was moved in (behaviour identical in a
        // single-threaded run; the suffix append stays outside, as in the asm).
        EnterCriticalSection(&pSession->csLock);                    // 0041dc6d
        strcpy(szMsg, pSession->pPlayers[nPlayerSlot].name);        // 0041dc73-9d
        LeaveCriticalSection(&pSession->csLock);                    // 0041dc9f
        strcat(szMsg, k_szStandsReady);                             // 0041dca5-d6
        CNetChatManager_FormatAndDisplayChat(g_pModal573bbc, -1, 2, szMsg); // 0041dce2
        if (this_->bLocalReadySent != 0) {                          // 0041dce7
            SoundPlayChannel(g_SoundMgr_5b78c8, 0x98);                   // 0041dcf9
        }
    }

    // 0041dcfe: the host checks whether every active slot is ready
    if (nLocalSlot == 0) {
        int32_t bAllReady = 1;                                      // 0041dd08
        for (int32_t i = 0; i < 4; ++i) {                           // 0041dd10
            if (bAllReady == 0) {
                return;                                             // 0041dd16 -> 0041dd7d
            }
            if (CNetSession_IsSlotOccupied(pSession, i) != 0 &&
                this_->anPlayerReady[i] == 0) {                     // 0041dd4e
                bAllReady = 0;                                      // 0041dd59
            }
        }
        if (bAllReady != 0) {
            // 0041dd6f-7a: CALL [0x006007b0]; ADD EAX,0xfa
            this_->uBattleStartTime = (int32_t)(timeGetTime() + 0xfa);
        }
    }
}
RE_REPLACE_SIG(0x0041dbe0, CNetWorldSyncManager_SetPlayerReady, "d3dapp.cpp", "83ec585355");

// 0x0041dda0: __thiscall(CNetSessionFacade *this_ /*EBX*/, int32_t bAbort), RET 0x4.
// Ends the pre-game sync: drops the VFS listener, clears bPreGameSyncPaused and,
// unless aborted, re-marks the observer slots and prints "Prepare for battle!.".
void __attribute__((thiscall)) CNetWorldSyncManager_StartBattle(CNetSessionFacade *this_, int32_t bAbort)
{
    // 0041dda6-0x0041ddc9: +0x8c VFS file-read listener
    if (this_->pPacketLogger != NULL) {
        VFS_RemoveListener(this_->pPacketLogger);                   // 0041ddb5
        Mem_Free(this_->pPacketLogger);                             // 0041ddba
        this_->pPacketLogger = NULL;                                // 0041ddc9
    }

    this_->bPreGameSyncPaused = 0;                                  // 0041ddd7

    if (bAbort == 0) {                                              // 0041ddde
        for (int32_t i = 0; i < 4; ++i) {
            CNetSession *pSession = (CNetSession *)this_->pTransport; // 0041dde8-ec

            // 0041dded-0x0041dee7: resolve the local slot by table scan under the lock
            if (pSession->nLocalPlayerSlot < 0 && pSession->dpidLocalPlayer != 0) {
                int32_t nFound = -1;
                EnterCriticalSection(&pSession->csLock);            // 0041ddfb
                for (int32_t j = 0; j < pSession->nMaxPlayers; ++j) { // 0041de05
                    if (pSession->dpidLocalPlayer == pSession->pPlayers[j].dpid) { // 0041de14
                        LeaveCriticalSection(&pSession->csLock);    // 0041dee7
                        nFound = j;
                        goto battle_slot_resolved;
                    }
                }
                LeaveCriticalSection(&pSession->csLock);            // 0041de24
battle_slot_resolved:
                pSession->nLocalPlayerSlot = nFound;                // 0041de30
                if (nFound >= 0) {
                    uint32_t uClear = g_PeerSlotClearMask_5423b8[nFound]; // 0041de35
                    g_5745b4 &= uClear;
                    g_5745b8 &= uClear;
                    g_5745bc &= uClear;
                }
            }

            int32_t bActive = 0;
            if (i != pSession->nLocalPlayerSlot) {                  // 0041de6a
                bActive = CNetSession_IsSlotOccupied(pSession, i);
            }
            NetObserverCamera_SetSlotActive(i, bActive);            // 0041deb0
        }

        g_NetSendSuppressed_573c2c = 0;                                   // 0041ded0
        CNetChatManager_FormatAndDisplayChat(g_pModal573bbc, -1, 2, k_szPrepareForBattle); // 0041dec1-da
    }
}
RE_REPLACE_SIG(0x0041dda0, CNetWorldSyncManager_StartBattle, "d3dapp.cpp", "51538bd955");

// 0x0041df00: __thiscall(CNetSessionFacade *this_), RET 0. Every fortress, its
// components and its projectiles must already have a non-zero network id.
int32_t __attribute__((thiscall)) CNetWorldSyncManager_AreAllEntitiesSynchronized(CNetSessionFacade *this_)
{
    (void)this_;                                                    // ECX unused (0041df00 starts at [0x00574c80])
    CFortress *pFort = g_pEntityListHead_574c80;                    // 0041df00: MOV EDX,[0x00574c80]
    if (pFort == NULL) {
        return 1;                                                   // 0041df76
    }

    do {
        if (pFort->netId470c == 0) {                                // 0041df0d
            return 0;                                               // 0041df6e
        }
        for (int32_t i = 0; i < pFort->componentCount; ++i) {       // 0041df17
            CFortressComponent *pComp = pFort->components3d90[i];   // 0041df29
            // component net id (+0x628, just past CFortressComponent::isAuthority)
            if (*(const uint32_t *)((const uint8_t *)pComp + 0x628) == 0) { // 0041df36
                return 0;                                           // 0041df6e
            }
        }
        for (CProjectileOrEffect *pProj = pFort->projList0d4;       // 0041df45
             pProj != NULL; pProj = *(CProjectileOrEffect **)pProj) {
            if (pProj->netId == 0) {                                // 0041df4f (+0x218)
                return 0;                                           // 0041df6e
            }
        }
        pFort = pFort->next;                                        // 0041df5f
    } while (pFort != NULL);

    return 1;                                                       // 0041df65
}
RE_REPLACE_SIG(0x0041df00, CNetWorldSyncManager_AreAllEntitiesSynchronized, "d3dapp.cpp", "8b15804c57");

// 0x0041dfb0: __thiscall(CNetIdPool *pPool /*ECX = +0x38 of the sync manager or of
// the status-dialog facade*/), RET 0. Frees every slab block and the slab CDynArray,
// then rebuilds an empty 8-entry array and clears the free list.
void __attribute__((thiscall)) CFreeListPool_ResetAndClear(CNetIdPool *pPool)
{
    // +0x08 (mpsetup CNetIdPool::pad_08) is the CDynArray of slab pointers - the
    // same slot the facade types CNetObjectHashTable::pSlabs.
    CDynArray *pSlabs = *(CDynArray **)((uint8_t *)pPool + 0x08);   // 0041dfb1
    int32_t nCount = (pSlabs != NULL) ? pSlabs->nCount : 0;         // 0041dfcb: TEST EDI,EDI
    void **ppBlocks = (pSlabs != NULL) ? (void **)pSlabs->pData : NULL;
    for (int32_t i = 0; i < nCount; ++i) {
        Mem_Free(ppBlocks[i]);                                      // 0041dfd4
    }

    pSlabs = *(CDynArray **)((uint8_t *)pPool + 0x08);              // 0041dfe6
    if (pSlabs != NULL) {
        if (pSlabs->pData != NULL) {
            Mem_Free(pSlabs->pData);                                // 0041dff4
        }
        Mem_Free(pSlabs);                                           // 0041dffd
    }

    CDynArray *pNew = (CDynArray *)CRT_malloc(sizeof(CDynArray));    // 0041e005: PUSH 0x18
    if (pNew == NULL) {
        *(void **)((uint8_t *)pPool + 0x08) = NULL;                 // 0041e019
        pPool->freeHead = NULL;                                     // 0041e01e
        return;
    }

    void **pData = (void **)CRT_malloc(0x20);                       // 0041e022: PUSH 0x20
    pNew->pData = pData;                                            // 0041e027
    if (pData == NULL) {
        Mem_Free(pNew);                                             // 0041e033
        *(void **)((uint8_t *)pPool + 0x08) = NULL;                 // 0041e041
        pPool->freeHead = NULL;                                     // 0041e046
        return;
    }

    pNew->nCount = 0;                                               // 0041e04e
    pNew->nElemSize = 4;                                            // 0041e054
    pNew->nCapacity = 8;                                            // 0041e05a
    pNew->nGrowBy = 4;                                              // 0041e060
    pNew->bZeroInit = 0;                                            // 0041e066
    *(CDynArray **)((uint8_t *)pPool + 0x08) = pNew;                // 0041e071
    pPool->freeHead = NULL;                                         // 0041e075
}
RE_REPLACE_SIG(0x0041dfb0, CFreeListPool_ResetAndClear, "d3dapp.cpp", "518b410856");

// 0x0041e220: __thiscall(CFortressComponent *this_ /*EBX*/), RET 0. Gives this
// component a network id: from the owner's sub-object counter if local, else from
// the entity id allocator, then registers it in the sync manager's id hash and
// resets the replicated-state buffer and its rate timer.
void __attribute__((thiscall)) CFortressComponent_RegisterNetworkId(CFortressComponent *this_)
{
    uint8_t *pSelf = (uint8_t *)this_;
    CFortress *pOwner = this_->fortress;                            // 0041e226: MOV ECX,[EBX+0x3f0]
    int32_t bIsLocal = pOwner->isActive;                            // 0041e22e: MOV EAX,[ECX+0x4700]
    this_->isAuthority = bIsLocal;                                  // 0041e236: MOV [EBX+0x624],EAX

    if (bIsLocal == 0) {                                            // 0041e23c
        // 0041e23e: CMP [ECX+0x4730], [ECX+0x472c] - no free sub-object ids
        if (pOwner->subIdLimit == pOwner->nextSubId) {
            *(uint32_t *)(pSelf + 0x628) = 0;                       // 0041e24e
            return;
        }
        uint32_t *pNetId = (uint32_t *)(pSelf + 0x628);             // 0041e259: LEA ESI,[EBX+0x628]
        CGameEntity_AllocateSubObjectNetId(pOwner, pNetId);         // 0041e25e

        CNetWorldSyncManager *pSyncMgr = g_NetSession_574644;     // 0041e265
        if (pSyncMgr->pSession != NULL) {
            // 0041e274: LEA EDI,[EAX+0x38]; CALL 0x004158f0 (pool alloc)
            void *pPool = (uint8_t *)pSyncMgr + 0x38;
            SHashNode *pNode = CFreeListPool_Alloc_0x0C_HashNode(pPool);
            if (pNode != NULL) {
                pNode->key = *pNetId;                               // 0041e288
                pNode->value = this_;
                // 0041e28e: LEA ECX,[EDI+0xc] (= +0x44); CALL 0x00403c00 bucket index
                uint32_t uBucket = CHashTable_GetBucketIndex((uint8_t *)pSyncMgr + 0x44, *pNetId);
                SHashNode **ppBuckets = *(SHashNode ***)((uint8_t *)pSyncMgr + 0x48);
                pNode->pNext = ppBuckets[uBucket];
                ppBuckets[uBucket] = pNode;
            }
        }
        return;                                                     // 0041e2ad
    }

    // 0041e2af: the local (authority) path takes the id from the per-slot counter
    CNetWorldSyncManager *pSyncMgr = g_NetSession_574644;         // 0041e2af
    if (pSyncMgr == NULL) {
        return;                                                     // 0041e2b6
    }
    CNetSession *pSession = pSyncMgr->pSession;                     // 0041e2bc
    if (pSession->nLocalPlayerSlot < 0 && pSession->dpidLocalPlayer != 0) { // 0041e2be
        int32_t nSlot = CNetPlayerTable_FindSlotByDPID((uint8_t *)pSession + 0x04,
                                                       &pSession->dpidLocalPlayer); // 0041e2c3
        pSession->nLocalPlayerSlot = nSlot;
        if (nSlot >= 0) {
            NetPeerMask_MaskOutPlayerSlot(nSlot);                   // 0041e2d8
        }
    }
    int32_t nLocalSlot = pSession->nLocalPlayerSlot;                // 0041e2e8
    *(uint32_t *)(pSelf + 0x628) = pSession->pNetIdCounters[nLocalSlot]; // 0041e2eb
    pSession->pNetIdCounters[nLocalSlot]++;                         // 0041e2f8

    pSyncMgr = g_NetSession_574644;                               // 0041e308
    if (pSyncMgr->pSession != NULL) {
        uint32_t uKey = *(uint32_t *)(pSelf + 0x628);
        void *pPool = (uint8_t *)pSyncMgr + 0x38;
        SHashNode *pNode = CFreeListPool_Alloc_0x0C_HashNode(pPool);
        if (pNode != NULL) {
            pNode->key = uKey;
            pNode->value = this_;
            // 0041e32c: bucket from mask (+0x4c) or divisor (+0x44), no 0x00403c00 call
            uint32_t uMask = *(uint32_t *)((uint8_t *)pSyncMgr + 0x4c);
            uint32_t uCount = *(uint32_t *)((uint8_t *)pSyncMgr + 0x44);
            uint32_t uBucket = (uMask != 0) ? (uKey & uMask) : (uKey % uCount);
            SHashNode **ppBuckets = *(SHashNode ***)((uint8_t *)pSyncMgr + 0x48);
            pNode->pNext = ppBuckets[uBucket];
            ppBuckets[uBucket] = pNode;
        }
    }

    memset(pSelf + 0x62c, 0, 0x60);                                 // 0041e356: replicated-state buffer
    *(uint32_t *)(pSelf + 0x698) = 0;                               // 0041e365: update tick counter
    CNetRateTimer_InitWithJitter((CNetRateTimer *)(pSelf + 0x68c), 2, timeGetTime()); // 0041e36b-78
}
RE_REPLACE_SIG(0x0041e220, CFortressComponent_RegisterNetworkId, "d3dapp.cpp", "538bd95533");

// 0x0041e390: __thiscall(CFortressComponent *this_ /*EBX*/, uint32_t uNetId
// [ESP+8]), RET 0x4. Stores the remote id and takes a node from the sync manager's
// id pool (growing it once if empty) to put this component in the id hash.
void __attribute__((thiscall)) CFortressComponent_BindRemoteNetworkId(CFortressComponent *this_, uint32_t uNetId)
{
    *(uint32_t *)((uint8_t *)this_ + 0x628) = uNetId;               // 0041e399: MOV [EBX+0x628],EDI
    CNetWorldSyncManager *pSyncMgr = g_NetSession_574644;         // 0041e39f
    if (pSyncMgr->pSession != NULL) {
        CNetIdPool *pPool = &pSyncMgr->idPool;                      // 0041e3a9: LEA ESI,[EAX+0x38]
        CNetIdHashNode *pNode;
        if (pPool->freeHead == NULL &&
            (pPool->chunkCount == 0 ||
             CFreeListPool_GrowByChunk(pPool, pPool->chunkCount) == 0)) { // 0041e3b5 (NOT rebuilt)
            pNode = NULL;
        } else {
            pNode = pPool->freeHead;
            pPool->freeHead = pPool->freeHead->freeNext;            // node +0x00 doubles as free-next
        }
        if (pNode != NULL) {
            CNetIdHash *pHash = &pSyncMgr->idHash;                  // +0x44
            pNode->key = uNetId;
            pNode->value = this_;
            uint32_t uBucket = (pHash->mask != 0) ? (uNetId & pHash->mask)
                                                  : (uNetId % pHash->count); // 0041e3d9
            pNode->chain = pHash->buckets[uBucket];
            pHash->buckets[uBucket] = pNode;
        }
    }
}
RE_REPLACE_SIG(0x0041e390, CFortressComponent_BindRemoteNetworkId, "d3dapp.cpp", "5356578b7c");

// The replicated-state packet of a fortress component: same opcode/sub-type byte
// layout as SStateUpdatePacket (above), but the payload block is 0x60 bytes (the
// component's state buffer at +0x62c). NOT a duplicate of SStateUpdatePacket (0x70):
// 0041e59b-a9 stores [ESP+0x39]=0, [ESP+0x38]=1, [ESP+0x34]=netId, [ESP+0x3c]=0 and pass
// base+0x11 (=[ESP+0x35]) as the serialization target, and 0041e613-22 MOVSD copies
// 0x18 dwords back, so the struct must be 0x71 bytes.
#pragma pack(push, 1)
struct SNetComponentStatePacket {
    uint8_t  headerGap[8];   // +0x00 (not written by 0x0041e410)
    uint32_t uNetId;         // +0x08 (0041e5a5: [ESP+0x34])
    uint8_t  uOpcode;        // +0x0c (0041e5a0: [ESP+0x38] = 1, E-0x68)
    uint8_t  uSubFlags;      // +0x0d (0041e59b: [ESP+0x39] = 0, E-0x67)
    uint8_t  pad_0e[2];      // +0x0e (0041e5a5 wrote only +0x0c..+0x0d and +0x10)
    uint8_t  uPayloadSize;   // +0x10 (0041e5a9 = 0, then 0041e5c4 = size + serialized)
    uint8_t  payload[0x60];  // +0x11 (0041e598 pushes [ESP+0x35], 0041e61e reads it)
};
#pragma pack(pop)
static_assert(sizeof(SNetComponentStatePacket) == 0x71, "component state packet size");
static_assert(offsetof(SNetComponentStatePacket, uNetId) == 0x08, "pkt uNetId");
static_assert(offsetof(SNetComponentStatePacket, uOpcode) == 0x0c, "pkt uOpcode");
static_assert(offsetof(SNetComponentStatePacket, uSubFlags) == 0x0d, "pkt uSubFlags");
static_assert(offsetof(SNetComponentStatePacket, uPayloadSize) == 0x10, "pkt uPayloadSize");
static_assert(offsetof(SNetComponentStatePacket, payload) == 0x11, "pkt payload");

// 0x0041e630: thiscall ECX = component, stack = payload buffer and the (int32 *) that
// receives the serialized byte count, RET 8 (0041e5ae CALL leaves the caller's ESP
// balanced: 2 pushes popped by the callee). Rebuilt in this TU further below (I100
// chunk 2); forward declaration so the 0x0041e410 call site binds to that body
// (external original call sites reach it through the patched VA regardless).
void __attribute__((thiscall)) CFortressComponent_SerializeStateToBitstream(CFortressComponent *this_ptr, void *pBuffer, int32_t *pOutByteCount);

// 0x0041e410: __thiscall(CFortressComponent *this_ /*EDI*/), RET 0. Sends this
// component's replicated state to the observers close enough to see it, at the rate
// its CNetRateTimer (+0x68c) prescribes; every other update tick carries state, the
// even ticks may be suppressed when nothing changed.
// asm-checked IN FULL THIS session (decomp/strat_all.asm 40123-40312).
void __attribute__((thiscall)) CFortressComponent_SendNetworkStateUpdate(CFortressComponent *this_)
{
    uint8_t *pSelf = (uint8_t *)this_;
    CNetRateTimer *pTimer = (CNetRateTimer *)(pSelf + 0x68c);       // 0041e42c: LEA EBX,[EDI+0x68c]
    uint32_t uNow = timeGetTime();                                  // 0041e420: CALL [0x006007b0]

    if (g_NetSendSuppressed_573c2c != 0) {                                // 0041e426-34
        return;
    }
    uint32_t uNext = pTimer->uNextSendTick;                         // 0041e43a
    if (uNow < uNext) {                                             // 0041e43c-3e: JC
        return;
    }
    uint32_t uInterval = pTimer->pConfig->uInterval;                // 0041e444-47
    if (uNow + uInterval >= uNext) {                                // 0041e449-4e: JC -> DIV path
        pTimer->uNextSendTick = uNext + uInterval;                  // 0041e450-52
    } else {
        // 0041e456-62: DIV ESI (unsigned, no zero guard in the original), +1, IMUL, +next
        pTimer->uNextSendTick = ((uNow - uNext) / uInterval + 1) * uInterval + uNext;
    }

    uint32_t uRecipientMask = 0;                                    // 0041e48f-93 ([ESP+0x10])
    CFortress *pOwner = this_->fortress;                            // 0041e464: MOV EAX,[EDI+0x3f0]
    int32_t bHasRecipients;
    if (pOwner != NULL) {                                           // 0041e46c-70
        int32_t nCountdown = pTimer->uCountdown - 1;                // 0041e476-7c
        pTimer->uCountdown = nCountdown;
        int32_t bForceBroadcast = 0;                                // 0041e479: XOR ECX,ECX
        if (nCountdown == 0) {                                      // 0041e47f
            pTimer->uCountdown = (int32_t)pTimer->pConfig->uFullSyncPeriod; // 0041e481-8c
            bForceBroadcast = 1;                                    // 0041e487
        }

        // 0041e497-0x0041e54e: four observer slots: flags at 0x00573c30, x/z pairs from
        // 0x00573c40 (the loop pointer starts at 0x00573c44 = slot 0 z and steps 8).
        const int32_t *pActiveSlots = &g_RemotePlayerActive_573c30;
        const float *pObsPos = &g_RemotePlayerPos_573c40;
        for (int32_t iSlotOffset = 0; iSlotOffset < 16; iSlotOffset += 4, pObsPos += 2) {
            if (*(const int32_t *)((const uint8_t *)pActiveSlots + iSlotOffset) == 0) { // 0041e4a2-aa
                continue;
            }
            // 136f batch-2 audit (session 376), x87expr 0x0041e410:
            //   0041e4c9 slot[E-0x7c] = ([EAX+0x1fc] - [EBP-4])   <- dx rounded to float32
            //   0041e4dd compare ((dx_ext * slot_f32) + (dz_ext * dz_ext)) with [EDI+0x8]
            // dx is multiplied by its ROUNDED stored copy (FMUL [ESP+0x1c]); dz is squared
            // from the unrounded register. The three FCOM/FCOMP tests branch on C0=1
            // ("less OR unordered"), so each arm is the negated `>=` (NaN -> ring0).
            long double dx = (long double)pOwner->posX - (long double)pObsPos[0]; // 0041e4b6-bd (FSUB [EBP-4])
            volatile float fDxSlot = (float)dx;                     // 0041e4c9 FST dword slot
            // (volatile REQUIRED: without it GCC folds the (long double)(float)
            // round trip into the register value - M140i-3 x87_spill_check saw
            // rebuilt=0 round trips for exactly this reason, 2026-11-22.)
            long double dz = (long double)pOwner->posZ - (long double)pObsPos[1]; // 0041e4b0-c1 (FLD/FXCH/FSUB [EBP])
            long double fDistSq = dx * (long double)fDxSlot + dz * dz;
            const SNetRateConfig *pCfg = pTimer->pConfig;           // 0041e4c6
            int32_t nRingBase;
            if (!(fDistSq >= (long double)pCfg->fDistSqRing0)) {    // 0041e4dd-e5 (FCOM/C0)
                nRingBase = *(const int32_t *)((const uint8_t *)&g_Ring0Table_54132c + (bForceBroadcast << 4));
            } else if (!(fDistSq >= (long double)pCfg->fDistSqRing1)) { // 0041e4f6-fe
                nRingBase = *(const int32_t *)((const uint8_t *)&g_Ring1Table_541328 + (bForceBroadcast << 4));
            } else if (!(fDistSq >= (long double)pCfg->fDistSqRing2)) { // 0041e50f-17 (FCOMP)
                nRingBase = *(const int32_t *)((const uint8_t *)&g_Ring2Table_541324 + (bForceBroadcast << 4));
            } else {
                if (bForceBroadcast == 0) {                         // 0041e526-28
                    continue;
                }
                nRingBase = *(const int32_t *)((const uint8_t *)&g_RingBaseTable_541320 + (bForceBroadcast << 4));
            }
            uRecipientMask |= (&g_PlayerBitMaskTable_5422b8)[nRingBase + iSlotOffset]; // 0041e535-3e
        }
        bHasRecipients = (uRecipientMask != 0) ? 1 : 0;             // 0041e554-5f
    } else {
        // 0041e561-7c: no owner fortress - use the component's own position floats
        float afPosXZ[2];
        afPosXZ[0] = *(const float *)(pSelf + 0x00);
        afPosXZ[1] = *(const float *)(pSelf + 0x08);
        bHasRecipients = CNetDistanceCuller_ComputeRecipientMask(pTimer, &uRecipientMask, afPosXZ, 0);
    }

    if (bHasRecipients == 0) {                                      // 0041e581-83
        return;
    }

    SNetComponentStatePacket packet;
    packet.uNetId = *(uint32_t *)(pSelf + 0x628);                   // 0041e589 -> 0041e5a5
    packet.uSubFlags = 0;                                           // 0041e59b
    packet.uOpcode = 1;                                             // 0041e5a0
    packet.uPayloadSize = 0;                                        // 0041e5a9
    int32_t nSerializedBytes = 0;                                   // 0041e58f: &count slot
    CFortressComponent_SerializeStateToBitstream(this_, packet.payload, &nSerializedBytes); // 0041e5ae

    // 0041e5b3-c4: ADD AL,CL - byte sum of the stored size and the new payload length
    packet.uPayloadSize = (uint8_t)(packet.uPayloadSize + (uint8_t)nSerializedBytes);
    uint32_t uTick = *(uint32_t *)(pSelf + 0x698) + 1;              // 0041e5bb-c3
    *(uint32_t *)(pSelf + 0x698) = uTick;                           // 0041e5ca

    if (packet.uPayloadSize == 0) {                                 // 0041e5c8-d2
        return;
    }
    if ((uTick & 1) == 0) {                                         // 0041e5d4-d7
        int32_t bDiff;
        if (nSerializedBytes == 0) {                                // 0041e5d9-dd
            bDiff = 0;
        } else {
            bDiff = (memcmp(packet.payload, pSelf + 0x62c, (size_t)nSerializedBytes) != 0) ? 1 : 0; // 0041e5e1-f3 CMPSB
        }
        if (bDiff == 0) {                                           // 0041e5f6-f8: nothing changed
            return;
        }
    }

    // 0041e5fe-0x0041e60e: ECX = [0x00574644]+0 (session/transport, no NULL check),
    // EDX = &uRecipientMask, stack = the packet base (NOT its payload)
    NetSend_TransformUpdate_08(g_NetSession_574644->pSession, &uRecipientMask, &packet);

    // 0041e613-22: MOVSD 0x18 dwords: this component's state buffer := the sent payload
    memcpy(pSelf + 0x62c, packet.payload, 0x60);
}
RE_REPLACE_SIG(0x0041e410, CFortressComponent_SendNetworkStateUpdate, "d3dapp.cpp", "81ec880000");

// 0x0041e410 CFortressComponent_SendNetworkStateUpdate: NOT self-tested - it calls
// timeGetTime, the serializer 0x0041e630 (rebuilt in this TU below), the network sender
// NetSend_TransformUpdate_08 through the live session and reads the observer-slot globals; its body
// was read against the asm (strat_all.asm 40123-40312) this session instead.
// 0x0041d920 / 0x0041dbe0 / 0x0041dda0 / 0x0041dfb0: NOT self-tested - they drive
// DirectPlay traffic (NetSend_* 0x0040d620/0x0040d670 on a live transport), the
// player-table CRITICAL_SECTION, the chat/sound singletons, timeGetTime countdowns
// and CRT heap slabs; their bodies are the Argon-audited reply code above. The
// status-dialog facade call site of the old CFreeListPool_ResetAndClear macro (0x0041c1ee at
// d3dapp.cpp:4007) now reaches this rebuild through the patched original address.

// ============================================================================
// I100 chunk 2 (P087d/P087e): the CFortressComponent network-state (de)serializer
// pair 0x0041e630 / 0x0041e970 and the bitstream they run on (0x0041e7c0 ctor,
// 0x0041e850 bit I/O, 0x0041e930 scalar deleting destructor).
// ============================================================================

// CBitStream: ONE definition in src/game/shared_structs.h (H2, session 185);
// it is 0x1c B, and the CBitStreamBuffer derived object below is 0x24 B - exactly
// the SUB ESP,0x24 frame of 0x0041e630 (sig 83ec24..) and part of the SUB
// ESP,0x34 frame of 0x0041e970 (sig 83ec34..). Vtable constants seen at the call
// sites: 0x0053b734 (CBitStream), 0x0053b730/0x0053b738 (buffer views),
// 0x0053b72c (base view).
struct CBitStreamBuffer {
    CBitStream base;         // +0x00
    int32_t    bOwnsBuffer;  // +0x1c
    void      *pOwnedBuffer; // +0x20
};
static_assert(sizeof(CBitStreamBuffer) == 0x24, "sizeof(CBitStreamBuffer)");
static_assert(offsetof(CBitStreamBuffer, base) == 0x00, "CBitStreamBuffer::base");
static_assert(offsetof(CBitStreamBuffer, bOwnsBuffer) == 0x1c, "CBitStreamBuffer::bOwnsBuffer");
static_assert(offsetof(CBitStreamBuffer, pOwnedBuffer) == 0x20, "CBitStreamBuffer::pOwnedBuffer");


#define Mem_Free crt_free  // M124i bridge (was RE_FUNC at 0x00523220)
#define Mem_Alloc crt_operator_new  // M124i bridge (was RE_FUNC at 0x00523420)
// component-slot (de)serializers called 8x per component state update. 0x0041f8d0
// is rebuilt in this file (I100 chunk 4): forward-declare it. 0x0041fcd0/0x0041ffc0
// are rebuilt here too (I101 chunk 1): forward-declare them.
void __attribute__((thiscall)) CFortressComponent_WriteNetParamToBitstream(CFortressComponent *this_ptr, int nSlot, CBitStream *pStream);
void __attribute__((thiscall)) CFortressComponent_ReadNetParamFromBitstream(CFortressComponent *this_ptr, int nSlot, CBitStream *pStream);
// dirty-bit query (0x0041e630 asks bit 7)
uint8_t __attribute__((thiscall)) CFortressComponent_IsNetParamDirty(CFortressComponent *this_ptr, int nSlot);

// The effect/fire-handler call in 0x0041e970 goes through the table at 0x00546a88,
// already canonically g_ComponentFireFnTable_546a88 (data/globals.h:305); menu.cpp:606
// recorded the entry convention thiscall(comp, int, void *, int), RET 0xc.
typedef void (__attribute__((thiscall)) *ComponentEffectHandlerFn)(CFortressComponent *this_ptr, int param1, void *param2, int param3);

// 0x0041e7c0: __thiscall(CBitStream *this_ptr, int bWriteMode, void *pBuffer,
// uint32_t uBufferBytes, int nMaxBits, int nBitOffset), RET 0x14.
// Initializes a CBitStream over a buffer; clamps nMaxBits, zeroes the buffer in
// write mode, sets nBitLength = nMaxBits in read mode.
CBitStream * __attribute__((thiscall)) CBitStream_Ctor(CBitStream *this_ptr, int bWriteMode, void *pBuffer, uint32_t uBufferBytes, int nMaxBits, int nBitOffset) {
    // 0x0041e7ce - 0x0041e7e3
    this_ptr->vtable = g_p_53b734;
    this_ptr->pBuffer = (uint8_t *)pBuffer;
    this_ptr->nBitCursor = 0;
    this_ptr->nBitLength = 0;
    this_ptr->nMaxBits = 0;
    this_ptr->nBitOffset = 0;
    this_ptr->nTotalBufferBits = 0;

    // 0x0041e7cc, 0x0041e7e6
    if (pBuffer != NULL) {
        // 0x0041e7e8 - 0x0041e804
        int32_t totalBits = (int32_t)(uBufferBytes * 8);
        this_ptr->nBitOffset = nBitOffset;
        this_ptr->nTotalBufferBits = totalBits;
        this_ptr->nMaxBits = nMaxBits;

        // 0x0041e7f4 - 0x0041e815
        if (nMaxBits < 1 || nMaxBits > totalBits - nBitOffset) {
            this_ptr->nMaxBits = totalBits - nBitOffset;
        }

        // 0x0041e81c - 0x0041e838
        if (bWriteMode != 0) {
            memset(pBuffer, 0, uBufferBytes);
            return this_ptr;
        }

        // 0x0041e83b - 0x0041e83e
        this_ptr->nBitLength = this_ptr->nMaxBits;
    }

    // 0x0041e841 - 0x0041e847
    return this_ptr;
}
RE_REPLACE_SIG(0x0041e7c0, CBitStream_Ctor, "d3dapp.cpp", "535556578b");

// 0x0041e850: __thiscall(CBitStream *this_ptr, int bWrite, uint32_t *pValue,
// int nBitIndex), RET 0xc. Reads or writes one bit at the current cursor.
void __attribute__((thiscall)) CBitStream_SerializeBit(CBitStream *this_ptr, int bWrite, uint32_t *pValue, int nBitIndex) {
    // 0x0041e857 - 0x0041e869
    int32_t limit = (bWrite != 0) ? this_ptr->nMaxBits : this_ptr->nBitLength;
    if (this_ptr->nBitCursor < limit) {
        // 0x0041e871 - 0x0041e8a3
        uint32_t valMask = 1u << (nBitIndex & 0x1f);
        int32_t absBit = this_ptr->nBitOffset + this_ptr->nBitCursor;
        uint8_t *pByte = this_ptr->pBuffer + (absBit / 8);
        uint8_t byteMask = (uint8_t)(1 << (absBit % 8));

        // 0x0041e8a5 - 0x0041e8d7
        if (bWrite != 0) {
            if ((*pValue & valMask) != 0) {
                *pByte |= byteMask;
            } else {
                *pByte &= (uint8_t)~byteMask;
            }
        } else {
            if ((*pByte & byteMask) != 0) {
                *pValue |= valMask;
            } else {
                *pValue &= ~valMask;
            }
        }

        // 0x0041e8d9 - 0x0041e8f7
        int32_t nextCursor = this_ptr->nBitCursor + 1;
        this_ptr->nBitCursor = nextCursor;
        int32_t newLen = (nextCursor > this_ptr->nBitLength) ? nextCursor : this_ptr->nBitLength;
        this_ptr->nBitLength = newLen;
        if (newLen >= this_ptr->nMaxBits) {
            newLen = this_ptr->nMaxBits;
        }
        this_ptr->nBitLength = newLen;
    }
}
RE_REPLACE_SIG(0x0041e850, CBitStream_SerializeBit, "d3dapp.cpp", "53558b6c24");

// 0x0041e930: __thiscall(CBitStreamBuffer *this_ptr, uint8_t flags), RET 0x4.
// Scalar deleting destructor: base-class dtor (frees the owned buffer), then the
// CBitStream dtor view, then free(this) when flags & 1.
CBitStreamBuffer * __attribute__((thiscall)) CBitStreamBuffer_ScalarDeletingDtor(CBitStreamBuffer *this_ptr, uint8_t flags) {
    // 0x0041e933 - 0x0041e949
    this_ptr->base.vtable = g_p_53b72c;
    if (this_ptr->bOwnsBuffer != 0) {
        Mem_Free(this_ptr->pOwnedBuffer);
    }

    // 0x0041e94c - 0x0041e960
    this_ptr->base.vtable = g_p_53b734;
    if ((flags & 1) != 0) {
        Mem_Free(this_ptr);
    }

    // 0x0041e963 - 0x0041e966
    return this_ptr;
}
RE_REPLACE_SIG(0x0041e930, CBitStreamBuffer_ScalarDeletingDtor, "d3dapp.cpp", "568bf18b46");

// 0x0041e630: __thiscall(CFortressComponent *this_ptr, void *pBuffer,
// int *pOutByteCount), RET 0x8. Serializes component health (4 bits), 2 status
// flags, dirty bit 7 and 8 component-slot values into a 0x60-byte bitstream.
void __attribute__((thiscall)) CFortressComponent_SerializeStateToBitstream(CFortressComponent *this_ptr, void *pBuffer, int *pOutByteCount) {
    // 0x0041e630: SUB ESP,0x24 = the CBitStreamBuffer on the stack
    CBitStreamBuffer bitStream;

    // 0x0041e636 - 0x0041e64f
    void *pActualBuf = (pBuffer != NULL) ? pBuffer : Mem_Alloc(0x60);
    bitStream.pOwnedBuffer = pActualBuf;

    // 0x0041e64f - 0x0041e663
    CBitStream_Ctor(&bitStream.base, 1, pActualBuf, 0x60, 0x300, 0);

    // 0x0041e668 - 0x0041e689
    *pOutByteCount = 0;
    bitStream.bOwnsBuffer = (pBuffer == NULL) ? 1 : 0;
    bitStream.base.vtable = g_p_53b730;

    // 0x0041e676 - 0x0041e69f: health ratio calculation
    // 136f audit (session 376), x87expr 0x0041e630: the value left on the x87 stack for the
    // conversion CALL 0x005283d0 (_ftol, stack depth 1) is
    //   (([EBP+0x550]:float / [EDX+0x28]:float) * g_0053b720:float)
    // i.e. the UNROUNDED x87 chain - reproduce it in long double. Session 377 re-check
    // (Ghidra 0x005283d0): _ftol stores FISTP QWORD (FNSTCW, OR AH,0xc = RC truncate) and
    // the caller keeps the LOW DWORD (0041e69f MOV [ESP+0x38],EAX) - out-of-int32/NaN
    // gives 0 both sides only when the cast goes through int64_t (a plain (int32_t)
    // long-double cast emits fistpl here -> 0x80000000).
    void *pCompDef = *(void **)((uint8_t *)this_ptr + 0x54c);
    long double hq = ((long double)*(float *)((uint8_t *)this_ptr + 0x550)
                    / (long double)*(float *)((uint8_t *)pCompDef + 0x28))
                   * (long double)g_fQuantHealthEncodeScale;
    uint32_t uQuantHealth = (uint32_t)(int32_t)(int64_t)hq;

    // 0x0041e6a3 - 0x0041e6bf: 4 health bits
    for (int bit = 0; bit < 4; ++bit) {
        CBitStream_SerializeBit(&bitStream.base, 1, &uQuantHealth, bit);
    }

    // 0x0041e6c1 - 0x0041e6ef: 2 status flag bits
    int32_t *pStatusFlags = (int32_t *)((uint8_t *)this_ptr + 0x43c);
    for (int i = 0; i < 2; ++i) {
        uint32_t uFlag = (pStatusFlags[i] != 0) ? 1 : 0;
        CBitStream_SerializeBit(&bitStream.base, 1, &uFlag, 0);
    }

    // 0x0041e6f1 - 0x0041e76a: dirty bit 7 (the bit is written inline in the
    // original; CBitStream_SerializeBit is the same code)
    int isDirty7 = CFortressComponent_IsNetParamDirty(this_ptr, 7);
    uint8_t bDirtyBit = (isDirty7 != 0) ? 1 : 0;
    if (bitStream.base.nBitCursor < bitStream.base.nMaxBits) {
        int32_t absBit = bitStream.base.nBitOffset + bitStream.base.nBitCursor;
        uint8_t *pByte = bitStream.base.pBuffer + (absBit / 8);
        uint8_t mask = (uint8_t)(1 << (absBit % 8));
        if ((bDirtyBit & 1) != 0) {
            *pByte |= mask;
        } else {
            *pByte &= (uint8_t)~mask;
        }

        int32_t nextCursor = bitStream.base.nBitCursor + 1;
        bitStream.base.nBitCursor = nextCursor;
        int32_t newLen = (nextCursor > bitStream.base.nBitLength) ? nextCursor : bitStream.base.nBitLength;
        if (newLen >= bitStream.base.nMaxBits) {
            newLen = bitStream.base.nMaxBits;
        }
        bitStream.base.nBitLength = newLen;
    }

    // 0x0041e76e - 0x0041e781: 8 parameter slots
    for (int slot = 0; slot < 8; ++slot) {
        CFortressComponent_WriteNetParamToBitstream(this_ptr, slot, &bitStream.base);
    }

    // 0x0041e783 - 0x0041e7b6: finalize and inlined bitstream cleanup
    bitStream.base.vtable = g_p_53b72c;
    *pOutByteCount = (bitStream.base.nBitLength + 7) / 8;
    if (bitStream.bOwnsBuffer != 0) {
        Mem_Free(bitStream.pOwnedBuffer);
    }
}
RE_REPLACE_SIG(0x0041e630, CFortressComponent_SerializeStateToBitstream, "d3dapp.cpp", "83ec245355");

// 0x0041e970: __thiscall(CFortressComponent *this_ptr, void *pBuffer), RET 0x4.
// Deserializes component health, 2 status flags, the destruction trigger bit and
// 8 component-slot values from a 0x60-byte bitstream.
void __attribute__((thiscall)) CFortressComponent_DeserializeStateFromBitstream(CFortressComponent *this_ptr, void *pBuffer)
{
    // 0x0041e970: SUB ESP,0x34; the CBitStreamBuffer lives in that frame
    CBitStreamBuffer bitStream;

    // 0x0041e97e - 0x0041e995: allocate buffer if pBuffer is NULL
    void *pActualBuf = (pBuffer != NULL) ? pBuffer : Mem_Alloc(0x60);
    bitStream.pOwnedBuffer = pActualBuf; // 0x0041e99d

    // 0x0041e995 - 0x0041e9ae: read mode unless the buffer was allocated here
    // (an allocated buffer is zeroed write-mode style, then read back)
    CBitStream_Ctor(&bitStream.base, (pBuffer == NULL) ? 1 : 0, pActualBuf, 0x60, 0x300, 0);
    bitStream.bOwnsBuffer = (pBuffer == NULL) ? 1 : 0; // 0x0041e9ba
    bitStream.base.vtable = g_p_53b738;   // 0x0041e9be

    // 0x0041e9c6 - 0x0041e9e5: serialize 4 bits for quantized health
    uint32_t uQuantHealth = 0;
    for (int bit = 0; bit < 4; ++bit) {
        CBitStream_SerializeBit(&bitStream.base, 0, &uQuantHealth, bit);
    }

    // 0x0041e9e7 - 0x0041ea20: float health = qHealth * pCompDef->healthScale * decode
    void *pCompDef = *(void **)((uint8_t *)this_ptr + 0x54c);
    int64_t qHealth = (int64_t)(uint64_t)uQuantHealth;
    // 136f audit (session 376), x87expr 0041ea20:
    //   [EBX+0x114]:float = ((int([E-0x30]:qword) * [EAX + 0x28]:float) * g_0053b724:float)
    // FILD qword, two FMULs, FSTP only at the end - the exact chain in long double.
    *(float *)((uint8_t *)this_ptr + 0x550) = (float)(
        (long double)qHealth * (long double)*(float *)((uint8_t *)pCompDef + 0x28)
        * (long double)g_fQuantHealthDecodeScale);

    // 0x0041ea05 - 0x0041ea98: deserialize 2 status flag bits into +0x43c / +0x440
    // (the original reads these bits inline, the CBitStream_SerializeBit code)
    int32_t *pStatusFlags = (int32_t *)((uint8_t *)this_ptr + 0x43c);
    for (int i = 0; i < 2; ++i) {
        int32_t bitVal = 0;
        if (bitStream.base.nBitCursor < bitStream.base.nBitLength) {
            int32_t absBit = bitStream.base.nBitOffset + bitStream.base.nBitCursor;
            uint8_t mask = (uint8_t)(1 << (absBit % 8));
            uint8_t byteVal = bitStream.base.pBuffer[absBit / 8];
            bitVal = ((byteVal & mask) != 0) ? 1 : 0;

            int32_t nextCursor = bitStream.base.nBitCursor + 1;
            bitStream.base.nBitCursor = nextCursor;
            int32_t newLen = (nextCursor > bitStream.base.nBitLength) ? nextCursor : bitStream.base.nBitLength;
            if (newLen >= bitStream.base.nMaxBits) {
                newLen = bitStream.base.nMaxBits;
            }
            bitStream.base.nBitLength = newLen;
        }
        pStatusFlags[i] = bitVal;
    }

    // 0x0041ea9a - 0x0041eaf2: deserialize 1 trigger bit
    int32_t bTrigger = 0;
    if (bitStream.base.nBitCursor < bitStream.base.nBitLength) {
        int32_t absBit = bitStream.base.nBitOffset + bitStream.base.nBitCursor;
        uint8_t mask = (uint8_t)(1 << (absBit % 8));
        uint8_t byteVal = bitStream.base.pBuffer[absBit / 8];
        bTrigger = ((byteVal & mask) != 0) ? 1 : 0;

        int32_t nextCursor = bitStream.base.nBitCursor + 1;
        bitStream.base.nBitCursor = nextCursor;
        int32_t newLen = (nextCursor > bitStream.base.nBitLength) ? nextCursor : bitStream.base.nBitLength;
        if (newLen >= bitStream.base.nMaxBits) {
            newLen = bitStream.base.nMaxBits;
        }
        bitStream.base.nBitLength = newLen;
    }

    // 0x0041eaf2 - 0x0041eb4b: if trigger set and this+0x1d0 == 0, fire the
    // component effect handler from the table at 0x00546a88 (see above)
    if (bTrigger != 0 && *(int32_t *)((uint8_t *)this_ptr + 0x1d0) == 0) {
        void *pDef = *(void **)((uint8_t *)this_ptr + 0x54c);
        int8_t handlerIdx = *(int8_t *)((uint8_t *)pDef + 0x226); // component.h:1055 fireFnIndex
        if (handlerIdx != 0) {
            *(int32_t *)((uint8_t *)this_ptr + 0x3d8) = 7;
            *(void **)((uint8_t *)this_ptr + 0x1d4) = (uint8_t *)this_ptr + 0x398;
            int arg1 = (int)*(int8_t *)((uint8_t *)pDef + 0x227);
            void *arg2 = (uint8_t *)pDef + 0x214;
            ((ComponentEffectHandlerFn *)g_ComponentFireFnTable_546a88)[(int)handlerIdx](this_ptr, arg1, arg2, 0);
            *(int32_t *)((uint8_t *)this_ptr + 0x3d8) = 0;
        }
    }

    // 0x0041eb55 - 0x0041eb68: deserialize 8 parameter slots
    for (int slot = 0; slot < 8; ++slot) {
        CFortressComponent_ReadNetParamFromBitstream(this_ptr, slot, &bitStream.base);
    }

    // 0x0041eb6a - 0x0041eb87: restore vtable and free owned buffer if allocated
    bitStream.base.vtable = g_p_53b72c;
    if (bitStream.bOwnsBuffer != 0) {
        Mem_Free(bitStream.pOwnedBuffer);
    }
}
RE_REPLACE_SIG(0x0041e970, CFortressComponent_DeserializeStateFromBitstream, "d3dapp.cpp", "83ec345355");

// NOT TESTABLE notes (this chunk):
// - 0x0041e630 / 0x0041e970 need a live CFortressComponent with a valid component
//   definition ([this+0x54c]), the slot serializers CFortressComponent_
//   WriteNetParamToBitstream 0x0041f8d0 / ReadNetParamFromBitstream 0x0041fcd0,
//   the dirty-bit query 0x0041ffc0 and (on 970's trigger path) the
//   0x00546a88 effect table; both call the heap allocator when pBuffer == NULL.
// - 0x0041e930 is a scalar deleting destructor: it frees heap memory.
// All three were checked against decomp/strat_all.asm this session (see the commit
// message and RE_NOTES.md).

// ===========================================================================
// I100 chunk 3 (replies M087a/M087b, preps P087f/P087g): the fortress
// component's network tick, the free-list pool chunk grower and the
// normalized-float pair bitstream codecs.
// 0x0041eba0 / 0x0041ecf0 / 0x0041ed20 were read against decomp/strat_all.asm
// IN FULL this session (asm.py); 0x0041f010 / 0x0041f2c0 / 0x0041f2e0 are
// covered by the differential self-tests in src/selftest/st_d3dapp.cpp.
// ===========================================================================

// CNetComponentParam (the 0x11 B network-parameter record the pair codecs below
// read/write, with its pack(1) pair): ONE definition in src/game/shared_structs.h
// (H2, session 186).

#ifndef g_fConst_0053b728
#endif
#ifndef g_fConst_0053b750
#endif
#ifndef g_fConst_0053b754_53b754
#endif
#ifndef g_fConst_0053b758
#endif
#ifndef g_NetParamBitTable
#endif

// Forward: the valid-bits clamp of 0x0041f2c0 (defined below at its own VA).
void __attribute__((fastcall)) CBitStream_ClampBitLength(int32_t nNewPos, int32_t *pValidBits, int32_t nMaxBits);

// 0x0041eba0: __thiscall(CFortressComponent *this_ptr /*EBX; PUSH ECX prologue at
// eba0 stores it in a stack slot, POP ECX; RET at 0x0041ece4-e5 -> RET 0).
// Drains this component's packet queue: queue map = [g_NetSession_574644+0x04],
// bucket = CHashTable_GetBucketIndex(0x00403c00) with ECX = map+0x1c and key = the
// component's net id at +0x628 (0041ebb2); walk the bucket chain on +0x1c. An empty
// bucket (0041ebcc) or an entry with bLocked != 0 (0041ebea) sets entry = NULL at
// 0x0041ece6 and jumps to 0x0041ebf8, so the tail below runs in EVERY case.
// Drain loop (0041ec00): re-read the map each node, cursor +0x18; store the map's
// owner's tick (*(map->pOwner + 0x24)) into entry->uLastReceiveTick (+0x08); node
// byte +0x01 set = already handled -> next node; else
// CFortressComponent_DeserializeStateFromBitstream(this, &node->payload) (CALL
// 0x0041e970, RET 4). Then free the chain (0041ec39): BST subtrees at +0x70/+0x74
// through CNetTransformBST_FreeSubtreeToPool(0x00406a90, ECX = map), every node
// through CFreeListPool_ReturnNode(&map->pFreePacketHead, node) (CALL 0x0041ab00,
// RET 4); finally entry->pHead = entry->bLocked = 0 (0041ec7e-81). Tail: the two
// status timers at +0x43c/+0x440 decrement unless zero (loop 0041ec8f-9c),
// unk590 -= g_fConst_0053b728 (x87 FLD/FSUB/FSTP, 0041ec9e-ecb8), then i = 0..7:
// curSlot(+0x3d8) = i, slotData(+0x1d4) = &slotBlock[i][0] (+0x1d8 + i*0x40) and
// CALL behaviorTick[i] (+0x1b4) with ECX = this when non-NULL (0041ecbe-d2).
// The reply's "SNetEntityHashNode / CNetSessionMgr" are the canonical
// CNetMessageQueueEntry / g_NetSession_574644 types already in this file.
void __attribute__((thiscall)) CFortressComponent_ProcessIncomingNetPacketsAndTick(CFortressComponent *this_ptr) {
    CNetMessageQueueMap *pMap = *(CNetMessageQueueMap **)((uint8_t *)g_NetSession_574644 + 0x04); // 0041eba1-eba9
    uint32_t netId = *(uint32_t *)((uint8_t *)this_ptr + 0x628);                                    // 0041ebb2
    uint32_t uBucket = CHashTable_GetBucketIndex((uint8_t *)pMap + 0x1c, netId);                    // 0041ebb8-ebbf
    CNetMessageQueueEntry *pEntry = pMap->ppBuckets[uBucket];                                       // 0041ebc4-ebc7
    CNetMessageQueueEntry *pFound = NULL;

    if (pEntry != NULL) {                                                        // 0041ebca TEST / JZ 0x0041ece6
        do {                                                                     // LAB_0041ebd2
            if (pEntry->uKey == netId) {                                         // 0041ebd2 CMP / JZ 0041ebdd
                break;
            }
            pEntry = pEntry->pNextBucket;                                        // 0041ebd6
        } while (pEntry != NULL);                                                // 0041ebd9-ebdb
        if (pEntry != NULL && pEntry->bLocked == 0) {                            // 0041ebdd-ebf0 (+0x14)
            pEntry->pReadCursor = pEntry->pHead;                                 // 0041ebf0-ebf5
            pFound = pEntry;
        }
        // entry found but bLocked != 0: 0041ebea JNZ 0x0041ece6 -> pFound stays NULL,
        // entry exhausted (EAX == 0 at 0041ebdd): same, both jump to the 0041ebf8 test.
    }

    if (pFound != NULL) {                                                        // 0041ebf8 TEST EBP / JZ 0041ec84
        while (true) {
            CNetMessageQueueMap *pCurMap =
                *(CNetMessageQueueMap **)((uint8_t *)g_NetSession_574644 + 0x04); // 0041ec00-ec05 (re-read)
            SNetPacketNode *pNode = pFound->pReadCursor;                         // 0041ec08
            if (pNode == NULL) {
                break;                                                           // 0041ec0d JZ 0x0041ec39
            }
            pFound->pReadCursor = pNode->pNext;                                  // 0041ec0f-ec14
            pFound->uLastReceiveTick = *(uint32_t *)((uint8_t *)pCurMap->pOwner + 0x24); // 0041ec19-ec20
            if (pNode->uSubType != 0) {                                          // 0041ec25 MOV CL,[EAX+1]
                continue;                                                        // 0041ec2a JNZ 0x0041ec00
            }
            CFortressComponent_DeserializeStateFromBitstream(this_ptr, pNode->payload); // 0041ec2c-ec32
        }

        CNetMessageQueueMap *pFreeMap =
            *(CNetMessageQueueMap **)((uint8_t *)g_NetSession_574644 + 0x04);   // 0041ec39-ec43
        SNetPacketNode *pNode = pFound->pHead;                                   // 0041ec3e
        while (pNode != NULL) {
            SNetPacketNode *pNext = pNode->pNext;                                // 0041ec4b
            if (pNode->pLeft != NULL) {                                          // 0041ec48-ec55
                CNetTransformBST_FreeSubtreeToPool(pFreeMap, pNode->pLeft);
            }
            if (pNode->pRight != NULL) {                                         // 0041ec5a-ec64
                CNetTransformBST_FreeSubtreeToPool(pFreeMap, pNode->pRight);
            }
            CFreeListPool_ReturnNode(&pFreeMap->pFreePacketHead, pNode);         // 0041ec69-ec6d (ECX = map+0x10)
            pNode = pNext;                                                       // 0041ec72-ec76
        }
        pFound->pHead = NULL;                                                    // 0041ec7c-ec7e
        pFound->bLocked = 0;                                                     // 0041ec81
    }

    {
        int32_t *pTimers = (int32_t *)&this_ptr->i43c;                           // 0041ec84 LEA [EBX+0x43c]
        for (int32_t n = 0; n < 2; ++n) {                                        // LAB_0041ec8f
            if (pTimers[n] != 0) {
                pTimers[n]--;                                                    // 0041ec95-96 DEC/store
            }
        }
    }

    this_ptr->unk590 = this_ptr->unk590 - g_fConst_0053b728;                     // 0041ec9e-eca4, FSTP ecb8

    for (int32_t i = 0; i < 8; ++i) {                                            // LAB_0041ecbe (JL ecb8)
        this_ptr->curSlot = i;                                                   // 0041ecbe
        this_ptr->slotData = (BehaviorWord *)&this_ptr->slotBlock[i][0];         // 0041ecc4
        uint32_t uTickFn = this_ptr->behaviorTick[i];                            // 0041ecca
        if (uTickFn != 0) {                                                      // 0041eccc
            ((void (__attribute__((thiscall)) *)(CFortressComponent *))(uintptr_t)uTickFn)(this_ptr); // 0041ecd2
        }
    }
}
RE_REPLACE_SIG(0x0041eba0, CFortressComponent_ProcessIncomingNetPacketsAndTick, "d3dapp.cpp", "51a1444657");

// 0x0041ecf0: __thiscall(CFortressComponent *this_ptr /*ECX*/), RET 0.
// Checked in full (asm.py 0041ecf0): XOR EAX; [ECX+0x444]=1; 0 into +0x3dc, +0x3e0,
// +0x3e4, +0x3ec (+0x3e8 skipped - component.h keeps it as pad); RET at 0x0041ed14.
// net_sync.cpp:212's RE_FUNC call site at 0x0041ecf0 now runs this through the hook.
void __attribute__((thiscall)) CFortressComponent_ResetControlState(CFortressComponent *this_ptr) {
    this_ptr->unk444 = 1;    // 0041ecf2
    this_ptr->unk3dc = 0;    // 0041ecfc
    this_ptr->unk3e0 = 0;    // 0041ed02
    this_ptr->unk3e4 = 0;    // 0041ed08
    this_ptr->unk3ec = 0;    // 0041ed0e
}
RE_REPLACE_SIG(0x0041ecf0, CFortressComponent_ResetControlState, "d3dapp.cpp", "33c0c78144");

// 0x0041ed20: __thiscall(CFreeListPool *this_ptr /*ESI*/, int32_t nNodes /*[ESP+4]*/),
// RET 4 (0x0041ee3a/ee5b). Checked in full (asm.py 0041ed20 + ee58). malloc()s a slab
// of nNodes*12 B (0041ed2a-lea/shl, CALL 0x005230f0), then records the slab pointer
// in the pool's CDynArray at +0x08 (realloc 0x005231c0 + zero tail when full, the
// original's insert-at-nCount memmove via 0x00527ee0 - nMove is always 0 here since
// nCount is not touched before the INC at 0041edf8, and the REP MOVSD/MOVSB copy of
// nElemSize bytes from the stack pair {slab, this}). Finally the slab's nodes are
// chained with stride 0x0c (each node's first dword = next node; 0041ee0c-22) and
// spliced onto this->pFreeHead (0041ee24-2c), return 1. nNodes <= 0 goes to
// 0x0041ee3d: the ORIGINAL bug - it writes through the nNodes value as a pointer
// (NULL/negative fault or corrupts that dword) and links the fake node; reproduced
// verbatim. Failure paths (malloc/realloc NULL, array NULL) go to 0x0041ee5e =
// XOR EAX, return 0.
int32_t __attribute__((thiscall)) CFreeListPool_GrowByChunk(void *pPool, int32_t nNodes) {
    CFreeListPool *this_ptr = (CFreeListPool *)pPool;
    void *local_slab[2];                       // 0041ed34 [ESP+0x18]=this; 0041ed40 [ESP+0x10]=slab
    local_slab[1] = this_ptr;

    uint8_t *pSlab = (uint8_t *)CRT_malloc((size_t)(nNodes * 12)); // 0041ed2a LEA EAX,[EAX+EAX*2]; 0041ed2e SHL 2
    local_slab[0] = pSlab;
    if (pSlab == NULL) {
        return 0;                              // 0041ed46 JZ 0x0041ee5e
    }

    CDynArray *pArr = this_ptr->pBlockArray;   // 0041ed4c
    if (pArr == NULL) {
        return 0;                              // 0041ed51 JZ 0x0041ee5e
    }

    int32_t nCountOld = pArr->nCount;          // 0041ed57 EBP
    int32_t nCap = pArr->nCapacity;            // 0041ed5a
    if (nCountOld == nCap) {                   // 0041ed5d CMP / JNZ 0041edb1
        int32_t nNewBytes = (pArr->nGrowBy + nCap) * pArr->nElemSize; // 0041ed61-ed6b
        int32_t nOldBytes = pArr->nElemSize * nCap;                   // 0041ed6e IMUL EDI,EAX
        void *pNew = CRT_realloc(pArr->pData, (size_t)nNewBytes);    // 0041ed75 realloc
        if (pNew == NULL) {
            return 0;                          // 0041ed81 JZ 0x0041ee5e
        }
        pArr->pData = pNew;                    // 0041ed94 MOV [EBX],EDX
        pArr->nCapacity = nCap + pArr->nGrowBy;// 0041ed87-ed96
        if (pArr->bZeroInit != 0) {            // 0041ed8f [EBX+0x14]; JZ 0041edb1
            uint32_t uDiff = (uint32_t)(nNewBytes - nOldBytes);       // 0041ed9f SUB ECX,EDI
            uint32_t *pZeroDw = (uint32_t *)((uint8_t *)pNew + nOldBytes); // 0041eda1 ADD EDI,EDX
            for (uint32_t n = uDiff >> 2; n != 0; --n) {              // 0041eda5-a8 REP STOSD
                *pZeroDw++ = 0;
            }
            uint8_t *pZeroBy = (uint8_t *)pZeroDw;
            for (uint32_t n = uDiff & 3; n != 0; --n) {               // 0041edac-af REP STOSB
                *pZeroBy++ = 0;
            }
        }
    }

    // 0041edb1-edee: insert the slab pointer as element nCountOld of the block array
    int32_t nElemSize = pArr->nElemSize;       // 0041edb1
    uint8_t *pDst = (uint8_t *)pArr->pData + nCountOld * nElemSize;  // 0041edb4-edbb
    int32_t nMove = pArr->nCount - nCountOld;  // 0041edbd-edc0 (always 0: count untouched yet)
    if (nMove > 0) {                           // 0041edc2 TEST / JLE 0041edd7
        CRT_memmove(pDst + nElemSize, pDst, (size_t)(nMove * nElemSize)); // 0041edcf memmove
    }
    uint32_t uCopySize = (uint32_t)nElemSize;  // 0041edd7-edde (REP MOVSD + MOVSB tail)
    const uint32_t *pSrcDw = (const uint32_t *)&local_slab[0];
    uint32_t *pDstDw = (uint32_t *)pDst;
    for (uint32_t n = uCopySize >> 2; n != 0; --n) {
        *pDstDw++ = *pSrcDw++;
    }
    const uint8_t *pSrcBy = (const uint8_t *)pSrcDw;
    uint8_t *pDstBy = (uint8_t *)pDstDw;
    for (uint32_t n = uCopySize & 3; n != 0; --n) {
        *pDstBy++ = *pSrcBy++;
    }

    pArr->nCount = pArr->nCount + 1;           // 0041edf0-edf8 INC/store [EBX+0x4]

    if (nNodes <= 0) {                         // 0041edfd TEST / JLE 0x0041ee3d
        // 0x0041ee3d-49: original bug - treats the nNodes VALUE as a node pointer.
        void **ppFake = (void **)(intptr_t)nNodes;
        *ppFake = this_ptr->pFreeHead;         // 0041ee49-4b
        this_ptr->pFreeHead = ppFake;          // 0041ee4d
        return 1;                              // 0041ee4f
    }

    // 0041ee01-22: chain the slab nodes (stride 0x0c); pFirst/pLast start as the
    // (overwritten) nNodes value, exactly like the original's EDI/EBX init.
    uint8_t *pFirst = (uint8_t *)(intptr_t)nNodes;
    uint8_t *pLast  = (uint8_t *)(intptr_t)nNodes;
    uint8_t *pCur = pSlab;
    for (int32_t i = 0; i < nNodes; ++i) {
        if (i == 0) {                          // 0041ee0c TEST EDX / JNZ -> EDI=EAX
            pFirst = pCur;
        }
        if (i == nNodes - 1) {                 // 0041ee12 CMP EDX,EBP / JNZ -> EBX=EAX
            pLast = pCur;
        }
        uint8_t *pNext = pCur + 0x0c;          // 0041ee18 LEA ECX,[EAX+0xc]
        *(uint8_t **)(pCur) = pNext;           // 0041ee1c MOV [EAX],ECX
        pCur = pNext;                          // 0041ee20 MOV EAX,ECX
    }
    *(void **)pLast = this_ptr->pFreeHead;     // 0041ee24-2a
    this_ptr->pFreeHead = pFirst;              // 0041ee2c
    return 1;                                  // 0041ee2e MOV EAX,1
}
RE_REPLACE_SIG(0x0041ed20, CFreeListPool_GrowByChunk, "d3dapp.cpp", "83ec088b44");

// 0x0041f010: __stdcall(CNetComponentParam *pParam, CBitStream *pStream), RET 8.
// Quantizes the type-0 normalized float pair (+0x09 fVal0 / +0x0D fVal1) into the
// bitstream per g_NetParamBitTable[uConfig*2]: entry[0] = bits for fVal0, entry[1] =
// bits/flag for fVal1. Multi-bit fVal0 goes through CBitStream_SerializeBit
// (0x0041e850, rebuilt above) when entry[1] > 0, otherwise the original's INLINE
// write loop (0041f0f9-17a); fVal1==1.0f (0x3f800000) encodes as the single-bit flag
// (0041f180-217) and fVal0==1.0f likewise (0041f21b-2a5). Differential-tested
// (self-test) - not read against asm this session.
void __stdcall CNetComponentParam_PackNormalizedFloatPair(CNetComponentParam *pParam, CBitStream *pStream) {
    const int8_t *pEntry = g_NetParamBitTable + (int32_t)pParam->uConfig * 2;
    int8_t bBits0 = pEntry[0];

    if (bBits0 > 1) {
        int8_t bBits1 = pEntry[1];
        if (bBits1 > 0) {
            uint32_t uFlag = (pParam->uVal1 == 0x3f800000u) ? 1u : 0u;
            int32_t nBits = (int32_t)bBits0;
            int32_t nMaxVal = (1 << nBits) - 1;
            int32_t nScale = nMaxVal - 1;

            double dScale = (double)nScale;
            double dHalfStep = (double)g_fConst_0053b750 / dScale;
            double dAdjusted = (double)pParam->fVal0 - dHalfStep;
            int32_t nQuant = x87_ftol((long double)(dAdjusted * dScale));

            if (nQuant == 0) {
                nQuant = nMaxVal - (int32_t)(uFlag & 0xFFu);
            } else if (nQuant > 0) {
                nQuant = nQuant - 1;
            }

            uint32_t uTemp = (uint32_t)nQuant;
            if (nBits > 0) {
                for (int32_t i = 0; i < nBits; ++i) {
                    CBitStream_SerializeBit(pStream, 1, &uTemp, (int)i);
                }
            }
        } else {
            int32_t nBits = (int32_t)bBits0;
            int32_t nScale = (1 << nBits) - 1;

            double dScale = (double)nScale;
            double dHalfStep = (double)g_fConst_0053b750 / dScale;
            double dAdjusted = (double)pParam->fVal0 - dHalfStep;
            uint32_t uQuant = (uint32_t)x87_ftol((long double)(dAdjusted * dScale));

            if (nBits > 0) {
                for (int32_t i = 0; i < nBits; ++i) {
                    if (pStream->nBitCursor < pStream->nMaxBits) {
                        int32_t nTotalBit = pStream->nBitOffset + pStream->nBitCursor;
                        uint8_t *pByte = pStream->pBuffer + (nTotalBit / 8);
                        int32_t nBitInByte = nTotalBit % 8;
                        uint8_t uMask = (uint8_t)(1u << (nBitInByte & 0x1F));
                        if ((uQuant & (1u << (i & 0x1F))) != 0) {
                            *pByte |= uMask;
                        } else {
                            *pByte &= (uint8_t)~uMask;
                        }
                        int32_t nNewCursor = pStream->nBitCursor + 1;
                        pStream->nBitCursor = nNewCursor;
                        CBitStream_ClampBitLength(nNewCursor, &pStream->nBitLength, pStream->nMaxBits);
                    }
                }
            }
        }
    }

    if (pEntry[1] == 1 && pEntry[0] <= 1) {
        uint8_t bBitVal = (pParam->uVal1 == 0x3f800000u) ? 1u : 0u;
        if (pStream->nBitCursor < pStream->nMaxBits) {
            int32_t nTotalBit = pStream->nBitOffset + pStream->nBitCursor;
            uint8_t *pByte = pStream->pBuffer + (nTotalBit / 8);
            int32_t nBitInByte = nTotalBit % 8;
            uint8_t uMask = (uint8_t)(1u << (nBitInByte & 0x1F));
            if ((bBitVal & 1u) != 0) {
                *pByte |= uMask;
            } else {
                *pByte &= (uint8_t)~uMask;
            }
            int32_t nNewCursor = pStream->nBitCursor + 1;
            pStream->nBitCursor = nNewCursor;
            int32_t nValid = (nNewCursor > pStream->nBitLength) ? nNewCursor : pStream->nBitLength;
            pStream->nBitLength = nValid;
            if (nValid >= pStream->nMaxBits) {
                nValid = pStream->nMaxBits;
            }
            pStream->nBitLength = nValid;
        }
    }

    if (pEntry[0] == 1) {
        uint8_t bBitVal = (pParam->uVal0 == 0x3f800000u) ? 1u : 0u;
        if (pStream->nBitCursor < pStream->nMaxBits) {
            int32_t nTotalBit = pStream->nBitOffset + pStream->nBitCursor;
            uint8_t *pByte = pStream->pBuffer + (nTotalBit / 8);
            int32_t nBitInByte = nTotalBit % 8;
            uint8_t uMask = (uint8_t)(1u << (nBitInByte & 0x1F));
            if ((bBitVal & 1u) != 0) {
                *pByte |= uMask;
            } else {
                *pByte &= (uint8_t)~uMask;
            }
            int32_t nNewCursor = pStream->nBitCursor + 1;
            pStream->nBitCursor = nNewCursor;
            int32_t nValid = (nNewCursor > pStream->nBitLength) ? nNewCursor : pStream->nBitLength;
            pStream->nBitLength = nValid;
            if (nValid >= pStream->nMaxBits) {
                nValid = pStream->nMaxBits;
            }
            pStream->nBitLength = nValid;
        }
    }
}
RE_REPLACE_SIG(0x0041f010, CNetComponentParam_PackNormalizedFloatPair, "d3dapp.cpp", "83ec08538b");

// 0x0041f2c0: __fastcall(int32_t nNewPos /*ECX*/, int32_t *pValidBits /*EDX*/,
// int32_t nMaxBits /*[ESP+4]*/), RET 4. nBitLength(+0x14) = max(*pValidBits, nNewPos),
// clamped down when >= nMaxBits. Differential-tested (self-test).
void __attribute__((fastcall)) CBitStream_ClampBitLength(int32_t nNewPos, int32_t *pValidBits, int32_t nMaxBits) {
    int32_t nVal = *pValidBits;
    if (nNewPos > nVal) {
        nVal = nNewPos;
    }
    *pValidBits = nVal;
    if (nVal >= nMaxBits) {
        nVal = nMaxBits;
    }
    *pValidBits = nVal;
}
RE_REPLACE_SIG(0x0041f2c0, CBitStream_ClampBitLength, "d3dapp.cpp", "8b023bc87e");

// 0x0041f2e0: __stdcall(CNetComponentParam *pParam, CBitStream *pStream), RET 8.
// The inverse of CNetComponentParam_PackNormalizedFloatPair: reads the quantized
// fVal0 bits (CBitStream_SerializeBit read mode when entry[1] > 0, the original's
// INLINE read loop bounded by +0x14 otherwise), dequantizes uTemp / ((1<<bits)-1)
// into fVal0, restores fVal1 to g_fConst_0053b754_53b754/0053b758 by the flag bit, and
// single-bit flag reads when entry[0]/entry[1] == 1 (0x3f800000 = "1.0"). Values
// with entry[0]/entry[1] < 1 take the table entry's |value| as the float (0041f2fb-
// 331). Differential-tested (self-test) - not read against asm this session.
void __stdcall CNetComponentParam_UnpackNormalizedFloatPair(CNetComponentParam *pParam, CBitStream *pStream) {
    const int8_t *pEntry = g_NetParamBitTable + (int32_t)pParam->uConfig * 2;
    int8_t bBits0 = pEntry[0];

    if (bBits0 < 1) {
        int32_t nVal0 = (int32_t)bBits0;
        if (nVal0 < 0) {
            nVal0 = -nVal0;
        }
        pParam->fVal0 = (float)(int32_t)(int8_t)nVal0;
    }

    int8_t bBits1 = pEntry[1];
    if (bBits1 < 1) {
        int32_t nVal1 = (int32_t)bBits1;
        if (nVal1 < 0) {
            nVal1 = -nVal1;
        }
        pParam->fVal1 = (float)(int32_t)(int8_t)nVal1;
    }

    uint32_t uTemp = 0;
    if (pEntry[1] == 1 && pEntry[0] <= 1) {
        uTemp = 0;
        CBitStream_SerializeBit(pStream, 0, &uTemp, 0);
        pParam->uVal1 = 0x3f800000u;
    }

    if (pEntry[0] == 1) {
        uTemp = 0;
        CBitStream_SerializeBit(pStream, 0, &uTemp, 0);
        pParam->uVal0 = 0x3f800000u;
    }

    bBits0 = pEntry[0];
    if (bBits0 > 1) {
        if (pEntry[1] > 0) {
            int32_t nBits = (int32_t)bBits0;
            uTemp = 0;
            if (nBits > 0) {
                for (int32_t i = 0; i < nBits; ++i) {
                    CBitStream_SerializeBit(pStream, 0, &uTemp, (int)i);
                }
            }
            int32_t nRead = (int32_t)uTemp;
            int32_t nMaxVal = (1 << (pEntry[0] & 0x1F)) - 1;
            uint8_t bFlag = 0;
            if (nRead > nMaxVal - 2) {
                bFlag = (uint8_t)((uint8_t)nMaxVal - (uint8_t)nRead);
                uTemp = 0;
            } else {
                if (nRead >= 0) {
                    uTemp = (uint32_t)(nRead + 1);
                }
            }
            int32_t nDenom = nMaxVal - 1;
            pParam->fVal0 = (float)((double)(int32_t)uTemp / (double)nDenom);
            if (bFlag != 0) {
                pParam->fVal1 = g_fConst_0053b754_53b754;
            } else {
                pParam->fVal1 = g_fConst_0053b758;
            }
            return;
        }

        int32_t nBits = (int32_t)bBits0;
        uTemp = 0;
        if (nBits > 0) {
            for (int32_t i = 0; i < nBits; ++i) {
                if (pStream->nBitCursor < pStream->nBitLength) {
                    uint32_t uBitMask = 1u << (i & 0x1F);
                    int32_t nTotalBit = pStream->nBitOffset + pStream->nBitCursor;
                    uint8_t *pByte = pStream->pBuffer + (nTotalBit / 8);
                    int32_t nBitInByte = nTotalBit % 8;
                    uint8_t uByteMask = (uint8_t)(1u << (nBitInByte & 0x1F));
                    if ((*pByte & uByteMask) != 0) {
                        uTemp |= uBitMask;
                    } else {
                        uTemp &= ~uBitMask;
                    }
                    int32_t nNewCursor = pStream->nBitCursor + 1;
                    pStream->nBitCursor = nNewCursor;
                    int32_t nValid = (nNewCursor > pStream->nBitLength) ? nNewCursor : pStream->nBitLength;
                    pStream->nBitLength = nValid;
                    if (nValid >= pStream->nMaxBits) {
                        nValid = pStream->nMaxBits;
                    }
                    pStream->nBitLength = nValid;
                }
            }
        }
        int32_t nDenom = (1 << (pEntry[0] & 0x1F)) - 1;
        pParam->fVal0 = (float)((double)(int32_t)uTemp / (double)nDenom);
    }
}
RE_REPLACE_SIG(0x0041f2e0, CNetComponentParam_UnpackNormalizedFloatPair, "d3dapp.cpp", "83ec105355");

// ===========================================================================
// I100 chunk 4 (M087b, PREP P087h/P087i): the 8-slot network-parameter array of
// CFortressComponent (allocate / configure / set) and the multi-bit stream
// writer that serializes it. 0x0041f510 was read against decomp/strat_all.asm
// IN FULL this session (NOT TESTABLE: it calls Mem_Alloc 0x00523420); 0x0041f580 /
// 0x0041f710 / 0x0041f8d0 / 0x0041fbc0 / 0x0041fca0 are covered by the
// differential self-tests in src/selftest/st_d3dapp.cpp - the PASS proves the
// pNetParams/+0x69c field, the isAuthority (0x624) read and the
// g_fConst_0053b75c/0053b760 constants used below.
// ===========================================================================

// Forwards for the two bit helpers defined at the end of this block.
void __attribute__((thiscall)) CBitStream_SerializeBits(CBitStream *this_ptr, int bWrite, uint32_t *pValue, int nBits);
void __attribute__((fastcall)) BitfieldByte_SetOrClearBit(uint8_t *pByte, uint32_t uBitIndex, char bSet);

#ifndef g_fConst_0053b75c
#endif
#ifndef g_fConst_0053b760
#endif

// 0x0041f510: __thiscall(CFortressComponent *this_ptr /*ECX; PUSH ECX at 0x0041f510,
// POP ECX; RET at 0x0041f570-71 -> RET 0), RET 0. When the sync manager [0x00574644]
// is live (0x0041f511/1c) and the array is still NULL ([this+0x69c], 0x0041f524),
// Mem_Alloc(0x88) (0x0041f52c-36) and initialise 8 records with stride 0x11
// (0x0041f542-5e: nType = -1, uConfig/val pair = 0), then store the pointer at
// +0x69c (0x0041f568) - NULL when the allocation failed (XOR EDI,EDI at 0x0041f518).
void __attribute__((thiscall)) CFortressComponent_AllocNetParamArray(CFortressComponent *this_ptr) {
    if (g_NetSession_574644 != NULL && this_ptr->pNetParams == NULL) {
        CNetComponentParam *pNew = (CNetComponentParam *)Mem_Alloc(0x88); // 8 * 0x11
        if (pNew != NULL) {
            for (int i = 0; i < 8; ++i) {
                pNew[i].nType = -1;      // 0x0041f54e MOV [ECX-0x9],-1
                pNew[i].uConfig = 0;     // 0x0041f551 MOV [ECX-0x5],0
                pNew[i].uVal0 = 0;       // 0x0041f554 MOV [EBP],0
                pNew[i].uVal1 = 0;       // 0x0041f55b MOV [EBP+4],0
            }
        }
        this_ptr->pNetParams = pNew;     // 0x0041f568 MOV [ESI+0x69c],EDI
    }
}
RE_REPLACE_SIG(0x0041f510, CFortressComponent_AllocNetParamArray, "d3dapp.cpp", "51a1444657");

// 0x0041f580: __thiscall(CFortressComponent *this_ptr /*ECX kept in ESI, PUSH/POP
// at 0x0041f580-87*/, int nSlot [ESP+4], uint32_t uType [ESP+8],
// uint32_t uConfig [ESP+0xc]), RET 0xc. Configures one CNetComponentParam and
// clears its value bytes per type; an invalid uType resets nType = -1
// (0x0041f6d5). The slot guard is CMP,9/JAE-style: slot 8 passes and indexes one
// record past the 8 (0x0041f5b6; ai_analysis_index.md:130 "index 8 accepted").
void __attribute__((thiscall)) CFortressComponent_ConfigureNetParam(CFortressComponent *this_ptr, int nSlot, uint32_t uType, uint32_t uConfig) {
    if (this_ptr->pNetParams == NULL || nSlot < 0 || nSlot > 8) {
        return;
    }
    CNetComponentParam *p = &this_ptr->pNetParams[nSlot]; // stride 0x11
    p->bDirty = 0;                                        // 0x0041f5a0-ish store byte
    p->nType = (int)uType;
    p->uConfig = uConfig;
    switch (uType) {
    case 0:
        // 0x0041f5d3: whole 8-byte value pair cleared
        p->uVal0 = 0;
        p->uVal1 = 0;
        return;
    case 2:
        // 0x0041f5df: only the first two flag bytes cleared
        p->bVal0[0] = 0;
        p->bVal0[1] = 0;
        return;
    case 4:
        // 0x0041f5eb: uVal0 = dword [this + 0xdc + uConfig*4] (component float/word
        // block at 0x0dc; component.h names only parts of it, so read raw)
        p->uVal0 = ((const uint32_t *)((const uint8_t *)this_ptr + 0xdc))[uConfig];
        return;
    case 5: {
        // 0x0041f600: high byte clamped to [0,0x1f], low byte to [0,8]; value bytes cleared
        int nHigh = (int)uConfig >> 8;
        if (nHigh >= 0x1f) nHigh = 0x1f;
        if (nHigh <= 0)    nHigh = 0;
        int nLow = (int)(uConfig & 0xffu);
        if (nLow >= 8) nLow = 8;
        if (nLow <= 0) nLow = 0;
        p->uConfig = (uint32_t)((nHigh << 8) | nLow);
        p->uVal0 = 0;
        p->bVal1[0] = 0;
        p->uVal0 = 0;   // 0x0041f5f5/0x0041f646 write uVal0 twice (kept verbatim)
        return;
    }
    case 6: {
        // 0x0041f64e: mask to the low byte first, then clamp (high part always 0 after
        // the mask - the original's quirk, kept) and clear the value bytes
        uint32_t uMasked = uConfig & 0xffu;
        p->uConfig = uMasked;
        int nHigh = (int)uMasked >> 8;
        if (nHigh >= 0x1f) nHigh = 0x1f;
        if (nHigh <= 0)    nHigh = 0;
        int nLow = (int)(uMasked & 0xffu);
        if (nLow >= 8) nLow = 8;
        if (nLow <= 0) nLow = 0;
        p->uConfig = (uint32_t)((nHigh << 8) | nLow);
        p->uVal0 = 0;
        p->bVal1[0] = 0;
        p->uVal0 = 0;   // second write, kept verbatim (0x0041f69b-ish)
        return;
    }
    case 7: {
        // 0x0041f6aa: bit count clamped to [0,0x1f]; value bytes cleared
        int nBits = (int)uConfig;
        if (nBits >= 0x1f) nBits = 0x1f;
        if (nBits <= 0)    nBits = 0;
        p->uConfig = (uint32_t)nBits;
        p->uVal0 = 0;
        p->bVal1[0] = 0;
        p->uVal0 = 0;   // second write, kept verbatim
        return;
    }
    default:
        // 0x0041f6d5: unknown type disables the slot
        p->nType = -1;
        return;
    }
}
RE_REPLACE_SIG(0x0041f580, CFortressComponent_ConfigureNetParam, "d3dapp.cpp", "53568bf133");

// 0x0041f710: __cdecl(CFortressComponent *this_ptr [ESP+4], int nSlot [ESP+8],
// double dVal0 [ESP+0xc], double dVal1 [ESP+0x14]), RET 0 (pThis read by
// MOV ECX,[ESP+4] at 0x0041f710 + 8b 81 9c 06 00 00 = [ECX+0x69c]). Sets one
// net-param slot and marks it dirty; the value layout follows the slot's nType.
void __cdecl CFortressComponent_SetNetParamValue(CFortressComponent *this_ptr, int nSlot, double dVal0, double dVal1) {
    if (this_ptr->pNetParams == NULL || nSlot < 0 || nSlot > 8) {
        return;
    }
    CNetComponentParam *p = &this_ptr->pNetParams[nSlot]; // stride 0x11 (ai_analysis_index:130)
    p->bDirty = 1;                                        // 0x0041f73b-ish
    switch ((uint32_t)p->nType) {
    case 0:
        // 0x0041f75a: the two doubles stored as floats
        p->fVal0 = (float)dVal0;
        p->fVal1 = (float)dVal1;
        return;
    case 2:
        // 0x0041f771: only the authority machine bumps the counter when dVal0 is
        // the "true" flag constant
        if (this_ptr->isAuthority != 0 && dVal0 == (double)g_fConst_0053b754_53b754) {
            p->bVal0[0]++;
        }
        return;
    case 4:
        // 0x0041f79e: uVal0 = dword [this + 0xdc + uConfig*4] (as in 0x0041f580 case 4)
        p->uVal0 = ((const uint32_t *)((const uint8_t *)this_ptr + 0xdc))[p->uConfig];
        return;
    case 5:
    case 6: {
        // 0x0041f7b0 (5) / 0x0041f81b (6): uConfig = [scale-bits:high, count:low].
        // When the high part is set the first flag dword comes from dVal1, and
        // fVal0 = (float)dVal0; the low part counts the flag bits read from the
        // stack double's dwords in order.
        uint32_t uCfg = p->uConfig;
        int nCount = (int)(uCfg & 0xffu);
        const uint32_t *pArg = (const uint32_t *)&dVal0;
        if ((int32_t)(uCfg & 0xffffff00u) > 0) {
            p->fVal0 = (float)dVal0;
            pArg = (const uint32_t *)&dVal1;
        }
        // 0x0041f7e5-0x0041f814: TEST EBX,EBX on the WHOLE stack dword, mask
        // 1 << (i & 7) (MOV BL,1; SHL BL,CL), byte index i>>3 (SAR EAX,3).
        for (int i = 0; i < nCount; ++i) {
            uint32_t uDword = pArg[i];
            uint8_t uMask = (uint8_t)(1u << (i & 7));
            if (uDword != 0) {
                p->bVal1[i >> 3] |= uMask;
            } else {
                p->bVal1[i >> 3] &= (uint8_t)~uMask;
            }
        }
        return;
    }
    case 7: {
        // 0x0041f87e: single flag byte; with the config scale bits set the byte
        // comes from the first byte of dVal1's stack slot instead
        const uint8_t *pArg = (const uint8_t *)&dVal0;
        if ((int32_t)p->uConfig > 0) {
            p->fVal0 = (float)dVal0;
            pArg = (const uint8_t *)&dVal1;
        }
        p->bVal1[0] = *pArg;
        return;
    }
    default:
        // 0x0041f8a0: unknown type disables the slot
        p->nType = -1;
        return;
    }
}
RE_REPLACE_SIG(0x0041f710, CFortressComponent_SetNetParamValue, "d3dapp.cpp", "8b4c240453");

// 0x0041f8d0: __thiscall(CFortressComponent *this_ptr /*ECX; PUSH ECX at 0x0041f8d0,
// MOV EAX,[ECX+0x69c] at 0x0041f8d1*/, int nSlot [ESP+8], CBitStream *pStream
// [ESP+0xc]), RET 8. Serializes net-param slot nSlot into the bit stream and
// clears its dirty flag; an invalid nType resets it to -1 (0x0041fb87). The
// float-pair case 0 delegates to CNetComponentParam_PackNormalizedFloatPair
// (0x0041f010, rebuilt above in this file).
void __attribute__((thiscall)) CFortressComponent_WriteNetParamToBitstream(CFortressComponent *this_ptr, int nSlot, CBitStream *pStream) {
    if (this_ptr->pNetParams == NULL || nSlot < 0 || nSlot > 8) {
        return;
    }
    CNetComponentParam *p = &this_ptr->pNetParams[nSlot];
    p->bDirty = 0;                                        // 0x0041f8f8-0x0041f904
    switch ((uint32_t)p->nType) {
    case 0:
        CNetComponentParam_PackNormalizedFloatPair(p, pStream); // 0x0041f918-28
        return;
    case 2: {
        // 0x0041f92b-59: the 8 low bits of the counter byte, LSB first
        uint32_t uVal = (uint32_t)p->bVal0[0];
        for (int i = 0; i < 8; ++i) {
            CBitStream_SerializeBit(pStream, 1, &uVal, i);
        }
        return;
    }
    case 4: {
        // 0x0041f95c-99: value mapped by the two constants, then 8 bits LSB first.
        // 136f session 376 fix: the original keeps the mapping in x87 registers
        // (FLD [EBP+0x9]; FSUB [0x0053b75c]; FMUL [0x0053b760]; CALL 0x005283d0),
        // a DOUBLE chain would round twice and can change the low serialized bits.
        // The cast goes through int64_t to mirror _ftol (FISTP qword at 0x005283d0,
        // caller keeps the low dword at 0041f974 - see the SerializeState note).
        long double q = ((long double)p->fVal0 - (long double)g_fConst_0053b75c)
                      * (long double)g_fConst_0053b760;
        uint32_t uVal = (uint32_t)(int32_t)(int64_t)q;
        for (int i = 0; i < 8; ++i) {
            CBitStream_SerializeBit(pStream, 1, &uVal, i);
        }
        return;
    }
    case 5: {
        // 0x0041f99c-0x0041fa5c: quantized value over (uConfig>>8) bits written one
        // at a time, then the flag bits (bit i AND NOT -> cleared in the record).
        uint32_t uCfg = p->uConfig;
        int nLow  = (int)(uCfg & 0xffu);
        int nHigh = (int)uCfg >> 8;
        if (nHigh > 0) {
            int nScale = (int32_t)((1u << (nHigh & 31)) - 1u); // SHL-CL mask of the asm
            // 136f session 376 fix: mirror of the original register chain
            // FILD nScale; FLD [0x0053b750]; FDIV ST0,ST1; FSUBR [EBP+0x9];
            // FMUL ST1; CALL 0x005283d0 (asm.py 0041f9b5-0041f9db / fa71-fa95 /
            // fb19-fb3d) - one unrounded long double chain. _ftol (0x005283d0) stores
            // FISTP QWORD and the caller keeps the low dword, so the cast goes through
            // int64_t: overflow/NaN yields 0 on both sides (session 377 Ghidra re-check).
            long double nScaleLD = (long double)(int32_t)nScale;
            uint32_t uQuant = (uint32_t)(int32_t)(int64_t)(
                ((long double)p->fVal0 - (long double)g_fConst_0053b750 / nScaleLD)
                * nScaleLD);
            for (int i = 0; i < nHigh; ++i) {
                CBitStream_SerializeBit(pStream, 1, &uQuant, i);
            }
        }
        for (int i = 0; i < nLow; ++i) {
            uint8_t *pByte = &p->bVal1[i >> 3];
            uint8_t uMask = (uint8_t)(1u << (i & 7));
            uint8_t bOrig = *pByte;
            uint32_t uBit = ((bOrig & uMask) != 0) ? 1u : 0u;
            *pByte = (uint8_t)(bOrig & (uint8_t)~uMask);
            CBitStream_SerializeBit(pStream, 1, &uBit, 0);
        }
        return;
    }
    case 6: {
        // 0x0041fa5f-0x0041fb0b: same quantizer, but the value goes through
        // CBitStream_SerializeBits (0x0041fbc0) and the flag bits through
        // BitfieldByte_SetOrClearBit (0x0041fca0).
        uint32_t uCfg = p->uConfig;
        int nLow  = (int)(uCfg & 0xffu);
        int nHigh = (int)uCfg >> 8;
        if (nHigh > 0) {
            int nScale = (int32_t)((1u << (nHigh & 31)) - 1u); // SHL-CL mask of the asm
            // 136f session 376 fix: mirror of the original register chain
            // FILD nScale; FLD [0x0053b750]; FDIV ST0,ST1; FSUBR [EBP+0x9];
            // FMUL ST1; CALL 0x005283d0 (asm.py 0041f9b5-0041f9db / fa71-fa95 /
            // fb19-fb3d) - one unrounded long double chain. _ftol (0x005283d0) stores
            // FISTP QWORD and the caller keeps the low dword, so the cast goes through
            // int64_t: overflow/NaN yields 0 on both sides (session 377 Ghidra re-check).
            long double nScaleLD = (long double)(int32_t)nScale;
            uint32_t uQuant = (uint32_t)(int32_t)(int64_t)(
                ((long double)p->fVal0 - (long double)g_fConst_0053b750 / nScaleLD)
                * nScaleLD);
            CBitStream_SerializeBits(pStream, 1, &uQuant, nHigh);
        }
        for (int i = 0; i < nLow; ++i) {
            uint8_t *pByte = &p->bVal1[i >> 3];
            uint32_t uBitIdx = (uint32_t)(i & 7);
            uint8_t uMask = (uint8_t)(1u << uBitIdx);
            int bIsSet = ((*pByte & uMask) != 0) ? 1 : 0;
            BitfieldByte_SetOrClearBit(pByte, uBitIdx, 0);
            CBitStream_SerializeBit(pStream, 1, (uint32_t *)&bIsSet, 0);
        }
        return;
    }
    case 7: {
        // 0x0041fb0e-84: uConfig = bit count of the quantized value, then the
        // flag byte as 8 bits
        int nBits = (int)p->uConfig;
        if (nBits > 0) {
            int nScale = (int32_t)((1u << (nBits & 31)) - 1u); // SHL-CL mask of the asm
            // 136f session 376 fix: mirror of the original register chain
            // FILD nScale; FLD [0x0053b750]; FDIV ST0,ST1; FSUBR [EBP+0x9];
            // FMUL ST1; CALL 0x005283d0 (asm.py 0041f9b5-0041f9db / fa71-fa95 /
            // fb19-fb3d) - one unrounded long double chain. _ftol (0x005283d0) stores
            // FISTP QWORD and the caller keeps the low dword, so the cast goes through
            // int64_t: overflow/NaN yields 0 on both sides (session 377 Ghidra re-check).
            long double nScaleLD = (long double)(int32_t)nScale;
            uint32_t uQuant = (uint32_t)(int32_t)(int64_t)(
                ((long double)p->fVal0 - (long double)g_fConst_0053b750 / nScaleLD)
                * nScaleLD);
            for (int i = 0; i < nBits; ++i) {
                CBitStream_SerializeBit(pStream, 1, &uQuant, i);
            }
        }
        uint32_t uByteVal = (uint32_t)p->bVal1[0];
        for (int i = 0; i < 8; ++i) {
            CBitStream_SerializeBit(pStream, 1, &uByteVal, i);
        }
        return;
    }
    default:
        p->nType = -1;                                    // 0x0041fb87
        return;
    }
}
RE_REPLACE_SIG(0x0041f8d0, CFortressComponent_WriteNetParamToBitstream, "d3dapp.cpp", "518b819c06");

// 0x0041fbc0: __thiscall(CBitStream *this_ptr /*ECX kept in ECX/EBX; PUSH/POP at
// 0x0041fbc0-8b d9*/, int bWrite [ESP+4], uint32_t *pValue [ESP+8],
// int nBits [ESP+0xc]), RET 0xc. Writes/reads nBits bits: bit i of *pValue with
// bit (nBitOffset + nBitCursor) of the buffer, advancing the cursor; bits past
// the limit (nMaxBits when writing, nBitLength when reading) are skipped but
// still advance nothing.
void __attribute__((thiscall)) CBitStream_SerializeBits(CBitStream *this_ptr, int bWrite, uint32_t *pValue, int nBits) {
    if (nBits <= 0) {   // 0x0041fbc9-0x0041fbcf (48 / TEST ECX)
        return;
    }
    for (int i = 0; i < nBits; ++i) {
        int nLimit = (bWrite != 0) ? this_ptr->nMaxBits : this_ptr->nBitLength;
        if (this_ptr->nBitCursor < nLimit) {              // 0x0041fbe3-0x0041fbf8
            uint32_t uValMask = 1u << (i & 0x1f);
            int nTotalBit = this_ptr->nBitOffset + this_ptr->nBitCursor;
            uint8_t *pByte = this_ptr->pBuffer + nTotalBit / 8;
            uint8_t uByteMask = (uint8_t)(1u << (nTotalBit % 8));
            if (bWrite != 0) {                            // 0x0041fc2f-61
                if ((*pValue & uValMask) != 0) {
                    *pByte |= uByteMask;
                } else {
                    *pByte &= (uint8_t)~uByteMask;
                }
            } else {
                if ((*pByte & uByteMask) != 0) {
                    *pValue |= uValMask;
                } else {
                    *pValue &= ~uValMask;
                }
            }
            int nNewCursor = this_ptr->nBitCursor + 1;    // 0x0041fc63-85
            this_ptr->nBitCursor = nNewCursor;
            int nValid = (nNewCursor > this_ptr->nBitLength) ? nNewCursor : this_ptr->nBitLength;
            if (nValid >= this_ptr->nMaxBits) {
                nValid = this_ptr->nMaxBits;
            }
            this_ptr->nBitLength = nValid;
        }
    }
}
RE_REPLACE_SIG(0x0041fbc0, CBitStream_SerializeBits, "d3dapp.cpp", "8b44240c53");

// 0x0041fca0: __fastcall(uint8_t *pByte /*ECX: MOV EAX,ECX at 0x0041fca0*/,
// uint32_t uBitIndex /*EDX: MOV ESI,EDX*/, char bSet /*[ESP+8] after the PUSH
// ESI: MOV CL,[ESP+8]*/, RET 4). Sets or clears bit (uBitIndex & 0x1f) of *pByte.
void __attribute__((fastcall)) BitfieldByte_SetOrClearBit(uint8_t *pByte, uint32_t uBitIndex, char bSet) {
    uint8_t uMask = (uint8_t)(1u << (uBitIndex & 0x1f));  // 0x0041fcaa SHL (b2 01 base)
    if (bSet != 0) {                                      // 0x0041fca9 TEST CL,CL
        *pByte |= uMask;
    } else {
        *pByte &= (uint8_t)~uMask;
    }
}
RE_REPLACE_SIG(0x0041fca0, BitfieldByte_SetOrClearBit, "d3dapp.cpp", "8bc1568a4c");

// I101 chunk 1 (M088, P088a): the READ side of the net-param family:
// CFortressComponent_ReadNetParamFromBitstream (0x0041fcd0), IsNetParamDirty
// (0x0041ffc0), GetNetParamValue (0x0041fff0), FreeNetParamArray (0x004201f0),
// and the quantization-table helpers CQuantizationTable_Init/Free
// (0x00420220/0x00420280).

#ifndef g_fConst_0053b764
#endif

// 0x0041fcd0: __thiscall(CFortressComponent *this_ptr, int nSlot, CBitStream *pStream),
// RET 0x8 (2 stack args; exit tail 0x0041ff8b..90). Reads one CNetComponentParam back
// from the bitstream - the inverse of CFortressComponent_WriteNetParamToBitstream -
// and sets bDirty at 0x0041fd0c (MOV byte [EBP+0x8],1) BEFORE the switch.
// Guards: pNetParams NULL (0x0041fcdc JZ), nSlot < 0 (0x0041fce9 JL), nSlot > 8
// (0x0041fcf4 JG) all jump to the plain exit. Slot base = pNetParams + 0x11*nSlot
// (0x0041fcfc SHL 4 then two ADDs). The switch is a jump table at 0x0041ff94
// (0x0041fd19 JMP [EAX*4+..]) for nType 0..7; nType 1/3 and > 7 (0x0041fd13 JA and
// the table entries) run 0x0041ff84 MOV [EBP],-1 -> nType = -1.
void __attribute__((thiscall)) CFortressComponent_ReadNetParamFromBitstream(CFortressComponent *this_ptr, int nSlot, CBitStream *pStream) {
    CNetComponentParam *pParams = this_ptr->pNetParams;
    if (!pParams || nSlot < 0 || nSlot > 8) {
        return;
    }
    CNetComponentParam *p = &pParams[nSlot];
    int32_t nType = p->nType;
    p->bDirty = 1;                                  // 0x0041fd0c

    switch (nType) {
    case 0:
        CNetComponentParam_UnpackNormalizedFloatPair(p, pStream); // 0x0041fd26 CALL 0x0041f2e0
        return;

    case 2: {                                       // 8-bit loop 0x0041fd42-55 into a
        uint32_t uVal = 0;                          // scratch dword; only the low byte
        for (int32_t i = 0; i < 8; ++i) {           // is stored at +0x09 (valCur, +0x0a
            CBitStream_SerializeBit(pStream, 0, &uVal, (int)i); // untouched)
        }
        p->bVal0[0] = (uint8_t)uVal;                // 0x0041fd57-5b
        return;
    }

    case 4: {                                       // same 8-bit loop, then
        uint32_t uVal = 0;                          // FILD; FMUL [0x0053b764] (0x0041fd8a-d);
        for (int32_t i = 0; i < 8; ++i) {           // FSTP [EBP+0x9]
            CBitStream_SerializeBit(pStream, 0, &uVal, (int)i);
        }
        p->fVal0 = (float)(int32_t)uVal * g_fConst_0053b764;
        return;
    }

    case 5: {
        int32_t nCfg = (int32_t)p->uConfig;
        int32_t nFloatBits = nCfg >> 8;             // 0x0041fdaa SAR 8 (signed)
        int32_t nFlagBits = nCfg & 0xff;            // 0x0041fdad AND 0xff
        if (nFloatBits > 0) {                       // 0x0041fdb4 JLE -> flag test only
            uint32_t uVal = 0;
            for (int32_t i = 0; i < nFloatBits; ++i) {
                CBitStream_SerializeBit(pStream, 0, &uVal, (int)i); // 0x0041fdc0-d3
            }
            int32_t nDenom = (int32_t)(uint32_t)(1u << (nFloatBits & 31)) - 1; // 0x0041fde2-eb SHL/DEC
            p->fVal0 = (float)(int32_t)uVal / (float)nDenom; // 0x0041fd8a FILD/FIDIV/FSTP [EAX+0x9]
        }
        if (nFlagBits > 0) {                        // 0x0041fdfa-ff8b: per flag bit ONE
            for (int32_t i = 0; i < nFlagBits; ++i) { // SerializeBit(..,0,&bit,0) then set/clear
                uint32_t uBit = 0;                    // bit (i&7) of [param+0xd + (i>>3)]
                CBitStream_SerializeBit(pStream, 0, &uBit, 0);
                uint8_t *pByte = &p->bVal1[i >> 3];
                uint8_t uMask = (uint8_t)(1u << (i & 7));
                if ((uBit & 0xffu) != 0) {          // 0x0041fe36 TEST DL,DL
                    *pByte |= uMask;                // 0x0041fe3c-42
                } else {
                    *pByte &= (uint8_t)~uMask;      // 0x0041fe44-4a
                }
            }
        }
        return;
    }

    case 6: {
        int32_t nCfg = (int32_t)p->uConfig;
        int32_t nFloatBits = nCfg >> 8;             // 0x0041fe6d SAR 8
        int32_t nFlagBits = nCfg & 0xff;            // 0x0041fe6a AND 0xff
        if (nFloatBits > 0) {
            uint32_t uVal = 0;
            CBitStream_SerializeBits(pStream, 0, &uVal, nFloatBits); // single CALL 0x0041fe85
            int32_t nDenom = (int32_t)(uint32_t)(1u << (nFloatBits & 31)) - 1; // 0x0041fe95-9b
            p->fVal0 = (float)(int32_t)uVal / (float)nDenom; // 0x0041fe8a FILD/FIDIV/FSTP
        }
        if (nFlagBits > 0) {                        // flag loop identical to case 5
            for (int32_t i = 0; i < nFlagBits; ++i) {
                uint32_t uBit = 0;
                CBitStream_SerializeBit(pStream, 0, &uBit, 0);
                uint8_t *pByte = &p->bVal1[i >> 3];
                uint8_t uMask = (uint8_t)(1u << (i & 7));
                if ((uBit & 0xffu) != 0) {
                    *pByte |= uMask;
                } else {
                    *pByte &= (uint8_t)~uMask;
                }
            }
        }
        return;
    }

    case 7: {
        int32_t nBits = (int32_t)p->uConfig;        // 0x0041ff0c: WHOLE config = bit count
        if (nBits > 0) {
            uint32_t uVal = 0;
            for (int32_t i = 0; i < nBits; ++i) {   // 0x0041ff1f-32
                CBitStream_SerializeBit(pStream, 0, &uVal, (int)i);
            }
            int32_t nDenom = (int32_t)(uint32_t)(1u << (nBits & 31)) - 1; // 0x0041ff3d-45
            p->fVal0 = (float)(int32_t)uVal / (float)nDenom; // 0x0041ff34 FILD/FIDIV/FSTP
        }
        uint32_t uByte = 0;                         // unconditional 8-bit read
        for (int32_t i = 0; i < 8; ++i) {           // 0x0041ff5c-6f -> +0x0d low byte
            CBitStream_SerializeBit(pStream, 0, &uByte, (int)i);
        }
        p->bVal1[0] = (uint8_t)uByte;               // 0x0041ff71-79
        return;
    }

    default:                                        // 0x0041ff84 MOV dword [EBP],-1
        p->nType = -1;
        return;
    }
}
RE_REPLACE_SIG(0x0041fcd0, CFortressComponent_ReadNetParamFromBitstream, "d3dapp.cpp", "518b919c06");

// 0x0041ffc0: __thiscall(CFortressComponent *this_ptr, int nSlot), RET 0x4
// (bytes 8b 81 9c 06 00 00 = MOV EAX,[ECX+0x69c]; 85 c0 = TEST EAX,EAX; 74 16 = JE 0x0041ffdf).
// Returns the bDirty byte of CNetComponentParam[nSlot], 0 with no param array.
uint8_t __attribute__((thiscall)) CFortressComponent_IsNetParamDirty(CFortressComponent *this_ptr, int nSlot) {
    CNetComponentParam *pParams = this_ptr->pNetParams;
    if (pParams == NULL) {           // 0x0041ffc9 JE
        return 0;
    }
    return pParams[nSlot].bDirty;
}
RE_REPLACE_SIG(0x0041ffc0, CFortressComponent_IsNetParamDirty, "d3dapp.cpp", "8b819c0600");

// 0x0041fff0: __cdecl(CFortressComponent *pComp, int nSlot, uint32_t *pOut1, ...), RET 0
// (0041fff0 bytes 51 8b 44 24 08 53 55 56 8b 80 9c 06 = PUSH ECX; MOV EAX,[ESP+8] = pComp;
// PUSH EBX/EBP/ESI; MOV EAX,[EAX+0x69c]). Reads the unpacked values of CNetComponentParam
// [nSlot] into the out args (order follows the nType switch; float results are written as
// raw dwords) and clears bDirty. Same slot guard as 0x0041f710/0x0041f8d0.
void __cdecl CFortressComponent_GetNetParamValue(CFortressComponent *pComp, int nSlot, uint32_t *pOut1, ...) {
    CNetComponentParam *pParams = pComp->pNetParams;
    if (!pParams || nSlot < 0 || nSlot > 8) {
        return;
    }

    CNetComponentParam *p = &pParams[nSlot];
    int32_t nType = p->nType;
    p->bDirty = 0;

    va_list ap;
    va_start(ap, pOut1);

    switch (nType) {
    case 0: {                         // float pair: both dwords
        uint32_t *pOut2 = va_arg(ap, uint32_t *);
        *pOut1 = p->uVal0;
        *pOut2 = p->uVal1;
        break;
    }

    case 2: {                         // edge-detect byte: valCur(+9) vs valAck(+0x0a)
        if (p->bVal0[0] != p->bVal0[1]) {
            *(float *)pOut1 = g_fConst_0053b754_53b754;
        } else {
            *(float *)pOut1 = g_fConst_0053b758;
        }
        if (p->bVal0[0] != p->bVal0[1]) {
            p->bVal0[1]++;
        }
        break;
    }

    case 4:
        *pOut1 = p->uVal0;
        break;

    case 5:
    case 6: {
        uint32_t uCfg = p->uConfig;
        int32_t nFlagBits = (int32_t)(uCfg & 0xff);
        uint32_t *pTarget = pOut1;
        int bUsedVararg = 0;
        if ((int32_t)(uCfg & 0xffffff00u) > 0) {  // fVal0 present -> consume out1, next from va
            *pOut1 = p->uVal0;
            bUsedVararg = 1;
        }
        if (nFlagBits > 0) {
            for (int32_t i = 0; i < nFlagBits; ++i) {
                uint32_t *pOut = bUsedVararg ? va_arg(ap, uint32_t *) : pTarget;
                bUsedVararg = 1;
                uint8_t *pByte = &p->bVal1[i >> 3];
                uint8_t uMask = (uint8_t)(1u << (i & 7));
                uint8_t uByte = *pByte;
                uint32_t uBitSet = (uByte & uMask) ? 1u : 0u;
                *pByte = (uint8_t)(uByte & (uint8_t)~uMask);  // consumed: the bit is cleared
                *pOut = uBitSet;
            }
        }
        break;
    }

    case 7: {
        uint32_t *pTarget = pOut1;
        if ((int32_t)p->uConfig > 0) { // 0x0042019b-d TEST ECX,ECX / JLE (signed)
            *pOut1 = p->uVal0;
            pTarget = va_arg(ap, uint32_t *);
        }
        *pTarget = (uint32_t)p->bVal1[0];
        break;
    }

    default:
        p->nType = -1;                // invalid slot content: poison the type (as 0x0041f8d0)
        break;
    }

    va_end(ap);
}
RE_REPLACE_SIG(0x0041fff0, CFortressComponent_GetNetParamValue, "d3dapp.cpp", "518b442408");

// 0x004201f0: __thiscall(CFortressComponent *this_ptr), RET 0 (asm checked:
// 0x004201f3 MOV EAX,[ESI+0x69c]; 0x004201fb JZ; PUSH EAX; CALL 0x00523220
// (cdecl Mem_Free, ADD ESP,4 at 0x00420203); 0x00420206 [ESI+0x69c] := 0 AFTER
// the free). Called from the component dtor chain (CALL at 0x00440385 in 0x0043f730).
void __attribute__((thiscall)) CFortressComponent_FreeNetParamArray(CFortressComponent *this_ptr) {
    if (this_ptr->pNetParams != NULL) {
        Mem_Free(this_ptr->pNetParams);
        this_ptr->pNetParams = NULL;
    }
}
RE_REPLACE_SIG(0x004201f0, CFortressComponent_FreeNetParamArray, "d3dapp.cpp", "568bf18b86");

// NEW TYPE (M088): the quantization lookup table CNetTransport_Ctor (0x0040f450)
// builds at self+0x4c with count 4 (RE_NOTES 21021); net_transport.cpp already
// calls 0x00420220/0x00420280 through RE_FUNC macros - after these hooks the jmp
// lands on the C code below.
struct CQuantizationTable {
    int32_t *pTable; // +0x00
    int32_t shift;   // +0x04: 31 - (smallest exp with 2^exp > count)
};
static_assert(sizeof(CQuantizationTable) == 0x08, "CQuantizationTable size");
static_assert(offsetof(CQuantizationTable, pTable) == 0x00, "CQuantizationTable::pTable");
static_assert(offsetof(CQuantizationTable, shift) == 0x04, "CQuantizationTable::shift");

// 0x00420220: __thiscall(CQuantizationTable *this_ptr, int count), RET 0x4 (asm
// checked: table = CRT_malloc(count*4) via CALL 0x005230f0 at 0x00420230; the
// exp loop 0x00420240-4a is INC/1<<CL/CMP EDX,ESI/JLE, skipped when count < 0
// (JL 0x0042024c with exp = 0); shift = 31 - exp at 0x0042024c-53; fill loop
// 0x0042025c-6c stores (i << shift) + 1; return this, RET 4).
CQuantizationTable * __attribute__((thiscall)) CQuantizationTable_Init(CQuantizationTable *this_ptr, int count) {
    this_ptr->pTable = (int32_t *)CRT_malloc((size_t)(count * 4));
    int32_t exp = 0;
    if (count >= 0) {                                   // 0x0042023a-3c
        do {                                            // LAB_00420240
            ++exp;
        } while ((int32_t)(uint32_t)(1u << (exp & 31)) <= count);
    }
    this_ptr->shift = 31 - exp;                         // 0x0042024c-53
    for (int32_t i = 0; i < count; ++i) {               // 0x00420258 JLE skips
        this_ptr->pTable[i] =
            (int32_t)(uint32_t)((uint32_t)i << (this_ptr->shift & 31)) + 1;
    }
    return this_ptr;
}
RE_REPLACE_SIG(0x00420220, CQuantizationTable_Init, "d3dapp.cpp", "568b742408");

// 0x00420280: __thiscall(CQuantizationTable *this_ptr), RET 0 (asm checked, all
// 16 B: 0x00420280 MOV EAX,[ECX]; TEST; JZ 0x0042028f; PUSH EAX; CALL 0x00523220
// (cdecl Mem_Free, ADD ESP,4); RET). NO null-store - the +0x00 pointer dangles
// in the original; kept. Called from CNetTransport_Dtor (0x0040f9f0, CALL at 0x0040fbb3).
void __attribute__((thiscall)) CQuantizationTable_Free(CQuantizationTable *this_ptr) {
    if (this_ptr->pTable != NULL) {   // 0x00420284 JZ
        Mem_Free(this_ptr->pTable);   // 0x00420287 CALL 0x00523220
    }
}
RE_REPLACE_SIG(0x00420280, CQuantizationTable_Free, "d3dapp.cpp", "8b0185c074");

// 0x00420920: __fastcall(DDSURFACEDESC *pDesc /*ECX*/, void *pSurfObj /*EDX*/), RET 0
// (asm checked; the ECX/EDX convention is what the three call sites use -
// 0x00470d67, 0x00476dc6, 0x004aa8d1, see also projectile.cpp:5049/world.cpp:4817).
// Zeroes 0x1b dwords = 0x6c B (MOV ECX,0x1b; XOR EAX; REP STOSD at 0x00420924-2d),
// writes dwSize = 0x6c UNCONDITIONALLY (0x00420931, before the NULL branch lands),
// returns DDERR_GENERIC 0x88760082 with pSurfObj NULL (0x00420939). Otherwise
// EAX = *(void **)pSurfObj and 0x00420943-45 PUSHes desc, THEN the object, then
// CALL [EAX+0x58] with no ADD ESP after -> the slot takes BOTH args on the stack
// and pops them: __stdcall(pThis, pDesc), NOT a COM thiscall (the PREP's
// surf->GetSurfaceDesc(desc) would pass this in ECX and corrupt the stack).
HRESULT __fastcall D3DApp_GetSurfaceDesc(DDSURFACEDESC *pDesc, void *pSurfObj) {
    memset(pDesc, 0, 0x6c);                  // 0x00420924-2d
    pDesc->dwSize = 0x6c;                    // 0x00420931
    if (pSurfObj == NULL) {                  // 0x0042092f/0x00420937
        return (HRESULT)0x88760082;          // 0x00420939 DDERR_GENERIC
    }
    typedef HRESULT (__stdcall *GetSurfaceDescSlotFn)(void *pThis, DDSURFACEDESC *pDesc2);
    return ((GetSurfaceDescSlotFn)(*(void ***)pSurfObj)[0x58 / 4])(pSurfObj, pDesc); // 0x00420945
}
RE_REPLACE_SIG(0x00420920, D3DApp_GetSurfaceDesc, "d3dapp.cpp", "568bf157b9");

// ---------------------------------------------------------------------------
// 0x004205f0 D3DApp_DDrawCreate (M088, P088b; whole body asm-checked this session;
// display_map.md §9 "### D3DApp_DDrawCreate 0x004205f0 (317 B, __fastcall,
// ECX = &mode_request)" agrees). Globals used here keep the src/data/globals.h
// canonical names where one exists (g_unk_5fe364 :1452, g_pUnk5fe220 :1425,
// g_pSfcFactory_5fe224 :1431, g_SystemPalette_5fcb80 :1402, g_DDResult :1406);
// 0x005426bc/0x005fe228/0x005fc760/0x0053b7d0 had no name in src/ before this
// chunk. The two error texts are the exe strings at 0x5426ec/0x5426c0.
// ---------------------------------------------------------------------------
#ifndef Strat_ReportError
#define Strat_ReportError  RE_FUNC(void (__cdecl *)(const char *, ...), 0x429470)
#endif
#ifndef DD_ErrorString
#define DD_ErrorString     RE_FUNC(const char *(__fastcall *)(HRESULT), 0x422d60) // ECX=hr
#endif
#ifndef g_DDResult
#endif
// g_SystemPalette_5fcb80 (0x005fcb80) is already the globals.h:1402 macro (PaletteEntryRGBA*);
// globals.h reaches this TU through menu_widgets.h, so no local define here.

// M127d-8 (standalone): 0x00527e60/66 are 1998 import THUNKS, not library code
// (Ghidra read_memory of their bytes this session: ff25a8046000 = JMP [0x006004a8] and
// ff25a4046000 = JMP [0x006004a4]). scratch/scan.py over original/strat.exe maps those IAT
// slots to DDRAW.dll DirectDrawCreate / DirectDrawEnumerateA. In the exe build the macros
// name <ddraw.h>'s own declarations (ddraw.h:2749/1149: HRESULT WINAPI DirectDrawCreate
// (GUID*,LPDIRECTDRAW*,IUnknown*), DirectDrawEnumerateA(LPDDENUMCALLBACKA,LPVOID) - the same
// argument lists as the RE_FUNC typedefs below); the exe link needs -lddraw (HC8):
// _DirectDrawCreate@12, _DirectDrawEnumerateA@8 (nm libddraw.a).
#ifdef STRAT_STANDALONE
#define DDraw_DirectDrawCreate        DirectDrawCreate
#define DDraw_DirectDrawEnumerateA    DirectDrawEnumerateA
#else
#define DDraw_DirectDrawCreate \
    RE_FUNC(HRESULT (__stdcall *)(GUID *, LPDIRECTDRAW *, IUnknown *), 0x00527e60)
#define DDraw_DirectDrawEnumerateA \
    RE_FUNC(HRESULT (__stdcall *)(LPDDENUMCALLBACKA, LPVOID), 0x00527e66)
#endif

// vtable slot 0 called with all THREE args on the stack (renderqueue.cpp:1055
// idiom; site 0x004206ae PUSHes ppv, riid, This and pops none after - stdcall).
typedef uint32_t (__attribute__((stdcall)) *ComQueryInterfaceFn)(void *self, const void *riid, void **ppv);

#ifdef STRAT_STANDALONE
// ---- 128-fix-9b: standalone rebuilds of the four un-hooked DirectDrawEnumerateA
// callbacks. The proxy build keeps the original 1998 code at these LAB_ VAs
// (check_hooks.py rule (a): no function entry in functions.tsv). Full asm read
// THIS session: 0x00420430 (0x00420430-0x0042050f), 0x00420510
// (0x00420510-0x004205ef), 0x00424760 (0x00424760-0x0042486f), 0x00424870
// (0x00424870-0x0042496d). All four are CALLBACK (RET 0x10, 4 args: LPGUID,
// LPSTR szDriver, LPSTR szDevice, LPVOID ctx); DirectDrawCreate is the thunk at
// 0x00527e60 (DDraw_DirectDrawCreate macro), the QI GUID 0x0053b7d0 =
// g_IID_IDirectDraw2, GetDeviceCaps = vtable slot +0x2c (index 11).
typedef HRESULT (__stdcall *D3DAppGetDeviceCapsFn)(void *pDD, void *pCaps1, void *pCaps2);

// 0x00420430: mode-2 callback from D3DApp_DDrawCreate (site 0x00420644).
// Handles ONLY the guid == NULL (system/default) entry: TEST EAX / JNZ
// 0x004204f8 returns 1 = keep enumerating. DirectDrawCreate(NULL, &dd1, NULL)
// into frame slot [ESP+0xc]; hr != 0 (JNZ 0x00420454) -> keep going. QI
// (IDirectDraw2, slot [ESP+8]); ESI = that hr; dd1 is RELEASED
// unconditionally (0x0042046f-76); ESI != 0 (0x00420479) -> keep going. Two
// 0x16c-byte caps blocks zeroed at frame [ESP+0x10]/[ESP+0x17c], dwSize
// (EDX=0x16c) stored at 0x004204ad/0x004204b1, GetDeviceCaps(dd2, c1, c2)
// @0x004204bc; hr < 0 (JL) OR (c1 dword +4 & 1) == 0 -> Release dd2, keep
// going. Success: g_IsPrimaryDDraw_5fe228 = 1 (0x004204d5), *(void **)ctx
// (frame slot [ESP+0x2f8]; the 0x0042061e/0x00420644 site passes &pDD1) = dd2
// (0x004204df) and the callback returns 0 -> the enumeration STOPS.
static BOOL __stdcall D3DApp_DDEnumCallbackSys_00420430(LPGUID lpGuid, LPSTR pDriver, LPSTR pDevice, LPVOID lpContext)
{
    (void)pDriver; (void)pDevice;
    if (lpGuid != NULL) return TRUE;                     // 0x0042043e JNZ -> LAB_004204f8
    void *pDD1 = NULL;                                   // frame [ESP+0xc]
    if (DDraw_DirectDrawCreate(NULL, (LPDIRECTDRAW *)&pDD1, NULL) != 0) // 0x00420444-54
        return TRUE;
    void *pDD2 = NULL;                                   // frame [ESP+0x8]
    HRESULT hrQi = ((ComQueryInterfaceFn)(*(void ***)pDD1)[0])(pDD1, g_IID_IDirectDraw2, &pDD2); // 0x0042045a-6b
    ((IUnknown *)pDD1)->Release();                       // 0x0042046f-76
    if (hrQi != 0) return TRUE;                          // 0x00420479-7b
    uint32_t caps1[0x5b], caps2[0x5b];                   // frame [ESP+0x10]/[ESP+0x17c]
    memset(caps1, 0, sizeof caps1);                      // 0x0042047d-8d (STOSD 0x5b)
    memset(caps2, 0, sizeof caps2);                      // 0x0042048f-9b
    caps1[0] = 0x16c; caps2[0] = 0x16c;                  // 0x004204ad / 0x004204b1
    if (((D3DAppGetDeviceCapsFn)(*(void ***)pDD2)[11])(pDD2, caps1, caps2) >= 0 // 0x004204bc, JL 0x004204ee
        && (caps1[1] & 1u) != 0) {                       // 0x004204c3-4c8 TEST byte [ESP+0x14],1
        g_IsPrimaryDDraw_5fe228 = 1;                     // 0x004204d5
        *(void **)lpContext = pDD2;                      // 0x004204ca-4df
        return FALSE;                                    // 0x004204e1 -> stops the enumeration
    }
    ((IUnknown *)pDD2)->Release();                       // LAB_004204ee
    return TRUE;                                         // LAB_004204f8
}

// 0x00420510: mode-3 callback from the same function (site 0x0042061e).
// Mirror of 0x00420430 with the polarity flipped: JZ 0x004205d3 -> handles
// ONLY the guid != NULL (hardware) entries, and DirectDrawCreate gets the
// GUID (0x0042052b PUSH EAX). hr tests are TEST/JNZ like 0x00420430. On
// success 0x004205b4 writes g_IsPrimaryDDraw_5fe228 = ESI; ESI is provably 0
// here (0x0042055a JNZ exits when hrQi != 0). Caps blocks at frame
// [ESP+0x10]/[ESP+0x17c] with dwSize stored right after the zero-fill
// (0x00420580/0x00420584); GetDeviceCaps @0x0042059b, caps test at
// 0x004205a2; dd2 -> ctx and return 0 stop the enumeration, everything else
// Releases (LAB_004205c9) and returns 1.
static BOOL __stdcall D3DApp_DDEnumCallbackHw_00420510(LPGUID lpGuid, LPSTR pDriver, LPSTR pDevice, LPVOID lpContext)
{
    (void)pDriver; (void)pDevice;
    if (lpGuid == NULL) return TRUE;                     // 0x0042051e JZ -> LAB_004205d3
    void *pDD1 = NULL;                                   // frame [ESP+0xc]
    if (DDraw_DirectDrawCreate(lpGuid, (LPDIRECTDRAW *)&pDD1, NULL) != 0) // 0x00420524-33
        return TRUE;
    void *pDD2 = NULL;                                   // frame [ESP+0x8]
    HRESULT hrQi = ((ComQueryInterfaceFn)(*(void ***)pDD1)[0])(pDD1, g_IID_IDirectDraw2, &pDD2); // 0x00420539-4a
    ((IUnknown *)pDD1)->Release();                       // 0x0042054e-55
    if (hrQi != 0) return TRUE;                          // 0x00420558-5a
    uint32_t caps1[0x5b], caps2[0x5b];                   // frame [ESP+0x10]/[ESP+0x17c]
    memset(caps1, 0, sizeof caps1);                      // 0x0042055c-6c
    memset(caps2, 0, sizeof caps2);                      // 0x0042056e-7a
    caps1[0] = 0x16c; caps2[0] = 0x16c;                  // 0x00420580 / 0x00420584
    if (((D3DAppGetDeviceCapsFn)(*(void ***)pDD2)[11])(pDD2, caps1, caps2) >= 0 // 0x0042059b, JL 0x004205c9
        && (caps1[1] & 1u) != 0) {                       // 0x004205a2-5a7
        g_IsPrimaryDDraw_5fe228 = 0;                     // 0x004205b4 (ESI, 0 on this path)
        *(void **)lpContext = pDD2;                      // 0x004205a9-5ba (ctx [ESP+0x2f8])
        return FALSE;                                    // 0x004205bc -> stops the enumeration
    }
    ((IUnknown *)pDD2)->Release();                       // LAB_004205c9
    return TRUE;                                         // LAB_004205d3
}
#endif

// 0x004205f0: __fastcall(int *pModeRequest /*ECX*/), RET 0 (frame SUB ESP,8 /
// ADD ESP,8 at all three returns). g_unk_5fe364 := 0 (0x004205ff),
// g_ForceSetCoopLevel := 1 (0x00420604). If *pModeRequest == 3 (0x00420610) or
// == 2 (0x0042063a, re-read AFTER the first branch may have zeroed it) run
// DirectDrawEnumerateA (CALL 0x00527e66) with the original callbacks at
// 0x00420510 / 0x00420430 storing the provider into the [ESP+0xc] slot; on
// (hr != 0) OR (found == NULL) the mode is reset to 0 (0x00420634/0x0042065a).
// With no provider yet (TEST EAX / JNZ 0x004206a1): g_IsPrimaryDDraw_5fe228 := 1
// (0x0042066b, BEFORE the call) and DirectDrawCreate(NULL, &dd1, NULL)
// (0x00527e60, 0x00420671); its hr lands in g_DDResult (0x00420678), failure
// reports "DirectDrawCreate failed.\n%s" + DD_ErrorString(hr ECX=0x0042067f) and
// returns 0 (0x00420681-9c). Then QueryInterface(IDirectDraw2, &dd2) on the
// dd1 vtable (0x004206a1-ae; also reached directly when a provider was found),
// hr again to g_DDResult, same failure block with 0x5426c0 (0x004206b9).
// Success: [0x005fe220] = dd1 (0x004206e1), [0x005fe224] = dd2 (0x004206e6),
// then GetDC(NULL) (IAT 0x00600704), GetSystemPaletteEntries(hdc, 0, 256,
// 0x005fc760) (IAT 0x006004e4), REP MOVSD 0x100 dwords 0x005fc760 -> 0x005fcb80
// (0x00420707-17), ReleaseDC(NULL, hdc) (IAT 0x00600700), return 1 (0x00420721).
int __fastcall D3DApp_DDrawCreate(int *pModeRequest) {
    g_unk_5fe364 = 0;                                   // 0x004205ff
    g_ForceSetCoopLevel = 1;                            // 0x00420604
    void *pDD1 = NULL;                                  // [ESP+0xc]
    void *pDD2 = NULL;                                  // [ESP+0x10]

    if (*pModeRequest == 3) {                           // 0x00420610
        HRESULT hr = DDraw_DirectDrawEnumerateA(
            CB_DDENUMHW_00420510, &pDD1);              // 0x0042061e-23
        if (hr != 0 || pDD1 == NULL) {                  // 0x00420628-32
            *pModeRequest = 0;                          // 0x00420634
        }
    }
    if (*pModeRequest == 2) {                           // 0x0042063a (re-read)
        HRESULT hr = DDraw_DirectDrawEnumerateA(
            CB_DDENUMSYS_00420430, &pDD1);             // 0x00420644-49
        if (hr != 0 || pDD1 == NULL) {
            *pModeRequest = 0;                          // 0x0042065a
        }
    }

    if (pDD1 == NULL) {                                 // 0x00420660/0x00420662
        g_IsPrimaryDDraw_5fe228 = 1;                           // 0x0042066b (before the call)
        g_DDResult = DDraw_DirectDrawCreate(NULL, (LPDIRECTDRAW *)&pDD1, NULL); // 0x00420671
        if (g_DDResult != 0) {                          // 0x0042067d
            Strat_ReportError("DirectDrawCreate failed.\n%s", DD_ErrorString(g_DDResult)); // 0x0042067f-91
            return 0;
        }
    }

    g_DDResult = ((ComQueryInterfaceFn)(*(void ***)pDD1)[0])(pDD1, g_IID_IDirectDraw2, &pDD2); // 0x004206a1-ae
    if (g_DDResult != 0) {                              // 0x004206b7
        Strat_ReportError("DirectDrawCreate QueryInterface failed.\n%s", DD_ErrorString(g_DDResult)); // 0x004206bb-c6
        return 0;
    }

    g_pUnk5fe220 = pDD1;                                // 0x004206e1
    g_pSfcFactory_5fe224 = pDD2;                        // 0x004206e6

    HDC hdc = GetDC(NULL);                              // 0x004206ec CALL [0x00600704]
    GetSystemPaletteEntries(hdc, 0, 256, g_SavedSystemPalette); // 0x00420701 CALL [0x006004e4]
    memcpy(g_SystemPalette_5fcb80, g_SavedSystemPalette, sizeof(PALETTEENTRY) * 256); // 0x00420707-17 REP MOVSD
    ReleaseDC(NULL, hdc);                               // 0x0042071b CALL [0x00600700]
    return 1;                                           // 0x00420721
}
RE_REPLACE_SIG(0x004205f0, D3DApp_DDrawCreate, "d3dapp.cpp", "83ec085356");

// ---------------------------------------------------------------------------
// I101 chunk 2 (P088c/P088d): 0x00420950 CreateFrontAndBackBuffers,
// 0x00421240 CreateAndAttachPalette, 0x00421450 CreateZBuffer,
// 0x00421670 ReleaseSurfaces, 0x00421720 SetCooperativeLevel. All five bodies
// asm-checked in full this session (prep marked every one NOT TESTABLE: they
// need the DirectDraw COM subsystem). MinGW ddraw.h declares the interfaces
// with STDMETHOD = __stdcall and this pushed, which is exactly what the
// original asm does (verified offsets: Release +0x8, AddAttachedSurface +0x0c,
// Blt +0x14, DD2 CreateClipper +0x10 / CreatePalette +0x14 / CreateSurface
// +0x18, GetAttachedSurface +0x30, SetCooperativeLevel +0x50, GetSurfaceDesc
// +0x58, SetClipper +0x70, SetPalette +0x7c); QueryInterface sites use the
// ComQueryInterfaceFn idiom (7519 above). Legacy DDSURFACEDESC is 0x6c and
// IDirectDraw2::CreateSurface takes it in this header.
// Globals reuse the canonical names; the two VAs whose globals.h type is wrong
// for these uses (0x5fe240 void*->int32, 0x5fe23c void**->surface) are retyped
// here (no other use of either name in this TU); new VAs get typed macros.
// ---------------------------------------------------------------------------
#ifndef g_BufferWidth
#endif
#ifndef g_BufferHeight
#endif
#ifndef g_DDClipper
#endif
#ifndef g_PaletteAttached
#endif
#ifndef g_ZBufferInSysMem
#endif
#ifndef g_UseSysMemSurfaces_5fe390
#endif
// g_unk_5fe240 and g_ZBuffer are single globals.h names now (D11); the old
// redefinition-guard pairs and their local #defines are removed.
#ifndef g_BackBufferSurface_5fe234
#endif
#ifndef g_pSurface_5fe238
#endif

// NEW TYPE: the 16-entry D3D driver-info array at 0x005fd540 (fields used by
// 0x00421450 verified against its asm: +0x68 zCaps, +0xa4 isHardware,
// +0xac supportsZBuffer; see D3DApp_CreateZBuffer below).
struct D3DDriverInfo {
    uint8_t unk_000[0x68];
    uint32_t zBufferBitDepthCaps; // +0x68
    uint8_t unk_06c[0x38];
    int32_t isHardware;           // +0xa4
    int32_t unk_0a8;              // +0xa8
    int32_t supportsZBuffer;      // +0xac
    uint8_t unk_0b0[0xa0];
};
static_assert(sizeof(D3DDriverInfo) == 0x150, "D3DDriverInfo size");
static_assert(offsetof(D3DDriverInfo, zBufferBitDepthCaps) == 0x68, "zCaps off");
static_assert(offsetof(D3DDriverInfo, isHardware) == 0xa4, "isHardware off");
static_assert(offsetof(D3DDriverInfo, unk_0a8) == 0xa8, "a8 off");
static_assert(offsetof(D3DDriverInfo, supportsZBuffer) == 0xac, "supportsZBuffer off");
#ifndef g_D3DDrivers
#endif

// Callees (0x00425860/0x004258c0 fastcall-in-ECX from the CALL sites at
// 0x004216e8/0x004216ef seen this session; 0x004d68f0 already rebuilt as a
// thiscall member in sky.cpp:588, prototype copied from explore.cpp:3004).
#ifndef SoftwareCursor_OnFrontBufferChanged
#define SoftwareCursor_OnFrontBufferChanged \
    RE_FUNC(void (__attribute__((thiscall)) *)(IDirectDrawSurface3 *), 0x00425860)
#endif
#ifndef SoftwareCursor_OnBackBufferChanged
#define SoftwareCursor_OnBackBufferChanged \
    RE_FUNC(void (__attribute__((thiscall)) *)(IDirectDrawSurface3 *), 0x004258c0)
#endif
// 0x00422750: called by the original at 0x00420e94 as MOV ECX,1 / CALL (no stack
// arg; EDX left as the Blt LEA leftover = never read). RE_WRAP'd as Hook_Present2
// (texture_restore.cpp:506/460, fastcall(ecx,edx)) -> one-ECX-arg call is compatible.
#ifndef D3DApp_ShowBackBuffer
#define D3DApp_ShowBackBuffer \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(int32_t), 0x00422750)
#endif
// CSkyPalette_LoadWorldSkyPalette (0x004d68f0, thiscall, REBUILT sky.cpp:634)
// is declared by sky.h, included at the top.

// 0x00421670: __cdecl(void), RET 0 (PUSH ESI .. POP ESI; RET at 0x0042171e).
// Releases palette (0x00574984), clipper (0x005fc740), Z buffer (0x005fe23c),
// render target (0x005fe234, only if != back buffer 0x005fe230; always nulled
// at 0x004216d0), GUI surface (0x005fe238), then notifies the software cursor
// twice (XOR ECX,ECX; CALL 0x00425860 / 0x004258c0 at 0x004216e6-ed), then back
// and front buffers (0x005fe230, 0x005fe22c). Every Release is the vtable +0x8
// slot with PUSH this (stdcall, e.g. 0x0042167c-7f). Whole body checked.
void __cdecl D3DApp_ReleaseSurfaces(void) {
    if (g_pDDPalette_574984 != NULL) {                  // 0x00421670-82
        g_pDDPalette_574984->Release();
        g_pDDPalette_574984 = NULL;
    }
    if (g_DDClipper != NULL) {                          // 0x00421688-97
        g_DDClipper->Release();
        g_DDClipper = NULL;
    }
    if (g_ZBuffer != NULL) {                            // 0x0042169d-ac
        ((IDirectDrawSurface3 *)g_ZBuffer)->Release();
        g_ZBuffer = NULL;
    }
    if (g_pBackBuffer_5fe230 != g_BackBufferSurface_5fe234   // 0x004216b2-c8
        && g_BackBufferSurface_5fe234 != NULL) {
        g_BackBufferSurface_5fe234->Release();
    }
    g_BackBufferSurface_5fe234 = NULL;                      // 0x004216d0
    if (g_pSurface_5fe238 != NULL) {                  // 0x004216cb-e0
        g_pSurface_5fe238->Release();
        g_pSurface_5fe238 = NULL;
    }
    SoftwareCursor_OnFrontBufferChanged(NULL);          // 0x004216e6-e8
    SoftwareCursor_OnBackBufferChanged(NULL);           // 0x004216ed-ef
    if (g_pBackBuffer_5fe230 != NULL) {                  // 0x004216f4-03
        g_pBackBuffer_5fe230->Release();
        g_pBackBuffer_5fe230 = NULL;
    }
    if (g_pPrimarySurface_5fe22c != NULL) {              // 0x00421709-18
        g_pPrimarySurface_5fe22c->Release();
        g_pPrimarySurface_5fe22c = NULL;
    }
}
RE_REPLACE_SIG(0x00421670, D3DApp_ReleaseSurfaces, "d3dapp.cpp", "a184495700");

// 0x00421720: __fastcall(HWND hwnd /*ECX*/, int isFullscreen /*EDX*/), RET 0.
// Whole body checked this session. When [0x005426bc] == 0 (0x00421725) and the
// flag [0x005fe364] already equals isFullscreen, jump straight to return 1
// (0x00421734/0x00421740 -> 0x004217ea). Fullscreen (0x0042174a-9c):
// [0x005fcb60]=1 (0x0042174f), IDirectDraw2 vtable +0x50 SetCooperativeLevel
// with PUSH 0x11 (DDSCL_EXCLUSIVE|DDSCL_FULLSCREEN), PUSH ECX, PUSH this
// (0x00421759-5f); hr -> [0x005fd26c] (0x00421764), [0x005fcb60]=0 (0x00421769);
// on hr != 0: DD_ErrorString(ECX=hr, 0x00421777), Strat_ReportError(0x00542ae8,
// str) (0x0042177d-87), return 0; else [0x005fe364]=1, return 1. Windowed
// (0x0042179d-ef): same with PUSH 0x8 (DDSCL_NORMAL) and text 0x00542abc,
// [0x005fe364]=0. The old D3DApp_SetCooperativeLevel RE_FUNC macro and its two call sites
// (menu restore code) now use this rebuilt function directly.
int __fastcall D3DApp_SetCooperativeLevel(HWND hwnd, int isFullscreen) {
    if (g_ForceSetCoopLevel == 0) {                 // 0x00421725
        if (isFullscreen != 0 && g_unk_5fe364 != 0) // 0x0042172e-34
            return 1;
        if (isFullscreen == 0 && g_unk_5fe364 == 0) // 0x0042173a-40
            return 1;
    }
    IDirectDraw2 *pDDraw = (IDirectDraw2 *)(g_pSfcFactory_5fe224);

    if (isFullscreen != 0) {                        // 0x00421748
        g_InModeSwitch = 1;                         // 0x0042174f
        g_DDResult = pDDraw->SetCooperativeLevel(hwnd, DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN); // 0x00421759-5f
        g_InModeSwitch = 0;                         // 0x00421769
        if (g_DDResult != 0) {                      // 0x00421773
            Strat_ReportError(kStr_542ae8, DD_ErrorString(g_DDResult)); // 0x00421777-87
            return 0;                               // 0x0042178a
        }
        g_unk_5fe364 = 1;                           // 0x0042178d
        return 1;                                   // 0x00421797
    }

    g_InModeSwitch = 1;                             // 0x004217a2
    g_DDResult = pDDraw->SetCooperativeLevel(hwnd, DDSCL_NORMAL); // 0x004217ac-b2
    g_InModeSwitch = 0;                             // 0x004217bc
    if (g_DDResult != 0) {                          // 0x004217c6
        Strat_ReportError(kStr_542abc, DD_ErrorString(g_DDResult)); // 0x004217ca-da
        return 0;                                   // 0x004217dd
    }
    g_unk_5fe364 = 0;                               // 0x004217e0
    return 1;                                       // 0x004217ea
}
RE_REPLACE_SIG(0x00421720, D3DApp_SetCooperativeLevel, "d3dapp.cpp", "a1bc265400");

// 0x00421450: __fastcall(int width /*ECX*/, int height /*EDX*/, int driverIndex /*stack*/),
// RET 0x4 (MOV ESI,EDX=height; MOV EBX,ECX=width at 0x0042145d-5f; driverIndex at
// [ESP+0x80] after SUB ESP,0x70 + 3 pushes; c20400 at all 4 returns). Whole body
// checked this session. Releases [0x005fe23c] first (vtable +0x8, 0x00421461-69).
// driverIndex * 0x150 (SHL3/SUB/LEA*3/SHL4 at 0x0042147a-84) indexes g_D3DDrivers:
// supportsZBuffer at +0xac (MOV [EDX+0x005fd5ec] 0x00421487) -> 0 means return 1
// with nothing created. ddsd (0x6c, dwFlags=0x47 CAPS|HEIGHT|WIDTH|ZBUFFERBITDEPTH
// at 0x004214c9) gets dwHeight=ESI, dwWidth=EBX (0x004214d6-dd); caps = isHardware
// at +0xa4 (0x004214ac: NEG/SBB mask) &0x3800 + 0x20800, stored to ddsCaps (+0x68).
// Z bit depth from zBufferBitDepthCaps at +0x68 (0x004214b2 MOV EDX) via its HIGH
// BYTE (TEST DH,1/2/4/8 at 0x004214da-f): bits 8/9/10/11 (=0x100/0x200/0x400/0x800)
// choose 32/24/16/8; none set -> Strat_ReportError(0x00542a00), return 0 (0x0042164b).
// DD2 vtable +0x18 CreateSurface (0x00421520-34), QI(g_iid_53b7f0=+0x0053b7f0 IID
// at 0x0042155b) for IDirectDrawSurface3 writing [0x005fe23c], temp Release; then
// +0x0c AddAttachedSurface: vtable read from [0x005fe230] but THIS pushed is
// [0x005fe234] (render target; all ddraw.dll surface objects share the vtable),
// arg = Z buffer (0x0042158b-9f). GetSurfaceDesc on the Z buffer via +0x58 with
// the NULL -> 0x88760082 branch (0x004215ba-e8). Success stores
// (ddsd.ddsCaps.dwCaps >> 14) & 1 (SHR 0xe/AND 1 at 0x00421631-3c) to
// [0x005fe244] and returns 1. Errors: DD_ErrorString + fmt 0x00542a94 (create/QI),
// 0x00542a68 (attach), 0x00542a34 (desc), then Release [0x005fe23c] -> 0 (0x00421601-2a).
int __fastcall D3DApp_CreateZBuffer(int width, int height, int driverIndex) {
    if (g_ZBuffer != NULL) {                            // 0x00421461-69
        ((IDirectDrawSurface3 *)g_ZBuffer)->Release();
        g_ZBuffer = NULL;
    }

    D3DDriverInfo *drv = &g_D3DDrivers[driverIndex];    // 0x0042147a-84 (*0x150)
    if (drv->supportsZBuffer == 0) {                    // 0x00421487-9c
        return 1;
    }

    DDSURFACEDESC ddsd;
    memset(&ddsd, 0, sizeof(ddsd));                     // 0x0042149f-a6
    ddsd.dwSize = 0x6c;                                 // 0x004214bc
    ddsd.dwFlags = 0x47;                                // 0x004214c9 DDSD_CAPS|HEIGHT|WIDTH|ZBUFFERBITDEPTH
    ddsd.dwHeight = (DWORD)height;                      // 0x004214d6
    ddsd.dwWidth = (DWORD)width;                        // 0x004214dd
    ddsd.ddsCaps.dwCaps =                               // 0x004214ac-e1
        (uint32_t)(drv->isHardware != 0 ? 0x3800 : 0) + 0x20800;
    // priority chain of TEST DH,1/2/4/8 (0x004214da-12), NOT an exact-match switch:
    // the first set bit wins even if several are set.
    if (drv->zBufferBitDepthCaps & 0x100)      ddsd.dwZBufferBitDepth = 32; // 0x004214e7
    else if (drv->zBufferBitDepthCaps & 0x200) ddsd.dwZBufferBitDepth = 24; // 0x004214f6
    else if (drv->zBufferBitDepthCaps & 0x400) ddsd.dwZBufferBitDepth = 16; // 0x00421505
    else if (drv->zBufferBitDepthCaps & 0x800) ddsd.dwZBufferBitDepth = 8;  // 0x00421518
    else {                                       // 0x00421512 -> 0x0042164b
        Strat_ReportError(kStr_542a00);
        return 0;
    }

    IDirectDraw2 *pDDraw = (IDirectDraw2 *)(g_pSfcFactory_5fe224);
    IDirectDrawSurface *pSurf = NULL;                   // [ESP+0xc]
    g_DDResult = pDDraw->CreateSurface(&ddsd, &pSurf, NULL); // 0x00421520-37
    if (g_DDResult != 0) {                              // 0x00421540-4d
        Strat_ReportError(kStr_542a94, DD_ErrorString(g_DDResult));
        goto cleanup_error;
    }

    g_DDResult = ((ComQueryInterfaceFn)(*(void ***)pSurf)[0])( // 0x00421552-65
        pSurf, g_iid_53b7f0, (void **)&g_ZBuffer);
    pSurf->Release();                                   // 0x0042156a-71
    if (g_DDResult != 0) {                              // 0x00421574-89
        Strat_ReportError(kStr_542a94, DD_ErrorString(g_DDResult));
        goto cleanup_error;
    }

    // 0x0042158b-9f (asm read THIS session, M144-2 row 0x00421450):
    //   0x0042158b `MOV EAX,[0x005fe230]`  (g_pBackBuffer_5fe230)
    //   0x00421590/96 `MOV EDX,[0x005fe23c]; PUSH EDX`   (the Z buffer = attached surface)
    //   0x00421597 `MOV ECX,[EAX]`                      (VTABLE from [0x005fe230])
    //   0x00421599/9e `MOV EAX,[0x005fe234]; PUSH EAX`  (THIS = g_BackBufferSurface_5fe234)
    //   0x0042159f `CALL [ECX+0xc]`                     (AddAttachedSurface, slot 3)
    // The 1998 code takes the vtable from ONE global and the this-pointer from the
    // OTHER. The previous C called it on [0x005fe234] and read [0x005fe234]'s own
    // vtable; that is a real (if normally harmless) divergence: with [0x005fe230]
    // NULL the 0x00421597 deref faults the original at address 0 while the C did not.
    // Mirrored exactly below - vtable source [0x005fe230], this [0x005fe234].
    typedef HRESULT(__attribute__((stdcall)) * AddAttachedSurfaceFn_t)(void *self,
                                                                      void *attached);
    g_DDResult = ((AddAttachedSurfaceFn_t)(*(void ***)((void **)g_pBackBuffer_5fe230))[3])(
        (void *)g_BackBufferSurface_5fe234, (void *)g_ZBuffer);
    if (g_DDResult != 0) {                              // 0x004215a9-b8
        Strat_ReportError(kStr_542a68, DD_ErrorString(g_DDResult));
        goto cleanup_error;
    }

    memset(&ddsd, 0, sizeof(ddsd));                     // 0x004215ba-cb
    ddsd.dwSize = 0x6c;                                 // 0x004215cf
    g_DDResult = (g_ZBuffer != NULL)                    // 0x004215cd-d9
        ? ((IDirectDrawSurface3 *)g_ZBuffer)->GetSurfaceDesc(&ddsd)              // 0x004215e0-e8, vtable +0x58
        : (HRESULT)0x88760082;
    if (g_DDResult != 0) {                              // 0x004215eb-fc
        Strat_ReportError(kStr_542a34, DD_ErrorString(g_DDResult));
        goto cleanup_error;
    }

    g_ZBufferInSysMem = (ddsd.ddsCaps.dwCaps >> 14) & 1; // 0x00421631-3c
    return 1;                                           // 0x00421631

cleanup_error:
    // 0x00421606-2a: release Z buffer if any, store 0, return 0
    if (g_ZBuffer != NULL) {
        ((IDirectDrawSurface3 *)g_ZBuffer)->Release();
        g_ZBuffer = NULL;
    }
    return 0;
}
RE_REPLACE_SIG(0x00421450, D3DApp_CreateZBuffer, "d3dapp.cpp", "a13ce25f00");

// 0x00421240: __cdecl(void), RET 0 (PUSH ESI/EDI, ADD ESP,0x6c; RET at all exits).
// Whole body checked this session. memset ddsd (0x1b dwords), dwSize=0x6c, then
// GetSurfaceDesc vtable +0x58 on the BACK buffer [0x005fe230] (NULL ->
// 0x88760082 at 0x00421264); hr -> [0x005fd26c], fmt 0x005429b8 on failure.
// g_IsPalettizedMode := (ddsd.ddpfPixelFormat.dwFlags >> 5) & 1 (0x00421291-a7,
// [ESP+0x54] = desc +0x4c = pixel format dwFlags, bit5 = DDPF_PALETTEINDEXED8).
// EDI is set to 1 here, every "return 1" returns EDI. Branch table on
// [0x00574b44] (globals.h g_bWindowedMode_574b44; this function reads it as a
// palette-disabled switch) x palettized:
//  disabled && palettized -> Strat_ReportError(0x00542978) 1 arg, return 0 (0x004212b2);
//  !disabled && palettized -> attach path 0x00421316;
//  the other two -> 0x004212cb: CSkyPalette_LoadWorldSkyPalette with
//  MOV ECX,0x005fcb80; CALL 0x004d68f0 (0x004212cb-d0, thiscall confirmed), then
//  if [0x00574b44] != 0 return 1 (0x004212d5-dc), else DD2 vtable +0x14
//  CreatePalette(0xc = DDPCAPS_8BIT|DDPCAPS_INITIALIZE in THIS header: MinGW
//  DDPCAPS_8BIT=0x4, INITIALIZE=0x8 - ddraw.h:876-877, see 0x004212f5 PUSH 0xc);
//  success returns 1, failure sets [0x00574b44]=1 and returns 1 (0x00421302-15).
// Attach path: GetDC(NULL)/GetSystemPaletteEntries(hdc,0,256,0x005fcb80)/
// ReleaseDC (IAT [0x00600704]/[0x006004e4]/[0x00600700] at 0x00421316-36),
// peFlags=0x40 at entry 0 byte +3 (0x005fcb83) and entry 255 (0x005fcf7f) via
// MOV AL,0x40 (0x0042133c-48), CSkyPalette again (0x0042134d), CreatePalette
// (fmt 0x0054295c), SetPalette vtable +0x7c on back buffer (fmt 0x00542934),
// on RENDER TARGET [0x005fe234] if != back (0x004213b0-bd, same fmt), on front
// [0x005fe22c] (fmt 0x0054290c), then [0x005fd270]=1 return 1 (0x00421435).
// Cleanup 0x0042140c: Strat_ReportError(fmt, DD_ErrorString(ECX)), then
// Release [0x00574984] and store 0, return 0.
int __cdecl D3DApp_CreateAndAttachPalette(void) {
    DDSURFACEDESC ddsd;
    memset(&ddsd, 0, sizeof(ddsd));                     // 0x0042124b-56
    ddsd.dwSize = 0x6c;                                 // 0x0042125a
    g_DDResult = (g_pBackBuffer_5fe230 != NULL)          // 0x00421258-64
        ? g_pBackBuffer_5fe230->GetSurfaceDesc(&ddsd)    // 0x0042126b-73, vtable +0x58
        : (HRESULT)0x88760082;
    const char *errFmt = NULL;
    if (g_DDResult != 0) {                              // 0x0042127d
        errFmt = kStr_5429b8;
        goto cleanup_error;
    }

    g_IsPalettizedMode = (ddsd.ddpfPixelFormat.dwFlags >> 5) & 1; // 0x00421291-a7
    if (g_bWindowedMode_574b44 != 0) {                  // 0x004212a5-ac
        if (g_IsPalettizedMode != 0) {                  // 0x004212ae
            Strat_ReportError(kStr_542978);
            return 0;                                   // 0x004212bf
        }
    } else if (g_IsPalettizedMode != 0) {
        goto attach_path;                               // 0x004212c9 -> 0x00421316
    }

    // 0x004212cb-dc: palette-less mode (or palette disabled)
    CSkyPalette_LoadWorldSkyPalette(g_SystemPalette_5fcb80); // 0x004212cb-d0
    if (g_bWindowedMode_574b44 == 0) {                  // 0x004212da-dc
        IDirectDraw2 *pDDraw = (IDirectDraw2 *)(g_pSfcFactory_5fe224);
        g_DDResult = pDDraw->CreatePalette(             // 0x004212e2-f8, vtable +0x14
            DDPCAPS_8BIT | DDPCAPS_INITIALIZE,          // PUSH 0xc (ddraw.h:876-877)
            (LPPALETTEENTRY)g_SystemPalette_5fcb80, &g_pDDPalette_574984, NULL);
        if (g_DDResult != 0) {                          // 0x00421302: failure
            g_bWindowedMode_574b44 = 1;                 // 0x00421308 disable palette
            return 1;                                   // 0x0042130e
        }
    }
    return 1;                                           // 0x0042143b

attach_path: {
    // 0x00421316-48: system palette -> game palette, reserve entries 0 and 255
    // (braced so the earlier "goto cleanup_error" does not cross these inits)
    HDC hdc = GetDC(NULL);                              // CALL [0x00600704]
    GetSystemPaletteEntries(hdc, 0, 256, (LPPALETTEENTRY)g_SystemPalette_5fcb80); // [0x006004e4]
    ReleaseDC(NULL, hdc);                               // CALL [0x00600700]
    g_SystemPalette_5fcb80[0].flags = 0x40;             // 0x00421343 MOV [0x005fcb83],AL (PC_RESERVED)
    g_SystemPalette_5fcb80[255].flags = 0x40;           // 0x00421348 MOV [0x005fcf7f],AL
    CSkyPalette_LoadWorldSkyPalette(g_SystemPalette_5fcb80); // 0x0042134d

    IDirectDraw2 *pDDraw2 = (IDirectDraw2 *)(g_pSfcFactory_5fe224);
    g_DDResult = pDDraw2->CreatePalette(                // 0x00421352-68
        DDPCAPS_8BIT | DDPCAPS_INITIALIZE,
        (LPPALETTEENTRY)g_SystemPalette_5fcb80, &g_pDDPalette_574984, NULL);
    if (g_DDResult != 0) {                              // 0x00421372
        errFmt = kStr_54295c;
        goto cleanup_error;
    }

    g_DDResult = g_pBackBuffer_5fe230->SetPalette(g_pDDPalette_574984); // 0x00421386-95 +0x7c
    if (g_DDResult != 0) {                              // 0x0042139f
        errFmt = kStr_542934;
        goto cleanup_error;
    }
    if (g_BackBufferSurface_5fe234 != g_pBackBuffer_5fe230) { // 0x004213b0-bd
        g_DDResult = g_BackBufferSurface_5fe234->SetPalette(g_pDDPalette_574984); // 0x004213c5-c9
        if (g_DDResult != 0) {                          // 0x004213d3
            errFmt = kStr_542934;
            goto cleanup_error;
        }
    }
    g_DDResult = g_pPrimarySurface_5fe22c->SetPalette(g_pDDPalette_574984); // 0x004213e4-f3
    if (g_DDResult != 0) {                              // 0x004213fd
        errFmt = kStr_54290c;
        goto cleanup_error;
    }
    g_PaletteAttached = 1;                              // 0x00421435
    return 1;
}

cleanup_error:
    // 0x0042140c-34
    Strat_ReportError(errFmt, DD_ErrorString(g_DDResult));
    if (g_pDDPalette_574984 != NULL) {
        g_pDDPalette_574984->Release();                 // vtable +0x8, 0x0042141d-23
        g_pDDPalette_574984 = NULL;
    }
    return 0;
}
RE_REPLACE_SIG(0x00421240, D3DApp_CreateAndAttachPalette, "d3dapp.cpp", "83ec6c8b15");

// 0x00420950: __fastcall(HWND hwnd /*ECX*/, int width /*EDX*/, int height /*stack1*/,
// int bpp /*stack2, never read*/, int isFullscreen /*stack3*/), RET 0xc (c20c00 at
// 0x00420e36/0x00420ecf; ECX saved at [ESP+0x8c] 0x00420969, EDX at [ESP+0x14];
// prologue SUB ESP,0xf4 + PUSH EBX/EBP/ESI/EDI = shift 0x104: stack1=[ESP+0x108]
// (read 5x), stack3=[ESP+0x110] loaded at 0x004209ea and tested 0x004209fe
// CMP EAX,EBX / 0x00420a0b JZ 0x00420ed2 (windowed); stack2 [ESP+0x10c] never read).
// F5/A981x fix applied session 139: an earlier merge said "stack2 tested" - that was
// a push miscount. Call sites (both inside the rebuilt D3DApp_CreateWindowAndDevice) now pass the
// ORIGINAL values per slot: windowed 0x004223be-: PUSH EBP=0 (stack3, EBP zeroed at
// 0x0042227e), PUSH -0x64 (stack2), PUSH EDI=h (stack1); fullscreen 0x0042243e-54:
// PUSH 0x1 (stack3), PUSH [mode+0xc]=bpp (stack2), PUSH EDI=h. Runtime behaviour is
// unchanged (caller and callee are both the rebuilt C; no un-rebuilt caller exists). Callers: 0x004223c6/0x00422454
// in D3DApp_CreateWindowAndDevice (next chunk). Whole body (2275 B) checked against the asm this
// session. Structure:
//  teardown 0x00420956-e4: clipper [0x005fc740] Release+NULL; render [0x005fe234]
//  Release if != back [0x005fe230] (store 0 at 0x0042099c); gui [0x004209a6/store
//  0x004209ae]; XOR ECX CALLs to cursor pair 0x00425860/0x004258c0 (thiscall);
//  back, front [0x005fe22c] Release+NULL; g_BufferWidth=[EDX] 0x004209f1,
//  g_BufferHeight=stack1 0x00420a00.
//  fullscreen+separate (0x00420a37, [0x00574b7c]!=0): flags 0x21 (CAPS|BACKBUFFERCOUNT),
//  caps 0x218/0xa18 (0x005fe390 gate), dwBackBufferCount 1; DD2 vtable +0x18
//  CreateSurface; only if hr==0 QI(+0x00) IID 0x0053b7f0 -> [0x005fe22c] then temp
//  +0x8 Release (pattern repeats at every create site); DDResult=hr; [0x005fe248]=0;
//  cursor(front=[0x005fe22c]) BEFORE the hr test (fmt 0x005428d0); GetAttachedSurface
//  +0x30 with local DDSCAPS=4 (DDSCAPS_BACKBUFFER, 0x00420ad3) -> [0x005fe230]
//  (fmt 0x0054289c); cursor(back); desc memset+GetSurfaceDesc +0x58 on back
//  (NULL -> 0x88760082; fmt 0x00542864); [0x005fe240]=1 (0x00420b6b); render target
//  flags 0x7 caps 0x2040/0x2840 QI -> [0x005fe234] (fmt 0x00542834).
//  fullscreen+shared (0x00420bf4): caps 0x2218/0x2a18, same front sequence,
//  [0x005fe248]=0 at 0x00420c8a BEFORE GetAttachedSurface, then 0x00420d18
//  render:=back, [0x005fe240]=1.
//  both -> fall into the GUI block 0x00420d28: desc height/width/flags 0x7 and
//  caps 0x840 CONSTANT (0x00420d37 reads [0x005fe390] but both branches store EAX
//  =0x840 at 0x00420d50/59 - dead test, verified); CreateSurface + QI ->
//  [0x005fe238] (fmt 0x00542804); success -> final block 0x00420e39: RECT at
//  [ESP+0x90]={0,0,width,height}, DDBLTFX at [ESP+0xa0] dwSize=0x64 and the field
//  at +0x50 = 0 (0x00420e7a/0x00420e85; other bytes left as stack junk - the memset
//  below is a safe superset since COLORFILL reads only dwSize/dwFillColor), two
//  Blt vtable +0x14 calls PUSH 0x1000400 = DDBLT_WAIT|DDBLT_COLORFILL with
//  src/srcRect NULL, ShowBackBuffer (MOV ECX,1; CALL 0x00422750 at 0x00420e94-99)
//  between them; return 1.
//  windowed (0x00420ed2): primary desc flags 0x1 caps 0x200 (DDSCAPS_PRIMARYSURFACE),
//  CreateSurface+QI->front+temp Release (fmt 0x005427d0 for BOTH sites);
//  cursor(front), [0x005fe248]=0 at 0x00420f5a; separate (0x00420f89): caps
//  0x40/0x840 QI->back, [0x005fe240]=(caps>>14)&1 (0x00421018-1e), cursor(back),
//  then render 0x2040/0x2840 QI->[0x005fe234] (fmt 0x00542834); shared
//  (0x004210bd): caps 0x2040/0x2840 QI->back (fmt 0x00542834), cursor(back),
//  render:=back (0x00421150); common: desc memset + GetSurfaceDesc on back
//  (fmt 0x00542798), [0x005fe240]=0 (0x004211a6), DD2 +0x10 CreateClipper ->
//  [0x005fc740] (fmt 0x0054277c), clipper +0x20 SetHWnd(0,[hwnd ECX]) (fmt
//  0x00542754), front +0x70 SetClipper (fmt 0x00542724), then JZ 0x00420d28 (GUI
//  block is SHARED with the fullscreen paths, confirmed by 0x0042121b).
//  error cleanup 0x00420db6: Strat_ReportError(fmt, DD_ErrorString(ECX=hr));
//  cursor(NULL); front Release+NULL; render Release if != back && != NULL, store
//  0 (0x00420de5-dd); cursor(NULL); back Release+NULL; clipper Release+NULL;
//  return 0. Error texts match the strings of D3DApp_CreateFrontAndBackBuffers in the xref listing.
// W11 session 7 (modern fix, not in the 1998 code): on mission start the game re-runs
// RestoreDisplayMode -> SetCooperativeLevel(EXCLUSIVE) -> SetDisplayMode -> CreateSurface
// (primary + 1 back buffer). Under DDrawCompat (borderless emulation) the fresh primary
// can already be lost when GetAttachedSurface runs (DDERR_SURFACELOST, the "GetAttached-
// Surface failed to get back buffer" fatal box). The untouched original fails the same
// way (A/B STRAT_RE_DISABLE=all); it is a race with DDrawCompat's present thread, gone
// with slower timing. Restore the primary and retry; any other result is unchanged.
static HRESULT D3DApp_GetBackBufferRetryLost_(DDSCAPS *caps)
{
    HRESULT hr = g_pPrimarySurface_5fe22c->GetAttachedSurface(caps, &g_pBackBuffer_5fe230);
    for (int i = 0; hr == DDERR_SURFACELOST && i < 20; i++) {
        Sleep(50);
        HRESULT rr = g_pPrimarySurface_5fe22c->Restore();
        hr = g_pPrimarySurface_5fe22c->GetAttachedSurface(caps, &g_pBackBuffer_5fe230);
        re_log("d3dapp: GetAttachedSurface lost, retry %d: Restore=%08lx -> %08lx", i + 1,
               (unsigned long)rr, (unsigned long)hr);
    }
    return hr;
}

int __fastcall D3DApp_CreateFrontAndBackBuffers(HWND hwnd, int width, int height,
                                                int bpp, int isFullscreen)
{
    (void)bpp;                                          // stack arg 2: never read
    IDirectDraw2 *pDDraw = (IDirectDraw2 *)(g_pSfcFactory_5fe224);
    DDSURFACEDESC ddsd;
    IDirectDrawSurface *pSurf = NULL;                   // [ESP+0x10]
    DDSCAPS capsIn;                                     // [ESP+0x18]
    const char *errFmt = NULL;
    HRESULT hr;

    if (g_DDClipper != NULL) {                          // 0x00420956-78
        g_DDClipper->Release();
        g_DDClipper = NULL;
    }
    if (g_BackBufferSurface_5fe234 != g_pBackBuffer_5fe230   // 0x0042097e-94
        && g_BackBufferSurface_5fe234 != NULL) {
        g_BackBufferSurface_5fe234->Release();
    }
    g_BackBufferSurface_5fe234 = NULL;                      // 0x0042099c
    if (g_pSurface_5fe238 != NULL) {                  // 0x00420997-a9
        g_pSurface_5fe238->Release();
    }
    g_pSurface_5fe238 = NULL;                         // 0x004209ae
    SoftwareCursor_OnFrontBufferChanged(NULL);          // 0x004209ac-ae
    SoftwareCursor_OnBackBufferChanged(NULL);           // 0x004209b9-bb
    if (g_pBackBuffer_5fe230 != NULL) {                  // 0x004209c0-cf
        g_pBackBuffer_5fe230->Release();
        g_pBackBuffer_5fe230 = NULL;
    }
    if (g_pPrimarySurface_5fe22c != NULL) {              // 0x004209d5-e4
        g_pPrimarySurface_5fe22c->Release();
        g_pPrimarySurface_5fe22c = NULL;
    }

    g_BufferWidth = width;                              // 0x004209f1
    g_BufferHeight = height;                            // 0x00420a00

    if (isFullscreen != 0) {                            // 0x00420a06-a0b
        memset(&ddsd, 0, sizeof(ddsd));                 // 0x00420a11-17
        ddsd.dwSize = 0x6c;                             // 0x00420a25
        ddsd.dwFlags = DDSD_CAPS | DDSD_BACKBUFFERCOUNT;// 0x00420a29 (0x21)
        if (g_UseLowResRenderTarget != 0) {             // 0x00420a19-31
            ddsd.ddsCaps.dwCaps =
                (g_UseSysMemSurfaces_5fe390 != 0) ? 0xa18 : 0x218;  // 0x00420a3c-53
            ddsd.dwBackBufferCount = 1;                 // 0x00420a49
            hr = pDDraw->CreateSurface(&ddsd, &pSurf, NULL);   // 0x00420a5e-71 +0x18
            if (hr == 0) {                              // 0x00420a76
                hr = ((ComQueryInterfaceFn)(*(void ***)pSurf)[0])( // 0x00420a7a-8b
                    pSurf, g_iid_53b7f0, (void **)&g_pPrimarySurface_5fe22c);
                pSurf->Release();                       // 0x00420a8f-96
            }
            g_DDResult = hr;                            // 0x00420a9f
            g_unk_5fe248 = 0;                           // 0x00420aa5 FrontBufferInSysMem
            SoftwareCursor_OnFrontBufferChanged(g_pPrimarySurface_5fe22c); // 0x00420aab
            if (g_DDResult != 0) {                      // 0x00420ab6
                errFmt = kStr_5428d0;
                goto cleanup_error;
            }
            capsIn.dwCaps = DDSCAPS_BACKBUFFER;         // 0x00420ad3 (4)
            g_DDResult = D3DApp_GetBackBufferRetryLost_(&capsIn); // 0x00420ae3-e4 +0x30 (+W11 S7 retry)
            if (g_DDResult != 0) {                      // 0x00420aee
                errFmt = kStr_54289c;
                goto cleanup_error;
            }
            SoftwareCursor_OnBackBufferChanged(g_pBackBuffer_5fe230); // 0x00420b02-08
            memset(&ddsd, 0, sizeof(ddsd));             // 0x00420b13-1e
            ddsd.dwSize = 0x6c;                         // 0x00420b22
            g_DDResult = (g_pBackBuffer_5fe230 != NULL)  // 0x00420b20-28
                ? g_pBackBuffer_5fe230->GetSurfaceDesc(&ddsd)  // 0x00420b2f-37 +0x58
                : (HRESULT)0x88760082;
            if (g_DDResult != 0) {                      // 0x00420b3a
                errFmt = kStr_542864;
                goto cleanup_error;
            }
            g_unk_5fe240 = 1;                           // 0x00420b6b BackBufferInSysMem
            ddsd.dwFlags = DDSD_CAPS | DDSD_HEIGHT | DDSD_WIDTH; // 0x00420b75 (0x7)
            ddsd.dwHeight = (DWORD)height;              // 0x00420b60
            ddsd.dwWidth = (DWORD)width;                // 0x00420b60/7d: +0x8=height, +0xc=width
            ddsd.ddsCaps.dwCaps =
                (g_UseSysMemSurfaces_5fe390 != 0) ? 0x2840 : 0x2040;  // 0x00420b81-8e
            hr = pDDraw->CreateSurface(&ddsd, &pSurf, NULL);   // 0x00420b99-ac
            if (hr == 0) {
                hr = ((ComQueryInterfaceFn)(*(void ***)pSurf)[0])( // 0x00420bb5-c6
                    pSurf, g_iid_53b7f0, (void **)&g_BackBufferSurface_5fe234);
                pSurf->Release();                       // 0x00420bca-d1
            }
            g_DDResult = hr;                            // 0x00420bd6
            if (hr != 0) {                              // 0x00420bdc
                errFmt = kStr_542834;
                goto cleanup_error;
            }
        } else {                                        // 0x00420bf4 shared target
            ddsd.ddsCaps.dwCaps =
                (g_UseSysMemSurfaces_5fe390 != 0) ? 0x2a18 : 0x2218;  // 0x00420bf9-c10
            ddsd.dwBackBufferCount = 1;                 // 0x00420c06
            hr = pDDraw->CreateSurface(&ddsd, &pSurf, NULL);   // 0x00420c1b-2e
            if (hr == 0) {
                hr = ((ComQueryInterfaceFn)(*(void ***)pSurf)[0])( // 0x00420c37-48
                    pSurf, g_iid_53b7f0, (void **)&g_pPrimarySurface_5fe22c);
                pSurf->Release();                       // 0x00420c4c-53
            }
            g_DDResult = hr;                            // 0x00420c5c
            SoftwareCursor_OnFrontBufferChanged(g_pPrimarySurface_5fe22c); // 0x00420c62
            if (g_DDResult != 0) {                      // 0x00420c6d
                errFmt = kStr_5428d0;
                goto cleanup_error;
            }
            g_unk_5fe248 = 0;                           // 0x00420c8a (before attach)
            capsIn.dwCaps = DDSCAPS_BACKBUFFER;         // 0x00420c90 (4)
            g_DDResult = D3DApp_GetBackBufferRetryLost_(&capsIn); // 0x00420ca0-a1 +0x30 (+W11 S7 retry)
            if (g_DDResult != 0) {                      // 0x00420cab
                errFmt = kStr_54289c;
                goto cleanup_error;
            }
            SoftwareCursor_OnBackBufferChanged(g_pBackBuffer_5fe230); // 0x00420cbf-c5
            memset(&ddsd, 0, sizeof(ddsd));             // 0x00420cd0-db
            ddsd.dwSize = 0x6c;                         // 0x00420cdf
            g_DDResult = (g_pBackBuffer_5fe230 != NULL)  // 0x00420cdd-e5
                ? g_pBackBuffer_5fe230->GetSurfaceDesc(&ddsd)  // 0x00420cec-f4 +0x58
                : (HRESULT)0x88760082;
            if (g_DDResult != 0) {                      // 0x00420cfd
                errFmt = kStr_542864;
                goto cleanup_error;
            }
            g_BackBufferSurface_5fe234 = g_pBackBuffer_5fe230; // 0x00420d18 (EDX re-read)
            g_unk_5fe240 = 1;                           // 0x00420d1e
        }
    } else {                                            // 0x00420ed2 windowed
        memset(&ddsd, 0, sizeof(ddsd));                 // 0x00420ed2-d8
        ddsd.dwSize = 0x6c;                             // 0x00420eee
        ddsd.dwFlags = DDSD_CAPS;                       // 0x00420ef2 (0x1)
        ddsd.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE;   // 0x00420efa (0x200)
        g_DDResult = pDDraw->CreateSurface(&ddsd, &pSurf, NULL); // 0x00420f09 +0x18
        if (g_DDResult != 0) {                          // 0x00420f13
            errFmt = kStr_5427d0;
            goto cleanup_error;
        }
        g_DDResult = ((ComQueryInterfaceFn)(*(void ***)pSurf)[0])( // 0x00420f27-38
            pSurf, g_iid_53b7f0, (void **)&g_pPrimarySurface_5fe22c);
        pSurf->Release();                               // 0x00420f3f-46
        SoftwareCursor_OnFrontBufferChanged(g_pPrimarySurface_5fe22c); // 0x00420f49-4f
        g_unk_5fe248 = 0;                               // 0x00420f5a
        if (g_DDResult != 0) {                          // 0x00420f60
            errFmt = kStr_5427d0;
            goto cleanup_error;
        }
        ddsd.dwFlags = DDSD_CAPS | DDSD_HEIGHT | DDSD_WIDTH; // 0x00420f79 (0x7)
        if (g_UseLowResRenderTarget != 0) {             // 0x00420f74-83
            ddsd.dwWidth = (DWORD)width;                // 0x00420f94 ([+0xc])
            ddsd.dwHeight = (DWORD)height;              // 0x00420f98 ([+0x8])
            ddsd.ddsCaps.dwCaps =
                (g_UseSysMemSurfaces_5fe390 != 0) ? 0x840 : 0x40;    // 0x00420f9c-a9
            hr = pDDraw->CreateSurface(&ddsd, &pSurf, NULL);   // 0x00420fb4-c7
            if (hr == 0) {
                hr = ((ComQueryInterfaceFn)(*(void ***)pSurf)[0])( // 0x00420fd0-e1
                    pSurf, g_iid_53b7f0, (void **)&g_pBackBuffer_5fe230);
                pSurf->Release();                       // 0x00420fe5-ec
            }
            g_DDResult = hr;                            // 0x00420ff1
            if (hr != 0) {                              // 0x00420ff7
                errFmt = kStr_542834;
                goto cleanup_error;
            }
            g_unk_5fe240 = (ddsd.ddsCaps.dwCaps >> 14) & 1; // 0x0042100b-1e
            SoftwareCursor_OnBackBufferChanged(g_pBackBuffer_5fe230); // 0x00421023
            ddsd.dwFlags = DDSD_CAPS | DDSD_HEIGHT | DDSD_WIDTH; // 0x0042103a (0x7)
            ddsd.dwWidth = (DWORD)width;                // 0x00421042
            ddsd.dwHeight = (DWORD)height;              // 0x00421046
            ddsd.ddsCaps.dwCaps =
                (g_UseSysMemSurfaces_5fe390 != 0) ? 0x2840 : 0x2040;  // 0x0042104a-57
            hr = pDDraw->CreateSurface(&ddsd, &pSurf, NULL);   // 0x00421062-75
            if (hr == 0) {
                hr = ((ComQueryInterfaceFn)(*(void ***)pSurf)[0])( // 0x0042107e-8f
                    pSurf, g_iid_53b7f0, (void **)&g_BackBufferSurface_5fe234);
                pSurf->Release();                       // 0x00421093-9a
            }
            g_DDResult = hr;                            // 0x0042109f
            if (hr != 0) {                              // 0x004210a5
                errFmt = kStr_542834;
                goto cleanup_error;
            }
        } else {                                        // 0x004210bd back = render
            ddsd.dwHeight = (DWORD)height;              // 0x004210c1 ([+0x8])
            ddsd.dwWidth = (DWORD)width;                // 0x004210c5 ([+0xc])
            ddsd.ddsCaps.dwCaps =
                (g_UseSysMemSurfaces_5fe390 != 0) ? 0x2840 : 0x2040;  // 0x004210d0-dd
            hr = pDDraw->CreateSurface(&ddsd, &pSurf, NULL);   // 0x004210e8-fb
            if (hr == 0) {
                hr = ((ComQueryInterfaceFn)(*(void ***)pSurf)[0])( // 0x00421104-15
                    pSurf, g_iid_53b7f0, (void **)&g_pBackBuffer_5fe230);
                pSurf->Release();                       // 0x00421119-20
            }
            g_DDResult = hr;                            // 0x00421125
            if (g_DDResult != 0) {                      // 0x0042112b
                errFmt = kStr_542834;
                goto cleanup_error;
            }
            SoftwareCursor_OnBackBufferChanged(g_pBackBuffer_5fe230); // 0x0042113f-45
            g_BackBufferSurface_5fe234 = g_pBackBuffer_5fe230; // 0x00421150
        }
        // 0x0042115e common windowed tail (EDX = back buffer)
        memset(&ddsd, 0, sizeof(ddsd));
        ddsd.dwSize = 0x6c;                             // 0x0042116d (EBP=0x6c)
        g_DDResult = (g_pBackBuffer_5fe230 != NULL)
            ? g_pBackBuffer_5fe230->GetSurfaceDesc(&ddsd)  // 0x0042117a-82 +0x58
            : (HRESULT)0x88760082;
        if (g_DDResult != 0) {                          // 0x00421185
            errFmt = kStr_542798;
            goto cleanup_error;
        }
        g_unk_5fe240 = 0;                               // 0x004211a6
        g_DDResult = pDDraw->CreateClipper(0, &g_DDClipper, NULL); // 0x004211a0-b5 +0x10
        if (g_DDResult != 0) {                          // 0x004211bf
            errFmt = kStr_54277c;
            goto cleanup_error;
        }
        g_DDResult = g_DDClipper->SetHWnd(0, hwnd);     // 0x004211d3-e4 clipper +0x20
        if (g_DDResult != 0) {                          // 0x004211ee
            errFmt = kStr_542754;
            goto cleanup_error;
        }
        g_DDResult = g_pPrimarySurface_5fe22c->SetClipper(g_DDClipper); // 0x00421202-11 +0x70
        if (g_DDResult != 0) {                          // 0x0042121b
            errFmt = kStr_542724;
            goto cleanup_error;
        }
        // 0x0042121b JZ 0x00420d28: fall through to the shared GUI-surface block
    }

    // 0x00420d28 GUI offscreen surface (shared; desc keeps leftovers from above,
    // verified the original does the same; caps 0x840 constant at 0x00420d41).
    ddsd.dwHeight = (DWORD)height;                      // 0x00420d33
    ddsd.dwWidth = (DWORD)width;                        // 0x00420d3d
    ddsd.dwFlags = DDSD_CAPS | DDSD_HEIGHT | DDSD_WIDTH;// 0x00420d48 (0x7)
    ddsd.ddsCaps.dwCaps = 0x840;                        // 0x00420d50/59 both write EAX=0x840
    hr = pDDraw->CreateSurface(&ddsd, &pSurf, NULL);    // 0x00420d60-73
    if (hr == 0) {
        hr = ((ComQueryInterfaceFn)(*(void ***)pSurf)[0])( // 0x00420d7c-8d
            pSurf, g_iid_53b7f0, (void **)&g_pSurface_5fe238);
        pSurf->Release();                               // 0x00420d91-98
    }
    g_DDResult = hr;                                    // 0x00420d9d
    if (hr != 0) {                                      // 0x00420da3
        errFmt = kStr_542804;
        goto cleanup_error;
    }

    {   // 0x00420e39 clear twice and show
        RECT rc;
        rc.left = 0;
        rc.top = 0;
        rc.right = width;                               // [ESP+0x98]
        rc.bottom = height;                             // [ESP+0x9c]
        DDBLTFX bltfx;
        memset(&bltfx, 0, sizeof(bltfx));               // original: junk except dwSize
        bltfx.dwSize = 0x64;                            // 0x00420e7a
        bltfx.dwFillColor = 0;                          // (+0x50 field zeroed at 0x00420e85)
        g_pBackBuffer_5fe230->Blt(&rc, NULL, NULL, DDBLT_WAIT | DDBLT_COLORFILL, &bltfx); // 0x00420e59-91 +0x14
        D3DApp_ShowBackBuffer(1);                       // 0x00420e94-99 MOV ECX,1; CALL
        g_pBackBuffer_5fe230->Blt(&rc, NULL, NULL, DDBLT_WAIT | DDBLT_COLORFILL, &bltfx); // 0x00420e9e-bd
    }
    return 1;                                           // 0x00420ec0

cleanup_error:
    // 0x00420db6-e36
    Strat_ReportError(errFmt, DD_ErrorString(g_DDResult));
    SoftwareCursor_OnFrontBufferChanged(NULL);          // 0x00420dbe-c0
    if (g_pPrimarySurface_5fe22c != NULL) {              // 0x00420dc5-d4
        g_pPrimarySurface_5fe22c->Release();
        g_pPrimarySurface_5fe22c = NULL;
    }
    if (g_BackBufferSurface_5fe234 != g_pBackBuffer_5fe230   // 0x00420dda-f0
        && g_BackBufferSurface_5fe234 != NULL) {
        g_BackBufferSurface_5fe234->Release();
    }
    g_BackBufferSurface_5fe234 = NULL;                      // 0x00420df5
    SoftwareCursor_OnBackBufferChanged(NULL);           // 0x00420df3-fb
    if (g_pBackBuffer_5fe230 != NULL) {                  // 0x00420e00-0f
        g_pBackBuffer_5fe230->Release();
        g_pBackBuffer_5fe230 = NULL;
    }
    if (g_DDClipper != NULL) {                          // 0x00420e15-24
        g_DDClipper->Release();
        g_DDClipper = NULL;
    }
    return 0;
}
RE_REPLACE_SIG(0x00420950, D3DApp_CreateFrontAndBackBuffers, "d3dapp.cpp", "81ecf40000");

// ---- I101 P088e chunk (P088e_prep): 0x00421870..0x00421ea0, asm-checked this session ----

// 0x00421870: __cdecl(void), RET 0. [0x005fcb60]=1 (0x00421875), IDirectDraw2
// vtable +0x4c RestoreDisplayMode on [0x005fe224] (0x0042187f-82, this pushed),
// hr -> [0x005fd26c] (0x00421885), Sleep(1000) (0x0042188a-8f via IAT 0x00600570),
// hr != 0: DD_ErrorString + Strat_ReportError(0x00542b40), return 0 WITHOUT
// clearing the mode-switch flag (0x0042189f-b4); ok: flag=0 (0x004218b5), return 1.
#undef D3DApp_RestoreDisplayMode  // M132b: thunk macro ends; rebuilt body (RE_REPLACE_SIG :8727) follows
int __cdecl D3DApp_RestoreDisplayMode(void) {
    IDirectDraw2 *pDDraw = (IDirectDraw2 *)(g_pSfcFactory_5fe224);
    g_InModeSwitch = 1;                             // 0x00421875
    g_DDResult = pDDraw->RestoreDisplayMode();      // 0x0042187f-85, vtable +0x4c
    Sleep(1000);                                    // 0x0042188a-8f
    if (g_DDResult != 0) {                          // 0x00421895-9d
        Strat_ReportError(kStr_542b40, DD_ErrorString(g_DDResult)); // 0x0042189f-b4
        return 0;
    }
    g_InModeSwitch = 0;                             // 0x004218b5
    return 1;                                       // 0x004218bf
}
RE_REPLACE_SIG(0x00421870, D3DApp_RestoreDisplayMode, "d3dapp.cpp", "a124e25f00");

// Desktop mode globals saved by D3DApp_GetDisplayMode (no name in data/globals.h;
// 0x5fe370 is read at 0x004236a2 and 0x00428d32/7f/e51/ee0 as the bit-depth).

// 0x004218d0: __cdecl(void), RET 0. Zeroes a DDSURFACEDESC (old DD layout,
// sizeof = 0x6c, dwSize written 0x004218ea), IDirectDraw2 vtable +0x30
// GetDisplayMode on [0x005fe224] (0x004218e1-f6), hr -> g_DDResult (0x004218fb);
// on hr != 0: DD_ErrorString + Strat_ReportError(0x00542b60), return 0.
// Success (0x0042191e-35): ddsd.dwWidth (+0xc)->0x5fe368, ddsd.dwHeight (+0x8)
// ->0x5fe36c, ddsd.ddpfPixelFormat.dwRGBBitCount (+0x48+0xc=+0x54)->0x5fe370.
int __cdecl D3DApp_GetDisplayMode(void) {
    IDirectDraw2 *pDDraw = (IDirectDraw2 *)(g_pSfcFactory_5fe224);
    DDSURFACEDESC ddsd;
    memset(&ddsd, 0, sizeof(ddsd));                   // 0x004218d4-df (REP STOSD 0x1b dwords)
    ddsd.dwSize = 0x6c;                               // 0x004218ea
    g_DDResult = pDDraw->GetDisplayMode(&ddsd);       // 0x004218f6, vtable +0x30
    if (g_DDResult != 0) {                            // 0x004218f9-00
        Strat_ReportError(kStr_542b60, DD_ErrorString(g_DDResult)); // 0x00421902-1d
        return 0;
    }
    g_DesktopWidth  = ddsd.dwWidth;                   // 0x0042191e-2a
    g_DesktopHeight = ddsd.dwHeight;                  // 0x00421922-2f
    g_DesktopBPP_5fe370    = ddsd.ddpfPixelFormat.dwRGBBitCount; // 0x00421926-35
    return 1;                                         // 0x0042193b
}
RE_REPLACE_SIG(0x004218d0, D3DApp_GetDisplayMode, "d3dapp.cpp", "83ec6c57b9");

// 0x00421950: __cdecl(void), RET 0. Clears front buffer [0x005fe22c] and back
// buffer [0x005fe230] with color-fill blits. ddsd (DDSURFACEDESC, 0x6c) and
// DDBLTFX (100 B, dwSize 0x64) zeroed on stack. Front: NULL -> hr = 0x88760082
// (DDERR_SURFACELOST-style literal, 0x00421977) else GetSurfaceDesc vtable
// +0x58 (0x00421986); hr -> g_DDResult (0x0042198b); error fmt 0x00542c0c.
// SetRect(IAT 0x00600730, rc at [ESP+0x08]): pushes height first (=Y2),
// width second (=X2), 0,0 -> rc = (0,0,width,height); then
// surface->Blt(&rc,NULL,NULL,DDBLT_WAIT|DDBLT_COLORFILL=0x1000400,&bltfx)
// vtable +0x14 (0x00421a06); blt-fail of EITHER buffer jumps to the shared
// block at 0x00421ac8 with fmt 0x00542b8c (prep right: back-blt fail reuses
// that fmt, not 0x00542bb4). Back buffer: same sequence, desc-fault fmt
// 0x00542bb4 (0x00421a56). Success return 1 (0x00421ae8).
int __cdecl D3DApp_ClearBuffers(void) {
    DDSURFACEDESC ddsd;
    DDBLTFX bltfx;
    RECT rc;

    memset(&ddsd, 0, sizeof(ddsd));                   // 0x0042195e-69 (0x1b dwords)
    ddsd.dwSize = 0x6c;                               // 0x0042196d
    g_DDResult = (g_pPrimarySurface_5fe22c != NULL)    // 0x0042196b-6d
        ? g_pPrimarySurface_5fe22c->GetSurfaceDesc(&ddsd) // 0x00421986, vtable +0x58
        : (HRESULT)0x88760082;                        // 0x00421977
    if (g_DDResult != 0) {                            // 0x00421989-90
        Strat_ReportError(kStr_542c0c, DD_ErrorString(g_DDResult)); // 0x00421992-9b1
        return 0;
    }

    memset(&bltfx, 0, sizeof(bltfx));                 // 0x004219b6-cb (0x19 dwords)
    bltfx.dwSize = 0x64;                              // 0x004219db
    SetRect(&rc, 0, 0, (int)ddsd.dwWidth, (int)ddsd.dwHeight); // 0x004219b2-e6 (IAT 0x600730)
    g_DDResult = g_pPrimarySurface_5fe22c->Blt(&rc, NULL, NULL,
        DDBLT_WAIT | DDBLT_COLORFILL, &bltfx);        // 0x00421a06, vtable +0x14
    if (g_DDResult == 0) {                            // 0x00421a09-10
        memset(&ddsd, 0, sizeof(ddsd));               // 0x00421a1c-25
        ddsd.dwSize = 0x6c;                           // 0x00421a29
        g_DDResult = (g_pBackBuffer_5fe230 != NULL)    // 0x00421a27-31
            ? g_pBackBuffer_5fe230->GetSurfaceDesc(&ddsd) // 0x00421a42, vtable +0x58
            : (HRESULT)0x88760082;                    // 0x00421a33
        if (g_DDResult != 0) {                        // 0x00421a45-4c
            Strat_ReportError(kStr_542bb4, DD_ErrorString(g_DDResult)); // 0x00421a4e-6d
            return 0;
        }
        memset(&bltfx, 0, sizeof(bltfx));             // 0x00421a6e-80
        bltfx.dwSize = 0x64;                          // 0x00421a91
        SetRect(&rc, 0, 0, (int)ddsd.dwWidth, (int)ddsd.dwHeight); // 0x00421a82-9c
        g_DDResult = g_pBackBuffer_5fe230->Blt(&rc, NULL, NULL,
            DDBLT_WAIT | DDBLT_COLORFILL, &bltfx);    // 0x00421abc, vtable +0x14
        if (g_DDResult == 0) {                        // 0x00421ac6
            return 1;                                 // 0x00421ae8
        }
    }
    // shared blt-failure block (front OR back): fmt 0x00542b8c (0x00421ac8-e7)
    Strat_ReportError(kStr_542b8c, DD_ErrorString(g_DDResult));
    return 0;
}
RE_REPLACE_SIG(0x00421950, D3DApp_ClearBuffers, "d3dapp.cpp", "81ece00000");

// The caps structs the game passes to GetCaps are DDCAPS_DX5: size 0x16c
// (0x5b dwords zeroed, dwSize written at 0x00421bbc) and dwVidMemTotal at
// +0x3c ([ESP+0x40]/[ESP+0x1ac] reads at 0x00421c02/0a). (MinGW's plain
// DDCAPS here is the DX6/DX7 variant, 380 bytes - do not use it.)
static_assert(sizeof(DDCAPS_DX5) == 0x16c, "DDCAPS_DX5 size vs game");
static_assert(offsetof(DDCAPS_DX5, dwVidMemTotal) == 0x3c, "dwVidMemTotal off vs game");

// 0x00421b00: __fastcall(int bpp ECX), RET 0. bits-per-pixel -> DDBD_*
// bit-depth flag; unknown bpp -> -100. Self-tested (0x00421b00).
int __fastcall D3DApp_BPPToDBD(int bpp) {
    switch (bpp) {
    case 1:  return 0x4000;   // DDBD_1
    case 2:  return 0x2000;   // DDBD_2
    case 4:  return 0x1000;   // DDBD_4
    case 8:  return 0x800;    // DDBD_8
    case 16: return 0x400;    // DDBD_16
    case 24: return 0x200;    // DDBD_24
    case 32: return 0x100;    // DDBD_32
    default: return -100;
    }
}
RE_REPLACE_SIG(0x00421b00, D3DApp_BPPToDBD, "d3dapp.cpp", "8d41ff83f8");

// 0x00421b90: __cdecl(void), RET 0. Two DDCAPS on the frame (both dwSize
// 0x16c, zeroed 0x5b dwords: hal at [ESP+0x4], hel at [ESP+0x170]),
// IDirectDraw2 GetCaps vtable +0x2c (0x00421bd7, driver caps first),
// hr -> g_DDResult; on != 0: fmt 0x00542c5c + return 0. Else return
// hal.dwVidMemTotal (caps+0x3c, [ESP+0x40]) if nonzero else hel.dwVidMemTotal
// ([ESP+0x1ac] = E-0x130 at 0x00421c0a; the hal read is [ESP+0x40] at 0x00421c02).
int __cdecl D3DApp_TotalVideoMemory(void) {
    IDirectDraw2 *pDDraw = (IDirectDraw2 *)(g_pSfcFactory_5fe224);
    DDCAPS_DX5 halCaps, helCaps;
    memset(&halCaps, 0, sizeof(halCaps));              // 0x00421b97-a2
    memset(&helCaps, 0, sizeof(helCaps));              // 0x00421ba4-b5
    halCaps.dwSize = 0x16c;                            // 0x00421bbc (EDX=0x16c)
    helCaps.dwSize = 0x16c;                            // 0x00421bc0
    g_DDResult = pDDraw->GetCaps((LPDDCAPS)&halCaps, (LPDDCAPS)&helCaps); // 0x00421bd7, vtable +0x2c
    if (g_DDResult != 0) {                             // 0x00421bda-e1
        Strat_ReportError(kStr_542c5c, DD_ErrorString(g_DDResult)); // 0x00421be3-01
        return 0;
    }
    DWORD total = halCaps.dwVidMemTotal;               // 0x00421c02
    if (total == 0) total = helCaps.dwVidMemTotal;     // 0x00421c06-0a
    return total;
}
RE_REPLACE_SIG(0x00421b90, D3DApp_TotalVideoMemory, "d3dapp.cpp", "81ecd80200");

// 0x00421dc0: __fastcall(IDirectDraw2 *dd ECX, int width EDX, int height,
// int tryVideoMem), RET 8. Creates an offscreen surface via DD2 CreateSurface
// vtable +0x18 (0x00421e32): caps 0x4040 = DDSCAPS_VIDEOMEMORY|OFFSCREENPLAIN
// when [0x005fe390]==0 && tryVideoMem != 0 && attempt==0 (0x00421e03-1a),
// else 0x840 = DDSCAPS_SYSTEMMEMORY|OFFSCREENPLAIN (EBP, 0x00421e1c); loop
// max 2 attempts, retry only while hr != 0 (INC ESI / CMP ESI,2 / TEST / JNZ
// 0x00421e35-3d). On hr==0: QI(g_iid_53b7f0 -> surf3 at 0x00421e66 slot +0),
// surf1->Release() unconditionally (+0x8, 0x00421e74), and return
// (hr==0) ? surf3 : NULL via NEG/SBB/NOT/AND (0x00421e77-89).
IDirectDrawSurface3 *__fastcall DDrawUtil_CreateOffscreenSurface(
    IDirectDraw2 *dd, int width, int height, int tryVideoMem)
{
    DDSURFACEDESC ddsd;
    memset(&ddsd, 0, sizeof(ddsd));                   // 0x00421dc9-d4
    ddsd.dwSize = 0x6c;                               // 0x00421de4
    ddsd.dwFlags = DDSD_CAPS | DDSD_HEIGHT | DDSD_WIDTH; // 0x00421dec (0x7)
    ddsd.dwWidth = (DWORD)width;                      // 0x00421df4 (dsd+0xc <- EDX)
    ddsd.dwHeight = (DWORD)height;                    // 0x00421df8 (dsd+0x8 <- stack)
    int attempt = 0;                                  // ESI (XOR ESI,ESI 0x00421dfc)
    // review 1126 #40 (asm read THIS session: 00421e22 LEA EDX,[ESP + 0x80] with
    // ESP=E-0x7c = the E+4 height PARAM slot; 00421e2f PUSH EDX; and 00421e4f
    // MOV EAX,[ESP + 0x80] reads that slot back): MSVC reused the dead parameter
    // slots E+4/E+8 for locals surf1/surf3 - the CreateSurface out pointer is a
    // SEPARATE variable, not &ddsd.lpSurface.
    IDirectDrawSurface *surf1 = NULL;                 // E+4 slot
    HRESULT hr = (HRESULT)-1;                         // dead start; set by first call
    do {
        if (g_UseSysMemSurfaces_5fe390 == 0 && tryVideoMem != 0 && attempt == 0)
            ddsd.ddsCaps.dwCaps = DDSCAPS_VIDEOMEMORY | DDSCAPS_OFFSCREENPLAIN; // 0x4040 (0x00421e12)
        else
            ddsd.ddsCaps.dwCaps = DDSCAPS_SYSTEMMEMORY | DDSCAPS_OFFSCREENPLAIN; // 0x840 (0x00421e1c)
        hr = dd->CreateSurface(&ddsd, &surf1, NULL);  // 0x00421e32, out = &E+4 slot
        ++attempt;
    } while (attempt < 2 && hr != 0);                 // 0x00421e35-3d
    if (hr != 0) return NULL;                         // 0x00421e3f-4c
    IDirectDrawSurface3 *surf3 = NULL;                // E+8 slot
    hr = ((ComQueryInterfaceFn)(*(void ***)surf1)[0])( // 0x00421e66
        surf1, g_iid_53b7f0, (void **)&surf3);
    surf1->Release();                                 // 0x00421e74, vtable +0x8
    return (hr == 0) ? surf3 : NULL;                  // 0x00421e77-89 NEG/SBB/NOT/AND
}
RE_REPLACE_SIG(0x00421dc0, DDrawUtil_CreateOffscreenSurface, "d3dapp.cpp", "83ec6c5355");

// DDrawUtil_CopyBitmapToSurface (0x00421fc0) is now rebuilt in this file
// (P088f chunk); forward decl for the call in LoadBitmapSurface below
// (original CALL 0x00421fc0 at 0x00421f1f; RET 0x10 fastcall confirmed at
// 0x00421f2b-31 - no ADD ESP after the CALL).
HRESULT __fastcall DDrawUtil_CopyBitmapToSurface(IDirectDrawSurface3 *surf,
    HBITMAP hbm, int p1, int p2, int p3, int p4);

// 0x00421ea0: __fastcall(IDirectDraw2 *dd ECX, const char *name EDX,
// int tryVideoMem, int cx, int cy), RET 0xc. Audit-confirmed stack order:
// cx = entry+0x08 (EBP), cy = entry+0x0c (EBX), tryVideoMem = entry+0x04
// (param_3, forwarded). LoadImageA(GetModuleHandleA(NULL), name, IMAGE_BITMAP
// (0), cx, cy, LR_CREATEDIBSECTION=0x2000) (0x00421eaf-ec8 via IAT
// 0x0060056c/0x006006fc); on NULL retry LoadImageA(NULL, name, 0, cx, cy,
// LR_LOADFROMFILE|LR_CREATEDIBSECTION=0x2010) (0x00421ed4-ed8); both NULL
// -> return 0. GetObjectA(hbm, 0x18, &bm) (IAT 0x006004cc, 0x00421ef4-fc);
// DDrawUtil_CreateOffscreenSurface(dd, bm.bmWidth, bm.bmHeight, tryVideoMem)
// (0x00421f02-14); on surface: CopyBitmapToSurface(surf, hbm, 0,0,0,0) +
// DeleteObject(hbm) (IAT 0x006004f0); on NULL surface hbm LEAKS in the
// original (0x00421f1b-37) - preserved.
IDirectDrawSurface3 *__fastcall DDrawUtil_LoadBitmapSurface(
    IDirectDraw2 *dd, const char *name, int tryVideoMem, int cx, int cy)
{
    HBITMAP hbm = (HBITMAP)LoadImageA(Strat_GetResourceModule(GetModuleHandleA(NULL)), name,
        IMAGE_BITMAP, cx, cy, LR_CREATEDIBSECTION);   // 0x00421eaf-ec8
    if (hbm == NULL) {                                // 0x00421ed0-d2
        hbm = (HBITMAP)LoadImageA(NULL, name, IMAGE_BITMAP, cx, cy,
            LR_LOADFROMFILE | LR_CREATEDIBSECTION);   // 0x00421ed4-ed8 (0x2010)
        if (hbm == NULL) return NULL;                 // 0x00421ee6-ee
    }
    BITMAP bm;
    GetObjectA(hbm, sizeof(BITMAP), &bm);             // 0x00421ef4-1efc (0x18)
    IDirectDrawSurface3 *surf = DDrawUtil_CreateOffscreenSurface( // 0x00421f02-1f14
        dd, bm.bmWidth, bm.bmHeight, tryVideoMem);
    if (surf != NULL) {                               // 0x00421f1b-1d
        DDrawUtil_CopyBitmapToSurface(surf, hbm, 0, 0, 0, 0); // 0x00421f1f-2b
        DeleteObject(hbm);                            // 0x00421f30-31
    }
    return surf;                                      // 0x00421f37
}
RE_REPLACE_SIG(0x00421ea0, DDrawUtil_LoadBitmapSurface, "d3dapp.cpp", "83ec1c538b");

// 0x00421f50: __fastcall(IDirectDrawSurface3 *surf ECX, const char *name EDX),
// RET 0 (asm-checked IN FULL this session, 0x00421f50-0x00421fb7, 104 B).
// LoadImageA(GetModuleHandleA(NULL), name, 0(IMAGE_BITMAP), 0, 0, 0x2000=
// LR_CREATEDIBSECTION) (0x00421f54-73, IAT 0x0060056c GetModuleHandleA /
// 0x006006fc LoadImageA); on NULL retry LoadImageA(NULL, name, 0, 0, 0,
// 0x2010=LR_LOADFROMFILE|LR_CREATEDIBSECTION) (0x00421f7b-85); both NULL ->
// return 0x80004005=E_FAIL (0x00421f8d). Else CopyBitmapToSurface(surf,hbm,
// 0,0,0,0) (0x00421f97-8bcd), DeleteObject(hbm) (0x00421faa-ab, IAT
// 0x006004f0), return the Copy hr (0x00421fb1). The prep body matched the
// asm exactly.
HRESULT __fastcall DDrawUtil_ReLoadBitmapSurface(IDirectDrawSurface3 *surf,
    const char *name)
{
    HBITMAP hbm = (HBITMAP)LoadImageA(Strat_GetResourceModule(GetModuleHandleA(NULL)), name,
        IMAGE_BITMAP, 0, 0, LR_CREATEDIBSECTION);      // 0x00421f66-73
    if (hbm == NULL) {                                 // 0x00421f77-79
        hbm = (HBITMAP)LoadImageA(NULL, name, IMAGE_BITMAP, 0, 0,
            LR_LOADFROMFILE | LR_CREATEDIBSECTION);    // 0x00421f7b-87 (0x2010)
        if (hbm == NULL) return E_FAIL;                // 0x00421f8d (0x80004005)
    }
    HRESULT hr = DDrawUtil_CopyBitmapToSurface(surf, hbm, 0, 0, 0, 0); // 0x00421f97-a8
    DeleteObject(hbm);                                 // 0x00421faa-ab
    return hr;                                         // 0x00421fb1
}
// first 5 exe bytes (check_hooks needs exactly 5; prep gave 9): 53 55 56 57 68
RE_REPLACE_SIG(0x00421f50, DDrawUtil_ReLoadBitmapSurface, "d3dapp.cpp", "5355565768");

// 0x00421fc0: __fastcall(IDirectDrawSurface3 *surf ECX, HBITMAP hbm EDX,
// 4 stack ints p1..p4, RET 0x10) - asm-checked IN FULL (0x00421fc0-0x004220f5,
// 312 B). p1/p2/p3/p4 are at [ESP+0xb4/0xb8/0xbc/0xc0] with the frame's 4
// pushes. The StretchBlt push order (0x00422082-0x004220b9) gives source
// rect x=p1, y=p2, w=p3, h=p4: the hoisted loads EAX=[+0xc0] ECX=[+0xbc]
// EDX=[+0xb8] are pushed as hSrc/wSrc/ySrc, then MOV EAX,[ESP+0xbc] at
// 0x0042209d runs with ESP 8 lower, so it is p1 (+0xb4), pushed as xSrc.
// p3==0 -> bm.bmWidth (0x00422006-15, slot +0xbc), p4==0 -> bm.bmHeight
// (0x0042201c-2b, slot +0xc0); p1/p2 get no default. (Review 2026-11-09:
// an earlier reading here had x=p4, y=p1, h=p2 and defaulted p2; it did
// not count the two pushes before 0x0042209d.) Both known callers
// (0x00421f2b, 0x00421fa3) pass 0,0,0,0, so both readings agree for them.
// Flow: hbm or surf NULL -> E_FAIL (0x00421fce-d8, tail 0x004220e6-0xf5);
// surf->Restore() vtbl +0x6c (0x00421fde-e1); CreateCompatibleDC(NULL) (IAT
// 0x006004dc) + SelectObject(hdc,hbm) (IAT 0x006004d8), hdc kept at +0x14;
// GetObjectA(hbm,0x18,&bm) (IAT 0x006004cc); GetSurfaceDesc vtbl +0x58 with
// dwSize=0x6c/dwFlags=0x6 (0x00422032-4f): on SUCCESS dest rect = (0,0,
// dwWidth,dwHeight) (0x00422051-61), on FAILURE dest = the slots
// +0x1c/0x20/0x24/0x28, which nothing in this function writes (0x00422063-6b;
// writes are +0x10 hdcSurf, +0x14 hdcImage, +0x18 hr, +0x2c bm, +0x44 ddsd):
// the original blits to a rectangle made of stack residue. The rebuild
// cannot reproduce residue, so the failure path uses the fixed value
// kDestRectOnDescFail (0) for all four: a 0x0 destination, StretchBlt draws
// nothing. GetDC vtbl +0x44 -> &hdcSurf (+0x10), its
// hr stored (+0x18) and returned even when it failed (0x0042207c, 0x004220d5);
// on hr==0 only: StretchBlt(hdcSurf,0,0,w,h, hdcImage,x,y,w,h, 0xcc0020=
// SRCCOPY) then surf->ReleaseDC(hdcSurf) vtbl +0x68 (0x004220bf-c7);
// DeleteDC(hdcImage) always (IAT 0x006004d0, 0x004220ca-d2).
HRESULT __fastcall DDrawUtil_CopyBitmapToSurface(IDirectDrawSurface3 *surf,
    HBITMAP hbm, int p1, int p2, int p3, int p4)
{
    if (hbm == NULL || surf == NULL) return E_FAIL;    // 0x00421fce-d8, 0x004220e9
    surf->Restore();                                   // 0x00421fde-e1, vtbl +0x6c
    HDC hdcImage = CreateCompatibleDC(NULL);           // 0x00421fe4-e9
    SelectObject(hdcImage, hbm);                       // 0x00421fec-f2
    BITMAP bm;
    GetObjectA(hbm, sizeof(BITMAP), &bm);              // 0x00421ff8-00422003 (0x18)
    if (p3 == 0) p3 = bm.bmWidth;                      // 0x00422006-15 (slot +0xbc)
    if (p4 == 0) p4 = bm.bmHeight;                     // 0x0042201c-2b (slot +0xc0)
    DDSURFACEDESC ddsd;                                // +0x44: only the 2 fields
    ddsd.dwSize = 0x6c;                                // 0x0042203a written
    ddsd.dwFlags = DDSD_HEIGHT | DDSD_WIDTH;           // 0x00422042 (0x6)
    // +0x1c..+0x28. The original never writes these slots, so on the failure
    // path (0x00422063-6b) it reads stack residue; we store a fixed value.
    const int kDestRectOnDescFail = 0;
    struct { int x, y, w, h; } dest = { kDestRectOnDescFail, kDestRectOnDescFail,
                                        kDestRectOnDescFail, kDestRectOnDescFail };
    if (surf->GetSurfaceDesc(&ddsd) == 0) {            // 0x00422032-4f, vtbl +0x58
        dest.x = 0;                                    // 0x00422059-5b
        dest.y = 0;                                    // 0x00422059
        dest.w = (int)ddsd.dwWidth;                    // 0x00422055 (dsd+0xc -> EBP)
        dest.h = (int)ddsd.dwHeight;                   // 0x00422051 (dsd+0x8 -> +0x28)
    }
    HDC hdcSurf;                                       // +0x10
    HRESULT hr = surf->GetDC(&hdcSurf);                // 0x0042206f-7a, vtbl +0x44
    if (hr == 0) {                                     // 0x00422080
        StretchBlt(hdcSurf, dest.x, dest.y, dest.w, dest.h,   // 0x00422082-b9 (IAT 0x006004d4)
                   hdcImage, p1, p2, p3, p4, SRCCOPY);        // 0xcc0020
        surf->ReleaseDC(hdcSurf);                      // 0x004220bf-c7, vtbl +0x68
    }
    DeleteDC(hdcImage);                                // 0x004220ca-d2 (IAT 0x006004d0)
    return hr;                                         // 0x004220d5
}
// SUB ESP,0xa0 = 81 ec a0 00 00 00; check_hooks wants exactly 5 sig bytes:
RE_REPLACE_SIG(0x00421fc0, DDrawUtil_CopyBitmapToSurface, "d3dapp.cpp", "81eca00000");

// 0x00422100: __fastcall(IDirectDrawSurface3 *surf ECX, RECT *rect EDX), RET
// 0 - asm-checked IN FULL (0x00422100-0x0042213e, 62 B; the 352-byte function
// that follows at 0x00422140 is NOT part of this chunk). dwSize=0x6c +
// dwFlags=6 (DDSD_HEIGHT|DDSD_WIDTH) at [ESP+0/4] (0x00422108-14), then
// GetSurfaceDesc vtbl +0x58 (0x0042211c-1e). On hr!=0 the RECT is left
// UNTOUCHED and hr returned (0x00422121-23 JNZ 0x0042213a). On success:
// rect->left = rect->top = 0 ([ESI+0]/[ESI+4] <- EAX=0, 0x00422129-2c),
// rect->right = ddsd.dwWidth ([ESI+8], 0x0042212e-32), rect->bottom =
// ddsd.dwHeight ([ESI+0xc], 0x00422125-35), return 0 (XOR EAX 0x00422138).
HRESULT __fastcall DDrawUtil_GetSurfaceRect(IDirectDrawSurface3 *surf, RECT *rect)
{
    DDSURFACEDESC ddsd;                                // [ESP+0] after PUSH ESI
    ddsd.dwSize = 0x6c;                                // 0x00422108
    ddsd.dwFlags = DDSD_HEIGHT | DDSD_WIDTH;           // 0x00422114 (0x6)
    HRESULT hr = surf->GetSurfaceDesc(&ddsd);          // 0x0042211c-1e, vtbl +0x58
    if (hr == 0) {                                     // 0x00422121-23
        rect->left = 0;                                // 0x0042212c [ESI+0]
        rect->top = 0;                                 // 0x00422129 [ESI+4]
        rect->right = (LONG)ddsd.dwWidth;              // 0x0042212e-32 [ESI+8]
        rect->bottom = (LONG)ddsd.dwHeight;            // 0x00422125-35 [ESI+0xc]
        hr = 0;                                        // 0x00422138 (XOR -> S_OK)
    }
    return hr;
}
RE_REPLACE_SIG(0x00422100, DDrawUtil_GetSurfaceRect, "d3dapp.cpp", "83ec6c8b01");

// I102 chunk 1 (M089a/M089b, PREP P089a/P089b).

// 0x00422140: __fastcall(IDirectDrawSurface3 *surf ECX, COLORREF rgb EDX), RET
// 0 (ADD ESP,0x70 only; single caller 0x00422236). asm-checked IN FULL this
// session. Matches the GDI color `rgb` to a raw surface pixel value: unless
// rgb == 0xffffffff, GetDC vtbl +0x44 -> local hdc (+0x10); on hr==0 only
// (0x0042215e-60 TEST/JNZ): GetPixel(hdc,0,0) saved in EBP (0x0042216f),
// SetPixel(hdc,0,0,rgb), ReleaseDC vtbl +0x68 (0x00422189). On rgb==-1 or
// GetDC failure the restore value is MOV EBP,[ESP+0x10] at 0x0042218e with
// ESP at the body base: +0x10 is the hdc slot itself, so the "old pixel" is
// whatever the failed GetDC left in hdc, reinterpreted as a COLORREF (on
// rgb==-1 EBP is never used). Review 2026-11-09 (2.4): the rebuild used to
// leave oldPixel uninitialised; it now copies hdc, and hdc starts as the
// fixed value kHdcBeforeGetDC (NULL) because the original slot is not
// written before the first GetDC and a failing GetDC may leave it unwritten.
// Then Lock vtbl +0x64(NULL, &ddsd(+0x14, dwSize 0x6c at 0x004221a0), 0,
// NULL) retried while hr == 0x8876021c DDERR_WASSTILLDRAWING (0x004221ab-
// 0x004221c8). On hr==0 (0x004221ca-cc): EBX = ((1 << (desc+0x54 & 0x1f))
// - 1) & *desc+0x24 (lpSurface first pixel; ddsd = MinGW classic
// DDSURFACEDESC: lpSurface +0x24, ddpfPixelFormat.dwRGBBitCount +0x48+0xc
// = +0x54 - both match the asm loads [ESP+0x38]/[ESP+0x68]) then Unlock
// vtbl +0x80(lpSurface) (0x004221e6). Finally rgb != -1 (0x004221ec-ef):
// GetDC again, on hr==0 SetPixel(hdc,0,0,old) + ReleaseDC (0x004221f9-
// 0x00422216). Returns EBX: 0xffffffff initial (OR EBX,0xffffffff
// 0x00422149) if Lock never succeeded. GetDC hr at 0x0042215e/0x004221fc
// is TESTed as EAX (hdc is only read via the out-param).
uint32_t __fastcall DDrawUtil_ColorMatch(IDirectDrawSurface3 *surf, COLORREF rgb)
{
    uint32_t result = 0xffffffff;    // 0x00422149 OR EBX,0xffffffff
    // +0x10; never written by the original before the first GetDC, and read
    // back as the restore value when that GetDC fails (0x0042218e).
    const HDC kHdcBeforeGetDC = NULL;
    HDC hdc = kHdcBeforeGetDC;
    COLORREF oldPixel = 0;           // EBP; only read when rgb != -1

    if (rgb != (COLORREF)-1) {       // 0x0042214c CMP EDI,-1
        if (surf->GetDC(&hdc) == DD_OK) {   // 0x0042215b, vtbl +0x44
            oldPixel = GetPixel(hdc, 0, 0); // 0x00422169 (IAT 0x006004ec), EBP 0x0042216f
            SetPixel(hdc, 0, 0, rgb);       // 0x0042217b (IAT 0x006004e8)
            surf->ReleaseDC(hdc);           // 0x00422189, vtbl +0x68
        } else {
            oldPixel = (COLORREF)(uintptr_t)hdc;  // 0x0042218e MOV EBP,[ESP+0x10]
        }
    }

    DDSURFACEDESC ddsd;                    // +0x14
    ddsd.dwSize = 0x6c;                    // 0x004221a0 (written after pushes; = sizeof)
    HRESULT hr = surf->Lock(NULL, &ddsd, 0, NULL);  // 0x004221a8, vtbl +0x64
    while (hr == DDERR_WASSTILLDRAWING) {  // 0x004221ab CMP 0x8876021c, loop 0x004221b2-c8
        hr = surf->Lock(NULL, &ddsd, 0, NULL);
    }

    if (hr == DD_OK) {                     // 0x004221ca-cc
        result = ((1u << (ddsd.ddpfPixelFormat.dwRGBBitCount & 0x1f)) - 1u)
                 & *(uint32_t *)ddsd.lpSurface;   // 0x004221ce-e2
        surf->Unlock(ddsd.lpSurface);             // 0x004221e6, vtbl +0x80
    }

    if (rgb != (COLORREF)-1) {             // 0x004221ec-ef
        if (surf->GetDC(&hdc) == DD_OK) {  // 0x004221f9, vtbl +0x44
            SetPixel(hdc, 0, 0, oldPixel); // 0x00422208 (the old hdc value if
                                           // the first GetDC failed - original quirk)
            surf->ReleaseDC(hdc);          // 0x00422216, vtbl +0x68
        }
    }

    return result;                         // 0x0042221b MOV EAX,EBX
}
RE_REPLACE_SIG(0x00422140, DDrawUtil_ColorMatch, "d3dapp.cpp", "83ec705355");

// 0x00422230: __fastcall(IDirectDrawSurface3 *surf ECX, COLORREF rgb EDX), RET
// 0 (37 B; SUB ESP,8/PUSH ESI local, ADD ESP,8 at the end). asm-checked IN
// FULL this session. CALL 0x00422140 with ECX/EDX untouched (0x00422236); key
// EAX copied to BOTH DDCOLORKEY slots at [ESP+4]/[ESP+8] (0x0042223f-43);
// surf->SetColorKey vtbl +0x74 (0x0042224d) with ddck ptr + 0x8 =
// DDCKEY_SRCBLT; its hr returned unchanged. Callers 0x004e2355/0x004e245c
// (sprite code) push nothing - fastcall pair only. cursor.h:190 keeps the
// RE_FUNC macro (IDirectDrawSurface2 *; identical vtable slots in this
// MinGW header: GetDC /*44*/, SetColorKey /*74*/ for IDS/IDS2/IDS3).
HRESULT __fastcall DDrawUtil_SetColorKey(IDirectDrawSurface3 *surf, COLORREF rgb)
{
    DDCOLORKEY ddck;                       // [ESP+4]
    DWORD key = DDrawUtil_ColorMatch(surf, rgb);   // 0x00422236
    ddck.dwColorSpaceLowValue = key;       // 0x0042223f
    ddck.dwColorSpaceHighValue = key;      // 0x00422243
    return surf->SetColorKey(DDCKEY_SRCBLT, &ddck); // 0x00422249-4d, vtbl +0x74
}
RE_REPLACE_SIG(0x00422230, DDrawUtil_SetColorKey, "d3dapp.cpp", "83ec08568b");

// ---- I102 chunk 1 globals (no name in src/ before this chunk; grepped
// 0x00574980..0x005fe3a0 in src/ first, see session log) ----
typedef PALETTEENTRY PalEntries256[256];
static_assert(sizeof(PalEntries256) == 1024, "PalEntries256 size");
typedef RECT RectList30[30];
static_assert(sizeof(RectList30) == 480, "RectList30 size");
typedef char ErrBuf256[256];
static_assert(sizeof(ErrBuf256) == 256, "ErrBuf256 size");

// 0x005fe354 mode block: use globals.h g_CurrentMode_5fe354 (DisplayMode,
// defined in strat.h: width/height/bpp/refresh) - the asm uses +0x54/+0x58.

#define g_CurrentMode             g_CurrentMode_5fe354   // globals.h + strat.h
// globals.h (pulled in via sky.h): g_unk_5fe364 (fullscreen flag),
// g_5fe378/g_5fe37c (client size), g_IsPalettizedMode, g_pDDPalette_574984,
// g_SystemPalette_5fcb80, g_pUnk5fe220, g_pWorldParam_5fd484,
// g_pD3DContext_5fd488, g_pD3DDevice_5fd48c, g_pRenderContext_5fd490.
// palette slots: reuse existing names -
//   g_pDDPalette_574984 (0x00574984, IDirectDrawPalette*)
//   g_SavedSystemPalette (0x005fc760, PALETTEENTRY*)  = system palette copy
//   g_SystemPalette_5fcb80 (0x005fcb80, PaletteEntryRGBA*) = saved game palette
//   g_PaletteAttached (0x005fd270), g_IsPalettizedMode (0x005fd268),
//   g_IsPrimaryDDraw_5fe228 (0x005fe228), g_pPrimarySurface_5fe22c, g_pSfcFactory_5fe224.

#define D3DApp_InitDirtyRects        RE_FUNC(int (__cdecl *)(void), 0x00428fc0)
#define D3DApp_CopyRectList          RE_FUNC(void (__fastcall *)(int *pDstCount, RECT *dstRects, int srcCount, const RECT *srcRects), 0x00429010)

// 0x00422a50: __fastcall(uint32_t numRects ECX, const RECT *rects EDX, stack
// uint32_t flags), RET 0x4. NOT read from asm this session: SELF-TESTED
// (0x00422a50 passes in tools/test/selftest.ps1, both sides agree).
// numRects > 30: Strat_ReportError(0x00542d54) and return 0; flags & 1: build
// full-screen RECT from the client size globals and copy that ONE rect into
// BOTH the back (0x005fd274/0x005fcf80) and front (0x005fc73c/0x005fd280)
// dirty lists via D3DApp_CopyRectList (0x00429010); else copy the caller list
// into the back list. Returns 1.
int __fastcall D3DApp_AddDirtyRects(uint32_t numRects, const RECT *rects, uint32_t flags)
{
    RECT fullRect;

    if (numRects > 30) {                                  // 0x00422a53
        Strat_ReportError(kStr_542d54);
        return 0;
    }

    if ((flags & 1) != 0) {                               // 0x00422a6d
        fullRect.top = 0;
        fullRect.left = 0;
        fullRect.bottom = g_5fe37c;                    // client height (globals.h)
        fullRect.right = g_5fe378;                     // client width (globals.h)
        D3DApp_CopyRectList(&g_D3DAppBackDirtyCount_5fd274, g_D3DAppBackDirtyRects, 1, &fullRect);
        D3DApp_CopyRectList(&g_D3DAppFrontDirtyCount_5fc73c, g_D3DAppFrontDirtyRects, 1, &fullRect);
        return 1;
    }

    D3DApp_CopyRectList(&g_D3DAppBackDirtyCount_5fd274, g_D3DAppBackDirtyRects, (int)numRects, rects);
    return 1;
}
RE_REPLACE_SIG(0x00422a50, D3DApp_AddDirtyRects, "d3dapp.cpp", "83ec1083f9");

// 0x00422c90: __cdecl(void), RET 0. NOT read from asm this session:
// SELF-TESTED (0x00422c90 passes in tools/test/selftest.ps1): returns the
// static error-string buffer 0x005fd160 that Strat_ReportError-style
// formatting writes (used with 0x00422af0's error paths).
char * __cdecl D3DApp_GetLastErrorString(void)
{
    return g_D3DAppErrorBuf;
}
RE_REPLACE_SIG(0x00422c90, D3DApp_GetLastErrorString, "d3dapp.cpp", "b860d15f00");

// 0x00422af0: __fastcall(int pause ECX), RET 0 (406 B; PUSH ESI/EDI, no stack
// args). asm-checked IN FULL this session. Refcount 0x00574980: nonzero +
// pause!=0 -> ++, return 1 (0x00422b01-0e); pause==0 -> --, nonzero ->
// return 1 (JNZ 0x00422c7e). [0x005fe388]=pause always (0x00422b1d).
// unpause: if g_unk_5fe364 && g_IsPalettizedMode: g_pDDPalette_574984
// SetEntries vtbl +0x18(0,0,0x100, g_SystemPalette_5fcb80) (0x00422b37-4b),
// hr -> g_DDResult, on error DD_ErrorString + Strat_ReportError(0x00542e20)
// return 0; then D3DApp_InitDirtyRects 0x00428fc0 (0x00422b71) and return 1
// (0x00422b76 JZ). pause: needs g_unk_5fe364 (0x00422b7e-85); palettized
// (0x00422b8b): GetEntries vtbl +0x10(0,0,0x100, 0x5fcb80) (0x00422b98-ae),
// error fmt 0x00542dec; then copy 0xec PALETTEENTRY from 0x5fcb80+0x28 ->
// g_SavedSystemPalette+0x28 (REP MOVSD 0x00422be3-bf2, ESI/EDI repurposed)
// and SetEntries(0,0,0x100, 0x5fc760) (0x00422bfb), error fmt 0x00542db8.
// FlipToGDISurface: g_IsPrimaryDDraw_5fe228 && g_pSfcFactory_5fe224 (0x00422c21-31),
// vtbl +0x28 (0x00422c36), error fmt 0x00542d94; then DrawMenuBar /
// RedrawWindow(0,0,RDW_FRAME=0x400) on g_D3DAppHwnd (0x00422c5c-78, IAT
// 0x00600740/0x0060073c). Fall-through return 1 (0x00422c7e).
int __fastcall D3DApp_Pause(int pause)
{
    if (g_D3DAppPauseCount != 0) {               // 0x00422af0-f6
        if (pause != 0) {                        // 0x00422afd-ff
            g_D3DAppPauseCount++;                // 0x00422b01-02
            return 1;
        }
        g_D3DAppPauseCount--;                    // 0x00422b0f-10
        if (g_D3DAppPauseCount != 0) {
            return 1;                            // 0x00422b15 JNZ
        }
    }

    g_D3DAppIsPaused = pause;                    // 0x00422b1d
    if (pause == 0) {                            // 0x00422b23 JNZ
        if (g_unk_5fe364 != 0 && g_IsPalettizedMode != 0) {   // 0x00422b25-35
            g_DDResult = g_pDDPalette_574984->SetEntries(     // 0x00422b37-4b, vtbl +0x18
                0, 0, 0x100, (LPPALETTEENTRY)g_SystemPalette_5fcb80);
            if (g_DDResult != DD_OK) {           // 0x00422b4e-55
                Strat_ReportError(kStr_542e20, DD_ErrorString(g_DDResult)); // 0x00422b57-69
                return 0;
            }
        }
        D3DApp_InitDirtyRects();                 // 0x00422b71
        return 1;                                // 0x00422b76 JZ -> 0x00422c7e
    }

    if (g_unk_5fe364 != 0) {                     // 0x00422b7e-85
        if (g_IsPalettizedMode != 0) {           // 0x00422b8b-92
            g_DDResult = g_pDDPalette_574984->GetEntries(     // 0x00422b98-ae, vtbl +0x10
                0, 0, 0x100, (LPPALETTEENTRY)g_SystemPalette_5fcb80);
            if (g_DDResult != DD_OK) {           // 0x00422bb1-bb8
                Strat_ReportError(kStr_542dec, DD_ErrorString(g_DDResult)); // 0x00422bba-cc
                return 0;
            }
            // 0x00422be3-bf2: MOV ESI,0x5fcba8; MOV EDI,0x5fc788; REP MOVSD, ECX=0xec
            memcpy((char *)g_SavedSystemPalette + 0x28,
                   (const char *)g_SystemPalette_5fcb80 + 0x28, 0xec * sizeof(PALETTEENTRY));
            g_DDResult = g_pDDPalette_574984->SetEntries(     // 0x00422bfb, vtbl +0x18
                0, 0, 0x100, g_SavedSystemPalette);
            if (g_DDResult != DD_OK) {           // 0x00422bfe-c05
                Strat_ReportError(kStr_542db8, DD_ErrorString(g_DDResult)); // 0x00422c07-19
                return 0;
            }
        }
        if (g_IsPrimaryDDraw_5fe228 != 0 && g_pSfcFactory_5fe224 != NULL) {  // 0x00422c21-31
            g_DDResult = ((IDirectDraw2 *)g_pSfcFactory_5fe224)->FlipToGDISurface(); // 0x00422c36, vtbl +0x28
            if (g_DDResult != DD_OK) {           // 0x00422c3b-c40
                Strat_ReportError(kStr_542d94, DD_ErrorString(g_DDResult)); // 0x00422c42-4f
                return 0;
            }
        }
        DrawMenuBar(g_D3DAppHwnd);                          // 0x00422c5c-62 (IAT 0x00600740)
        RedrawWindow(g_D3DAppHwnd, NULL, NULL, RDW_FRAME);  // 0x00422c68-78 (IAT 0x0060073c, 0x400)
    }

    return 1;                                    // 0x00422c7e
}
RE_REPLACE_SIG(0x00422af0, D3DApp_Pause, "d3dapp.cpp", "a180495700");

// 0x00422580: __fastcall(int *pHandled ECX, LRESULT *pResult EDX, HWND hwnd,
// UINT msg, WPARAM wParam, LPARAM lParam), RET 0x10 (0x00422740 c21000 -
// MinGW fastcall: ECX/EDX + stack args popped by callee). asm-checked IN
// FULL this session (0x00422580-0x00422740, 448 B; 0x00422750 ShowBackBuffer
// follows). *pHandled=0 first (0x00422587); !g_D3DAppInitialized(0x005fc734)
// -> return 1. msg (2nd stack arg, [ESP+0x14] after 3 PUSHes) <= WM_ACTIVATE
// (6): WM_ACTIVATE -> [0x005fd270] && g_IsPalettizedMode && g_pPrimarySurface_5fe22c
// -> g_pPrimarySurface_5fe22c->SetPalette(g_pDDPalette_574984) vtbl +0x7c
// (0x004225f8-0x422602); SetCursor(NULL) (IAT 0x006006dc); return 1.
// WM_MOVE (3) -> [0x005fe384]=0,[0x005fe380]=0 (POINT y then x),
// ClientToScreen(hwnd, &0x005fe380) (IAT 0x00600738); return 1 (pResult
// untouched). msg <= WM_ACTIVATEAPP (0x1c): WM_ACTIVATEAPP ->
// g_D3DAppIsActiveApp = wParam (0x005fe38c, 0x0042263a-43); WM_ERASEBKGND
// (0x14): ONLY when g_D3DAppIsPaused==0: *pResult=1,*pHandled=1 (fall into
// 0x0042272c). >0x1c: WM_SETCURSOR (0x20) at 0x004226d1: gated by
// !g_D3DAppInSetCursor(0x00574988) && g_unk_5fe364 && !g_D3DAppIsPaused;
// InSetCursor=1, SetCursor(NULL), InSetCursor=0, ShowCursor(FALSE) (IAT
// 0x00600734), while(<-1) ShowCursor(TRUE), while(>=0) ShowCursor(FALSE),
// *pResult=1,*pHandled=1. WM_GETMINMAXINFO (0x24) at 0x00422685: gated by
// g_unk_5fe364; mmi=lParam: +0x20/+0x18 = [0x005fe354], +0x24/+0x1c =
// [0x005fe358] (ptMaxTrackSize then ptMinTrackSize, 0x00422696-b7),
// *pResult=0,*pHandled=1. WM_MOVING (0x00422658 gate 0x216): g_unk_5fe364 ->
// GetWindowRect(hwnd,(RECT*)lParam) (IAT 0x006006ac) then
// *pResult=1,*pHandled=1. EVERY exit returns EAX=1; pHandled/pResult
// untouched otherwise (0x00422738 tail).
int __attribute__((fastcall)) D3DApp_WindowProcHandler(
    int *pHandled,
    LRESULT *pResult,
    HWND hwnd,
    UINT msg,
    WPARAM wParam,
    LPARAM lParam)
{
    *pHandled = 0;                               // 0x00422587
    if (g_D3DAppInitialized == 0) {              // 0x0042258d-94
        return 1;
    }

    if (msg <= WM_ACTIVATE) {                    // 0x0042259e-0x004225a1
        if (msg == WM_ACTIVATE) {                // 0x004225a3
            if (g_PaletteAttached != 0 && g_IsPalettizedMode != 0
                && g_pPrimarySurface_5fe22c != NULL) {          // 0x004225dd-ef
                g_pPrimarySurface_5fe22c->SetPalette(g_pDDPalette_574984); // 0x00422602, vtbl +0x7c
            }
            SetCursor(NULL);                     // 0x00422607 (IAT 0x006006dc)
            return 1;
        }
        if (msg == WM_MOVE) {                    // 0x004225a5-08
            g_D3DAppClientOrigin.y = 0;          // 0x004225b8 [0x005fe384]
            g_D3DAppClientOrigin.x = 0;          // 0x004225c2 [0x005fe380]
            ClientToScreen(hwnd, &g_D3DAppClientOrigin);       // 0x004225cc
            return 1;
        }
        return 1;                                // 0x004225a8 JNZ
    }

    if (msg <= WM_ACTIVATEAPP) {                 // 0x00422618-1b
        if (msg == WM_ACTIVATEAPP) {             // 0x0042261d
            g_D3DAppIsActiveApp = (int)wParam;   // 0x0042263a-3e
            return 1;
        }
        if (msg == WM_ERASEBKGND) {              // 0x0042261f
            if (g_D3DAppIsPaused == 0) {         // 0x00422628-2f
                *pResult = 1;                    // 0x0042272c [EBX]
                *pHandled = 1;                   // 0x00422732 [EDI]
            }
            return 1;
        }
        return 1;                                // 0x00422622 JNZ
    }

    if (msg == WM_SETCURSOR) {                   // 0x0042264e-51
        if (g_D3DAppInSetCursor == 0 && g_unk_5fe364 != 0
            && g_D3DAppIsPaused == 0) {          // 0x004226d1-0x004226ea
            g_D3DAppInSetCursor = 1;             // 0x004226ee
            SetCursor(NULL);                     // 0x004226f8
            g_D3DAppInSetCursor = 0;             // 0x00422704
            int count = ShowCursor(FALSE);       // 0x0042270e-10
            while (count < -1) {                 // 0x00422712-1e
                count = ShowCursor(TRUE);
            }
            while (count >= 0) {                 // 0x00422720-2a
                count = ShowCursor(FALSE);
            }
            *pResult = 1;                        // 0x0042272c
            *pHandled = 1;                       // 0x00422732
        }
        return 1;
    }

    if (msg == WM_GETMINMAXINFO) {               // 0x00422653-56
        if (g_unk_5fe364 != 0) {                 // 0x00422685-8c
            MINMAXINFO *mmi = (MINMAXINFO *)lParam;
            mmi->ptMaxTrackSize.x = g_CurrentMode.width;    // 0x00422696-9c
            mmi->ptMaxTrackSize.y = g_CurrentMode.height;   // 0x0042269f-a5
            mmi->ptMinTrackSize.x = g_CurrentMode.width;    // 0x004226a8-ae
            mmi->ptMinTrackSize.y = g_CurrentMode.height;   // 0x004226b1-b7
            *pResult = 0;                        // 0x004226ba
            *pHandled = 1;                       // 0x004226c0
        }
        return 1;
    }

    if (msg == WM_MOVING) {                      // 0x00422658-5d
        if (g_unk_5fe364 != 0) {                 // 0x00422663-6a
            GetWindowRect(hwnd, (LPRECT)lParam); // 0x00422670-7a
            *pResult = 1;                        // 0x0042272c
            *pHandled = 1;                       // 0x00422732
        }
        return 1;
    }

    return 1;                                    // 0x00422738
}
RE_REPLACE_SIG(0x00422580, D3DApp_WindowProcHandler, "d3dapp.cpp", "5356578bf9");

int32_t __cdecl D3DApp_InvokeDestroyCallback(void);   // REBUILT (0x004289e0, P091c block) -
                                                     // forward decl replaces the old RE_FUNC macro

// 0x00422ca0: __cdecl(void), RET 0 (184 B; size confirmed by fnctx).
// asm-checked IN FULL this session. This hook REPLACES the 2026-11-08 W11
// RE_WRAP in src/game/sprite_restore.cpp (Hook_D3DReleaseAll): the sprite-
// restore ForgetAll step now runs first here via the exported shim
// SpriteRestore_ForgetTrackedSurfaces() (W11: the Releases below free every
// tracked surface; the old wrapper forgot the records before calling on).
// Body: SpriteRestore shim; g_D3DAppDeviceReady(0x005fe3a0)=0 (0x00422ca3);
// CALL 0x004289e0 - on EAX==0 return 0 (0x00422cae-b3); then four
// if (p) { p->Release() vtbl +0x8; p = 0 } blocks in asm order:
// g_pD3DDevice_5fd48c (0x00422cb4-c3), g_pRenderContext_5fd490 (0x00422cc9-
// d8); D3DApp_ReleaseSurfaces 0x00421670 (0x00422cde, rebuilt above at :
// 7686); if g_unk_5fe364 != 0 (0x00422ce3): D3DApp_RestoreDisplayMode
// 0x00421870 (0x00422ceb) + D3DApp_SetCooperativeLevel(g_D3DAppHwnd, 0)
// fastcall ECX=hwnd EDX=0 (0x00422cf0-f8); g_pWorldParam_5fd484 (0x00422cfd-
// 0x00422d0c), g_pD3DContext_5fd488 (0x00422d12-21), g_pSfcFactory_5fe224
// (0x00422d27-36), g_pUnk5fe220 (0x00422d3c-4b); return 1 (0x00422d51).
// The globals.h names are used instead of the prep's D3D1/D3D2/Device2/
// Viewport2 aliases - same VAs, canonical names (one name per VA rule).
void SpriteRestore_ForgetTrackedSurfaces(void);   // src/game/sprite_restore.cpp
void TextureRestore_ForgetBackups(void);          // src/game/texture_restore.cpp (PT10)

int __cdecl D3DApp_Destroy(void)
{
    SpriteRestore_ForgetTrackedSurfaces();  // old sprite_restore wrap step (W11)
    TextureRestore_ForgetBackups();         // PT10: same for the texture backups (2nd-mission crash)
    g_D3DAppDeviceReady = 0;                 // 0x00422ca3
    if (D3DApp_InvokeDestroyCallback() == 0) {   // 0x00422ca9-b3
        return 0;
    }
    if (g_pD3DDevice_5fd48c != NULL) {       // 0x00422cb4-b9
        ((IUnknown *)g_pD3DDevice_5fd48c)->Release();   // vtbl +0x8
        g_pD3DDevice_5fd48c = NULL;          // 0x00422cc3
    }
    if (g_pRenderContext_5fd490 != NULL) {   // 0x00422cc9-ce
        ((IUnknown *)g_pRenderContext_5fd490)->Release();
        g_pRenderContext_5fd490 = NULL;      // 0x00422cd8
    }
    D3DApp_ReleaseSurfaces();                // 0x00422cde
    if (g_unk_5fe364 != 0) {                 // 0x00422ce3-e9
        D3DApp_RestoreDisplayMode();         // 0x00422ceb
        D3DApp_SetCooperativeLevel(g_D3DAppHwnd, 0);    // 0x00422cf0-f8
    }
    if (g_pWorldParam_5fd484 != NULL) {      // 0x00422cfd-02
        ((IUnknown *)g_pWorldParam_5fd484)->Release();
        g_pWorldParam_5fd484 = NULL;         // 0x00422d0c
    }
    if (g_pD3DContext_5fd488 != NULL) {      // 0x00422d12-17
        ((IUnknown *)g_pD3DContext_5fd488)->Release();
        g_pD3DContext_5fd488 = NULL;         // 0x00422d21
    }
    if (g_pSfcFactory_5fe224 != NULL) {      // 0x00422d27-2c
        ((IUnknown *)g_pSfcFactory_5fe224)->Release();
        g_pSfcFactory_5fe224 = NULL;         // 0x00422d36
    }
    if (g_pUnk5fe220 != NULL) {              // 0x00422d3c-41
        ((IUnknown *)g_pUnk5fe220)->Release();
        g_pUnk5fe220 = NULL;                 // 0x00422d4b
    }
    return 1;                                // 0x00422d51
}
// old wrap sig was 9 B; check_hooks needs exactly 5 (56=PUSH ESI, 33f6=XOR,
// 8935=MOV [disp32],ESI start):
RE_REPLACE_SIG(0x00422ca0, D3DApp_Destroy, "d3dapp.cpp", "5633f68935");

// ================= I102 chunk 2 (P089a): 0x00422260, 0x00422750 =================

// ---- globals first named in this chunk (grep of 0x005fc730..0x005fe3a0 showed
// no other src/ definition except 0x005fe390 = g_UseSysMemSurfaces_5fe390,
// already #defined in this file at :7621) ----
// 0x005fe250 = "selected index" of globals.h g_ModeTable_5fe24c (ModeTable is
// ddraw_display.cpp-only; use a plain int view here).
// 0x005fe254: 16 x DisplayMode entries (globals.h comment at :1445; the block
// runs to 0x005fe354 = g_CurrentMode_5fe354 exactly).
typedef DisplayMode ModeList16[16];
static_assert(sizeof(ModeList16) == 0x100, "mode list size");
// 0x005fe390 already named g_UseSysMemSurfaces_5fe390 (:7621) - P089a called it
// AllowHW; the writes below say nonzero forces the sysmem caps path (0x840,
// d3dapp.cpp:8480), so the repo name is kept.

// Request struct passed in ECX to 0x00422260 (field meanings from the loads/
// stores in the asm below: +0x14 read at 0x0042229e, +0x10 at 0x00422350).
struct D3DAppCreateParams {
    int mode_type;      // +0x00
    int width;          // +0x04
    int height;         // +0x08
    int bpp;            // +0x0c
    int use_saved_mode; // +0x10
    int allow_hw;       // +0x14
};
static_assert(offsetof(D3DAppCreateParams, mode_type) == 0x00, "offset mismatch");
static_assert(offsetof(D3DAppCreateParams, width) == 0x04, "offset mismatch");
static_assert(offsetof(D3DAppCreateParams, height) == 0x08, "offset mismatch");
static_assert(offsetof(D3DAppCreateParams, bpp) == 0x0c, "offset mismatch");
static_assert(offsetof(D3DAppCreateParams, use_saved_mode) == 0x10, "offset mismatch");
static_assert(offsetof(D3DAppCreateParams, allow_hw) == 0x14, "offset mismatch");

// Still-original callees of 0x00422260 (conventions read from THIS function's
// asm: TEST EAX right after the CALL means the callee RETs its stack args).
// 0x00428970: cdecl, RET 0 (0x0042226b).
#define D3DApp_ResetGlobals            RE_FUNC(void (__cdecl *)(void), 0x00428970)
// 0x004234c0 / 0x00423530: REBUILT below (I102 chunk 3, M089b). Canonical
// names per renderer_map.md:76-77 and the V089 review (RE_NOTES:18388: the
// reply's "D3DApp_CreateD3D" must NOT be introduced): D3DApp_QueryDirect3D-
// Interfaces (cdecl, RET 0, call site 0x004222ff) and D3DApp_EnumDrivers
// (cdecl, RET 0, call site 0x0042230c). Direct C++ calls:
int __cdecl D3DApp_QueryDirect3DInterfaces(void);
int __cdecl D3DApp_EnumDrivers(void);
// 0x00428ce0: fastcall (ECX=&driverIdx, EDX=&modeIdx, then width, height, bpp
// pushed; RET 0x12384 at 0x00422384, no ADD ESP at 0x00422389).
#define D3DApp_VerifyDriverAndMode     RE_FUNC(int (__fastcall *)(int *pDriverIdx, int *pModeIdx, int width, int height, int bpp), 0x00428ce0)
// 0x00429400: fastcall (ECX=hwnd), RET 0 (0x00422393; next instr 0x00422398).
#define D3DApp_UpdateWindowDimensions  RE_FUNC(void (__fastcall *)(HWND hwnd), 0x00429400)
// 0x004237f0: REBUILT below as D3DApp_CreateD3DDevice (renderer_map.md:79;
// fastcall ECX=driverIdx, RET 0, call site 0x0042247c, TEST at 0x00422481).
int __fastcall D3DApp_CreateD3DDevice(int driverIdx);
// 0x00428b60: fastcall (ECX=driverIdx), RET 0 (0x00422489, TEST at 0x0042248e).
int32_t __attribute__((fastcall)) D3DApp_FilterDisplayModes(int32_t driverIdx);  // REBUILT
                                                     // (0x00428b60, P091c block) - old RE_FUNC macro
// 0x00428a10: fastcall (ECX=width, EDX=height), RET 0 (0x00422496, TEST at
// 0x0042249b).
int32_t __attribute__((fastcall)) D3DApp_InvokeInitCallback(int32_t width, int32_t height); // REBUILT
                                                     // (0x00428a10). It reads no args itself, but
                                                     // ECX/EDX pass through untouched to the init
                                                     // callback 0x004252d0 -> 0x00425360 viewport size.
// 0x00423b40: REBUILT below as D3DApp_SetRenderState (canonical name
// renderer_map.md:80; cdecl, plain RET at 0x00423f47, call site 0x0042249f).
int __cdecl D3DApp_SetRenderState(void);
// 0x00420730 is REBUILT (ddraw_display.cpp:97, __fastcall(width, height, bpp) -
// MinGW C++ fastcall = ECX/EDX + pushed 3rd + RET 4, same as the original):
// route through the installed hook with a matching macro.
#define DD_FindDisplayMode             RE_FUNC(int (__fastcall *)(int width, int height, int bpp), 0x00420730)

// 0x00422260: __fastcall(D3DAppCreateParams *params ECX, HWND hwnd EDX, then
// initCb, initCtx, destroyCb, destroyCtx, void **ppInfoOut pushed; RET 0x14
// (0x00422553/0x00422571). Whole body checked IN FULL against
// decomp/strat_all.asm 0x00422260..0x00422571 this session (frame: SUB ESP,8
// + PUSH EBX/EBP/ESI/EDI; ESI=params, EBX=hwnd, EBP=0, ECX=1 from 0x00422272;
// driverIdx/modeIdx locals at ESP+0x14/0x10 after ResetGlobals).
// mode_type gates (0x00422270-9e): ==1 -> params+0x14=1; ==2||==3 ->
// params+0x14=0 and bpp=0x10; +0x14!=0 -> g_UseSysMemSurfaces_5fe390 =
// g_D3DAppAllowSW_5fe394 = 1 else both 0 (0x0042229e-bd); mode_type 0/1 ->
// AllowSW=1 (0x004222bd-c7); ForceHW = SETZ(mode_type==1) (0x004222cd-d6).
// Gate chain 0x004222db-13: GetDisplayMode && FindDisplayMode(w,h,bpp) &&
// CreateD3D && EnumDevices, any zero -> fail 0x004224ac.
// 0x00422319-4a: destroyCb->[0x005fd260], destroyCtx->[0x005fd264], initCb->
// [0x005fc730], initCtx->[0x005fd460], *ppInfoOut=0x005fd480 (=&g_D3DAppHwnd),
// then g_D3DAppHwnd=hwnd(EBX). driverIdx local = -25 (0x00422353);
// modeIdx = use_saved_mode ? g_D3DAppCurModeIndex : -25 (0x00422358-6c).
// VerifyDriverAndMode(&driverIdx, &modeIdx, params w,h,bpp) 0x00422370-8b,
// UpdateWindowDimensions(hwnd) 0x00422391-93. modeIdx==-24 (0x0042239c) ->
// windowed: width/height = g_5fe378/7c (0x004223a1-a7), SetCooperativeLevel
// (hwnd,0) 0x004223b1, CreateFrontAndBackBuffers(hwnd,w,h,-100,0) 0x004223be-
// c6 (original pushes EBP=0,-100,EDI=h; stack arg 3 = the FS flag per F5/A981x).
// Else (0x004223d8): SavedWinWidth/Height = g_5fe378/7c, w/h =
// g_D3DAppModeTable[modeIdx] +0/+4 (SHL 4), store back to g_5fe378/7c,
// SetCooperativeLevel(hwnd,1) 0x00422412, DD_SetDisplayMode(w,h,table[+8])
// 0x0042242e-38, g_D3DAppCurModeIndex=modeIdx 0x00422440, CreateFrontAndBack
// (hwnd,w,h,table[+8],1) 0x0042243e-5b (PUSH 1,bpp,h).
// Tail chain 0x0042245d-: CreateAndAttachPalette && CreateZBuffer(w,h,drv) &&
// CreateDeviceAndViewport(drv) && FilterDisplayModes(drv) && InvokeInit
// Callback(w,h) && SetDefaultRenderStates -> 0x00422556: InitDirtyRects,
// Initialized=1, DeviceReady=1, return 1. Fail 0x004224ac-: InvokeDestroy
// Callback (return value NOT tested - falls straight through), then the same
// teardown as D3DApp_Destroy (:9040) but with EBX=hwnd for SetCooperativeLevel
// (0x004224ef) and no sprite shim / no DeviceReady=0: Device2 0x005fd48c,
// Viewport2 0x005fd490, ReleaseSurfaces, if g_unk_5fe364 RestoreDisplayMode +
// SetCooperativeLevel(hwnd,0), 0x005fd484, 0x005fd488, 0x005fe224, 0x005fe220
// (each: vtable +0x8 Release, store 0), return 0.
int __fastcall D3DApp_CreateWindowAndDevice(
    D3DAppCreateParams *params,
    HWND hwnd,
    void *initCb,
    void *initCtx,
    void *destroyCb,
    void *destroyCtx,
    void **ppInfoOut)
{
    D3DApp_ResetGlobals();                         // 0x0042226b

    int modeType = params->mode_type;              // 0x00422270
    if (modeType == 1) {
        params->allow_hw = 1;                      // 0x0042227b
    }
    if (modeType == 2 || modeType == 3) {
        params->allow_hw = 0;                      // 0x0042228a
    }
    if (modeType == 2 || modeType == 3) {
        params->bpp = 16;                          // 0x00422297
    }

    if (params->allow_hw != 0) {                   // 0x0042229e
        g_UseSysMemSurfaces_5fe390 = 1;            // 0x004222a3
        g_D3DAppAllowSW_5fe394 = 1;                       // 0x004222a9
    } else {
        g_UseSysMemSurfaces_5fe390 = 0;            // 0x004222b1
        g_D3DAppAllowSW_5fe394 = 0;                       // 0x004222b7
    }

    modeType = params->mode_type;                  // 0x004222bd
    if (modeType == 0 || modeType == 1) {
        g_D3DAppAllowSW_5fe394 = 1;                       // 0x004222c7
    }

    g_D3DAppForceHW = (params->mode_type == 1) ? 1 : 0;   // 0x004222cd-d6 SETZ

    if (D3DApp_GetDisplayMode() != 0 &&                       // 0x004222db
        DD_FindDisplayMode(params->width, params->height, params->bpp) != 0 &&  // 0x004222e8
        D3DApp_QueryDirect3DInterfaces() != 0 &&              // 0x004222ff
        D3DApp_EnumDrivers() != 0)                            // 0x0042230c
    {
        g_D3DAppDestroyCallback = destroyCb;       // 0x00422325
        g_D3DAppDestroyContext = destroyCtx;       // 0x0042232f
        g_D3DAppInitCallback = initCb;             // 0x00422338
        g_D3DAppInitContext = initCtx;             // 0x0042233e
        *ppInfoOut = &g_D3DAppHwnd;                // 0x00422344
        g_D3DAppHwnd = hwnd;                       // 0x0042234a

        int driverIdx = -25;                       // 0x00422353
        int modeIdx = (params->use_saved_mode != 0) ? g_D3DAppCurModeIndex : -25; // 0x00422358-6c

        if (D3DApp_VerifyDriverAndMode(&driverIdx, &modeIdx,
                params->width, params->height, params->bpp) != 0)  // 0x00422370-84
        {
            D3DApp_UpdateWindowDimensions(hwnd);   // 0x00422391

            int width, height;
            if (modeIdx == -24) {                  // 0x00422398-9f
                width = g_5fe378;                  // 0x004223a1
                height = g_5fe37c;                 // 0x004223a7
                if (D3DApp_SetCooperativeLevel(hwnd, 0) == 0) {   // 0x004223b1
                    goto fail;
                }
                if (D3DApp_CreateFrontAndBackBuffers(hwnd, width, height, -100, 0) == 0) {  // 0x004223be-c6: PUSH EBP(0),-100,h
                    goto fail;
                }
            } else {
                g_D3DAppSavedWinWidth = g_5fe378;  // 0x004223e7
                g_D3DAppSavedWinHeight = g_5fe37c; // 0x004223ed
                width = g_D3DAppModeTable[modeIdx].width;    // 0x004223f3
                height = g_D3DAppModeTable[modeIdx].height;  // 0x004223f9
                g_5fe378 = width;                  // 0x00422406
                g_5fe37c = height;                 // 0x0042240c

                if (D3DApp_SetCooperativeLevel(hwnd, 1) == 0) {   // 0x00422412
                    goto fail;
                }
                if (DD_SetDisplayMode(width, height, g_D3DAppModeTable[modeIdx].bpp) == 0) {  // 0x0042241f-31
                    goto fail;
                }
                g_D3DAppCurModeIndex = modeIdx;    // 0x0042243e-40
                if (D3DApp_CreateFrontAndBackBuffers(hwnd, width, height,
                        g_D3DAppModeTable[modeIdx].bpp, 1) == 0) {  // 0x0042243e-54: PUSH 1,bpp,h
                    goto fail;
                }
            }

            if (D3DApp_CreateAndAttachPalette() != 0 &&                 // 0x0042245d
                D3DApp_CreateZBuffer(width, height, driverIdx) != 0 &&  // 0x00422466
                D3DApp_CreateD3DDevice(driverIdx) != 0 &&               // 0x00422478
                D3DApp_FilterDisplayModes(driverIdx) != 0 &&            // 0x00422485
                D3DApp_InvokeInitCallback(width, height) != 0 &&  // 0x00422492-94: EDX=EDI
                                                     // (height), ECX=ESI (width), passed through
                D3DApp_SetRenderState() != 0)                           // 0x0042249f
            {
                D3DApp_InitDirtyRects();           // 0x00422556
                g_D3DAppInitialized = 1;           // 0x00422563
                g_D3DAppDeviceReady = 1;           // 0x00422568
                return 1;
            }
        }
    }

fail:                                                // 0x004224ac
    D3DApp_InvokeDestroyCallback();                  // 0x004224ac (result unused)
    if (g_pD3DDevice_5fd48c != NULL) {               // 0x004224b1
        ((IUnknown *)g_pD3DDevice_5fd48c)->Release();
        g_pD3DDevice_5fd48c = NULL;
    }
    if (g_pRenderContext_5fd490 != NULL) {           // 0x004224c6
        ((IUnknown *)g_pRenderContext_5fd490)->Release();
        g_pRenderContext_5fd490 = NULL;
    }
    D3DApp_ReleaseSurfaces();                        // 0x004224db
    if (g_unk_5fe364 != 0) {                         // 0x004224e0
        D3DApp_RestoreDisplayMode();                 // 0x004224e8
        D3DApp_SetCooperativeLevel(hwnd, 0);         // 0x004224ed-f1 (ECX=EBX hwnd)
    }
    if (g_pWorldParam_5fd484 != NULL) {              // 0x004224f6
        ((IUnknown *)g_pWorldParam_5fd484)->Release();
        g_pWorldParam_5fd484 = NULL;
    }
    if (g_pD3DContext_5fd488 != NULL) {              // 0x0042250b
        ((IUnknown *)g_pD3DContext_5fd488)->Release();
        g_pD3DContext_5fd488 = NULL;                 // 0x0042251a
    }
    if (g_pSfcFactory_5fe224 != NULL) {              // 0x00422520
        ((IUnknown *)g_pSfcFactory_5fe224)->Release();
        g_pSfcFactory_5fe224 = NULL;                 // 0x0042252f
    }
    if (g_pUnk5fe220 != NULL) {                      // 0x00422535
        ((IUnknown *)g_pUnk5fe220)->Release();
        g_pUnk5fe220 = NULL;                         // 0x00422544
    }
    return 0;                                        // 0x0042254a
}
RE_REPLACE_SIG(0x00422260, D3DApp_CreateWindowAndDevice, "d3dapp.cpp", "83ec085355");

// 0x00429060: fastcall (int *pOutCount ECX, RECT *outRects EDX, count1,
// rects1, count2, rects2 pushed; RET 0x10 - 4 pushes, TEST-less return at
// 0x004293ef; mallocs 0x3c0 scratch + 0xf0 flags, frees both). Body read this
// session (merge/overlap pass at 0x004291cd..0x004293cc).
#define D3DApp_MergeRectLists RE_FUNC(void (__fastcall *)(int *pOutCount, RECT *outRects, int count1, const RECT *rects1, int count2, const RECT *rects2), 0x00429060)
// 0x00500b00: cdecl, RET 0 (0x0042288e CALL, next instr 0x00422893).
#define AdvanceBackbufferPageIndex RE_FUNC(void (__cdecl *)(void), 0x00500b00)

// Error strings (00542cb4/00542ce4/00542d10, pushed at 0x00422a31/0x00422818/
// 0x00422761).

// 0x00422750: __fastcall(uint32_t flags ECX), RET 0 (1264 B span
// 0x00422750..0x00422a4f; whole body checked IN FULL this session against
// decomp/strat_all.asm; frame SUB ESP,0x3c8 + PUSH ESI/EDI). This hook
// REPLACES the 2026-11 texture_restore.cpp wrap of Hook_Present2 (11 B
// prologue): the texture-restore before/after-present bookkeeping now runs via
// the exported shims TextureRestore_PresentBegin/End (texture_restore.cpp),
// same as Hook_Present keeps it for 0x00425530.
// Layout: count locals at frame+8/+0xc, then two back-to-back RECT[30] arrays
// frame+0x10 (blt dst) and frame+0x1f0 (blt src) (Blt LEAs at
// 0x0042298d/0x004229a3; SetRect LEAs at 0x004228bb/0x004228ed).
// CORRECTION F5/A981z27 (asm re-read this session): the merge branch passes
// r.src WITHOUT any skew. With X = ESP at 0x00422912 (after the 4 pushes at
// 0x00422906-11), EDX = [ESP+0x200] = X+0x200; 0x00429060 is fastcall
// (ECX = count ptr [ESP+0x18] @0x00422919, 4 stack args, RET 0x10 at
// 0x004293ef), so ESP at 0x00422922 = X+0x10 and [ESP+0x1f0] = X+0x200 -
// the SAME slot the CopyRectList at 0x00422937 reads as src. The earlier
// "src-12 at this site only" was an ESP miscount (the RET unwind was not
// counted). Both this 0x00422750 site and 0x00425530 (0x00425723) pass the
// src array base itself; frame here = X+0x10 (frame+8 = X+0x18 = count,
// frame+0xc = X+0x1c, frame+0x10 = X+0x20 = dst, frame+0x1f0 = X+0x200 = src).
// Windowed flags&1 (0x004228a1 TEST CL,1): numDst=1, src[0]=(0,0,w,h),
// dst[0]=(ox,oy,w+ox,h+oy) with ox/oy = g_D3DAppClientOrigin +0/+4
// (0x005fe380/0x005fe384). Blt loop bound = [frame+8] (0x0042297a),
// vtable +0x14 Blt(dst, back 0x005fe230, src, DDBLT_WAIT 0x1000000, NULL),
// DDERR_SURFACELOST -> Restore front/back/gui +0x6c (+0x34 if != back),
// hr!=0 -> Strat_ReportError(0x00542cb4, DD_ErrorString) return 0.
// Fullscreen (0x00422779 gate g_unk_5fe364): flip loop 0x00422791, EDI=16
// retries: Front 0x005fe22c->Flip(back, g_IsSoftwareRenderer_5fdc74 != 0 ? 0
// : DDFLIP_WAIT) vtbl +0x2c; hr -> g_DDResult 0x005fd26c; LOST -> restores;
// OK -> break; else Sleep(1) via IAT [0x00600570]; re-test hr, DEC/JG retry;
// finally hr!=0 -> report 0x00542ce4 + error string, return 0. Success at
// 0x00422830: CopyRectList #1 (&numDst, dst[30], FrontCount 0x005fc73c,
// FrontRects 0x005fd280); #2 (&0x005fc73c, 0x005fd280, [0x005fd274],
// 0x005fcf80) - arg1 reloaded to the ADDRESS at 0x00422859 (typo trap:
// 0x00422848 loads the VALUE only to push it); #3 (&0x005fd274, 0x005fcf80,
// numDst, dst local); g_unk_5fe248 = !g_unk_5fe248 (XOR/SETZ 0x00422881-88);
// AdvanceBackbufferPageIndex; return 1. Windowed exit at 0x00422a16: same
// CopyRectList #2 form (front <- back), return 1.
struct ShowBBRects {
    RECT dst[30];   // frame+0x10
    RECT src[30];   // frame+0x1f0 (directly after dst in the original frame)
};
static_assert(offsetof(ShowBBRects, src) == 0x1e0, "rect arrays contiguous");

void TextureRestore_PresentBegin(const char *fn, unsigned flags); // texture_restore.cpp
int  TextureRestore_PresentEnd(int r, const char *fn);            // texture_restore.cpp

static int ShowBackBufferBody(uint32_t flags)
{
    ShowBBRects r;
    int numDstRects = 0, numSrcRects = 0;   // frame+0x8 / +0xc

    if (g_D3DAppDeviceReady == 0) {                       // 0x00422750-5f
        Strat_ReportError(s_NotReadyErr);
        return 0;
    }

    if (g_unk_5fe364 != 0) {                              // 0x00422779-80
        int retries = 16;                                 // 0x0042278c EDI=0x10
        for (;;) {
            HRESULT hr = g_pPrimarySurface_5fe22c->Flip(   // 0x0042279d-ad vtbl +0x2c
                g_pBackBuffer_5fe230,
                g_IsSoftwareRenderer_5fdc74 != 0 ? 0 : DDFLIP_WAIT);  // 0x00422791-9f
            g_DDResult = hr;                              // 0x004227b7
            if (hr == DDERR_SURFACELOST) {                // 0x004227b2
                g_pPrimarySurface_5fe22c->Restore();       // 0x004227c6
                g_pBackBuffer_5fe230->Restore();           // 0x004227d1
                g_pSurface_5fe238->Restore();           // 0x004227dc
                if (g_BackBufferSurface_5fe234 != g_pBackBuffer_5fe230)  // 0x004227e4-ec
                    g_BackBufferSurface_5fe234->Restore();    // 0x004227f1
            } else if (g_DDResult == DD_OK) {             // 0x004227f6-f8
                break;
            } else {
                Sleep(1);                                 // 0x004227fa (IAT 0x00600570)
            }
            if (g_DDResult == DD_OK)                      // 0x004227fe-805
                break;
            if (--retries <= 0)                           // 0x00422807-80a
                break;
        }
        if (g_DDResult != DD_OK) {                        // 0x0042280c-80e
            Strat_ReportError(s_FlipErr, DD_ErrorString(g_DDResult));  // 0x00422810-22
            return 0;
        }
        D3DApp_CopyRectList(&numDstRects, r.dst, g_D3DAppFrontDirtyCount_5fc73c,
                            g_D3DAppFrontDirtyRects);     // 0x00422830-43
        D3DApp_CopyRectList(&g_D3DAppFrontDirtyCount_5fc73c, g_D3DAppFrontDirtyRects,
                            g_D3DAppBackDirtyCount_5fd274, g_D3DAppBackDirtyRects);  // 0x00422848-5e
        D3DApp_CopyRectList(&g_D3DAppBackDirtyCount_5fd274, g_D3DAppBackDirtyRects,
                            numDstRects, r.dst);          // 0x00422863-77
        g_unk_5fe248 = (g_unk_5fe248 == 0);               // 0x0042287c-88
        AdvanceBackbufferPageIndex();                     // 0x0042288e
        return 1;                                         // 0x00422893
    }

    if ((flags & 1) != 0) {                               // 0x004228a1
        numDstRects = 1;                                  // 0x004228c5
        SetRect(&r.src[0], 0, 0, g_5fe378, g_5fe37c);     // 0x004228b7-cd
        SetRect(&r.dst[0],
                g_D3DAppClientOrigin.x, g_D3DAppClientOrigin.y,
                g_5fe378 + g_D3DAppClientOrigin.x,
                g_5fe37c + g_D3DAppClientOrigin.y);       // 0x004228cf-28f3
    } else {
        // F5/A981z27: 2nd arg = r.src itself (see header comment: the old
        // "- 0xc" skipped the RET 0x10 unwind of 0x00429060; [ESP+0x200]
        // @0x00422912 [ESP+0x200] (slot E-0x1e0) and [ESP+0x1f0] @0x00422922 (slot E-0x1e0 after the
        // RET 0x10 unwind) are the same slot).
        D3DApp_MergeRectLists(&numDstRects, r.src,
                              g_D3DAppFrontDirtyCount_5fc73c, g_D3DAppFrontDirtyRects,
                              g_D3DAppBackDirtyCount_5fd274, g_D3DAppBackDirtyRects);  // 0x004228fa-291d
        D3DApp_CopyRectList(&numSrcRects, r.dst, numDstRects, r.src);          // 0x00422922-37
        if (numSrcRects > 0) {                                                // 0x0042293c-42
            for (int i = 0; i < numSrcRects; i++) {                           // 0x00422954-78
                r.dst[i].top += g_D3DAppClientOrigin.y;
                r.dst[i].left += g_D3DAppClientOrigin.x;
                r.dst[i].bottom += g_D3DAppClientOrigin.y;
                r.dst[i].right += g_D3DAppClientOrigin.x;
            }
        }
    }

    for (int i = 0; i < numDstRects; i++) {               // 0x0042297a-29fe
        g_DDResult = g_pPrimarySurface_5fe22c->Blt(        // 0x004229a9 vtbl +0x14
            &r.dst[i], g_pBackBuffer_5fe230, &r.src[i], DDBLT_WAIT, NULL);
        if (g_DDResult == DDERR_SURFACELOST) {            // 0x004229ac-b6
            g_pPrimarySurface_5fe22c->Restore();           // 0x004229c0
            g_pBackBuffer_5fe230->Restore();               // 0x004229cb
            g_pSurface_5fe238->Restore();               // 0x004229d6
            if (g_BackBufferSurface_5fe234 != g_pBackBuffer_5fe230)  // 0x004229de-e6
                g_BackBufferSurface_5fe234->Restore();        // 0x004229eb
        } else if (g_DDResult != DD_OK) {                 // 0x004229f0-92
            Strat_ReportError(s_BltBackBufferErr, DD_ErrorString(g_DDResult)); // 0x00422a29-3b
            return 0;
        }
    }

    D3DApp_CopyRectList(&g_D3DAppFrontDirtyCount_5fc73c, g_D3DAppFrontDirtyRects,
                        g_D3DAppBackDirtyCount_5fd274, g_D3DAppBackDirtyRects);  // 0x00422a00-16
    return 1;                                             // 0x00422a1b
}

// texture_restore.cpp's old 0x00422750 wrap kept the texture-lost watch around
// the original present; keep the same bookkeeping here (Begin before, End
// around every return).
// The old FUN name macro at :7675 (RE_FUNC call into 0x00422750 from code
// before this point - now resolves through this hook) must not swallow the
// definition below.
#undef D3DApp_ShowBackBuffer

int __fastcall D3DApp_ShowBackBuffer(uint32_t flags)
{
    TextureRestore_PresentBegin("ShowBackBuffer(422750)", flags);
    int r = ShowBackBufferBody(flags);
    return TextureRestore_PresentEnd(r, "ShowBackBuffer(422750)");
}
RE_REPLACE_SIG(0x00422750, D3DApp_ShowBackBuffer, "d3dapp.cpp", "a1a0e35f00");

// ===========================================================================
// I102 chunk 3 (M089b, PREP P089c + P089d): D3D error strings + D3D driver
// enumeration. Struct/global layout of the driver array confirmed against the
// 0x00423590 asm read in full THIS session (decomp/strat_all.asm lines
// 47276..47525 region; RET 0x18 @0x004235b1/0x004236eb).
// ===========================================================================

// D3DAppDeviceDesc (the 0xCC-byte D3DDEVICEDESC block stored at D3DAppDriverInfo
// +0x60; offset-pinning asm notes moved with it): ONE definition in
// src/game/shared_structs.h (H2, session 186).

// NEW TYPE: one entry of the 5-entry D3D driver array at 0x005FD4A8
// (0x004235bc-0x004235d0: EBX = idx*0x150 + 0x5fd4a8; REP STOSD ECX=0x54
// @0x004235d8 zeroes one whole 0x150 entry). Field stores seen: Guid +0x12c
// (LEA EBP,[EBX+0x12c] @0x004235de), bIsHardware +0x13c (@0x00423631/
// 0x00423647), bDoesTextures +0x140 (@0x00423696), bDoesZBuffer +0x144
// (@0x0042369c), bCanDoWindow +0x148 (@0x004236b9), bIsRGB +0x14c
// (@0x00423665). NOTE: the older g_D3DDrivers (:7656, base 0x005fd540 =
// 0x5fd4a8+0x98) describes the SAME array from a shifted base with offsets
// 0x98 smaller; that use stays as it is - this struct starts at the true base.
struct D3DAppDriverInfo {
    char             acName[32];      // +0x00 (CRT_strncpy [EBX+0x00],0x1f @0x00423614)
    char             acAbout[64];     // +0x20 (LEA EDX,[EBX+0x20] @0x004235f6)
    D3DAppDeviceDesc Desc;            // +0x60
    GUID             Guid;            // +0x12C
    int32_t          bIsHardware;     // +0x13C
    uint32_t         bDoesTextures;   // +0x140
    int32_t          bDoesZBuffer;    // +0x144
    int32_t          bCanDoWindow;    // +0x148
    int32_t          bIsRGB;          // +0x14C
};
static_assert(sizeof(D3DAppDriverInfo) == 0x150, "D3DAppDriverInfo size");
static_assert(offsetof(D3DAppDriverInfo, acName) == 0x00, "acName off");
static_assert(offsetof(D3DAppDriverInfo, acAbout) == 0x20, "acAbout off");
static_assert(offsetof(D3DAppDriverInfo, Desc) == 0x60, "Desc off");
static_assert(offsetof(D3DAppDriverInfo, Guid) == 0x12C, "Guid off");
static_assert(offsetof(D3DAppDriverInfo, bIsHardware) == 0x13C, "hw off");
static_assert(offsetof(D3DAppDriverInfo, bDoesTextures) == 0x140, "tex off");
static_assert(offsetof(D3DAppDriverInfo, bDoesZBuffer) == 0x144, "z off");
static_assert(offsetof(D3DAppDriverInfo, bCanDoWindow) == 0x148, "win off");
static_assert(offsetof(D3DAppDriverInfo, bIsRGB) == 0x14C, "rgb off");

// The D3D driver array and its bookkeeping globals (0x00423590 asm this
// session: ADD EBX,0x5fd4a8 @0x004235d0, [0x5fd49c] count @0x004235b4/
// 0x004236d2/0x004236e2, [0x5fd4a4] = g_RGBDriver @0x0042367b).

// 0x00422d60: __fastcall(ECX=hr), RET 0. DirectDraw/Direct3D/D3DRM HRESULT ->
// diagnostic string in .rdata (0x00542e54..0x00544c60). The repo's existing
// DD_ErrorString RE_FUNC macros (strat.h:26 etc.) call this VA and now land on
// the hook below. Self-tested (0x00422d60): all 133 codes + random hr values.
const char * __fastcall D3DApp_ErrorToString(HRESULT hr)
{
    switch ((uint32_t)hr) {
    case 0x00000000u: return kStr_542e70;
    case 0x80004001u: return kStr_544c60;
    case 0x80004005u: return kStr_544c4c;
    case 0x8007000eu: return kStr_544c08;
    case 0x80070057u: return kStr_544bc0;
    case 0x88760005u: return kStr_544b98;
    case 0x8876000au: return kStr_544b5c;
    case 0x88760014u: return kStr_544b1c;
    case 0x88760028u: return kStr_544af4;
    case 0x88760037u: return kStr_544aac;
    case 0x8876005au: return kStr_544a68;
    case 0x8876005fu: return kStr_544a14;
    case 0x88760064u: return kStr_5449d0;
    case 0x8876006eu: return kStr_54499c;
    case 0x88760078u: return kStr_544968;
    case 0x88760082u: return kStr_544920;
    case 0x88760091u: return kStr_5448f4;
    case 0x88760096u: return kStr_5448d0;
    case 0x887600a0u: return kStr_544880;
    case 0x887600aau: return kStr_544864;
    case 0x887600b4u: return kStr_5447f8;
    case 0x887600cdu: return kStr_5447e0;
    case 0x887600d2u: return kStr_544778;
    case 0x887600d4u: return kStr_54471c;
    case 0x887600d7u: return kStr_5446f0;
    case 0x887600dcu: return kStr_544688;
    case 0x887600e1u: return kStr_544618;
    case 0x887600e6u: return kStr_5445e8;
    case 0x887600f0u: return kStr_5445cc;
    case 0x887600fau: return kStr_544574;
    case 0x887600ffu: return kStr_544554;
    case 0x88760104u: return kStr_5444f4;
    case 0x88760118u: return kStr_544484;
    case 0x88760122u: return kStr_544424;
    case 0x88760136u: return kStr_5443c8;
    case 0x8876013cu: return kStr_544284;
    case 0x8876013du: return kStr_5442f0;
    case 0x88760140u: return kStr_544368;
    case 0x8876014au: return kStr_54421c;
    case 0x8876014fu: return kStr_5441a4;
    case 0x88760154u: return kStr_544144;
    case 0x8876015eu: return kStr_5440c4;
    case 0x88760168u: return kStr_544074;
    case 0x8876017cu: return kStr_544c08;
    case 0x8876017eu: return kStr_544040;
    case 0x88760180u: return kStr_544000;
    case 0x88760183u: return kStr_543f9c;
    case 0x88760190u: return kStr_543f6c;
    case 0x8876019au: return kStr_543f20;
    case 0x887601a4u: return kStr_543ec8;
    case 0x887601aeu: return kStr_543e64;
    case 0x887601b8u: return kStr_543e28;
    case 0x887601c2u: return kStr_543d80;
    case 0x887601ccu: return kStr_543d58;
    case 0x887601d6u: return kStr_543d28;
    case 0x887601e0u: return kStr_543cd0;
    case 0x887601eau: return kStr_543ca0;
    case 0x887601feu: return kStr_543c68;
    case 0x88760208u: return kStr_543c20;
    case 0x88760219u: return kStr_543c00;
    case 0x8876021cu: return kStr_543b8c;
    case 0x88760230u: return kStr_543b44;
    case 0x88760231u: return kStr_5437c8;
    case 0x88760232u: return kStr_5439b0;
    case 0x88760233u: return kStr_54365c;
    case 0x88760234u: return kStr_543328;
    case 0x88760235u: return kStr_543638;
    case 0x88760236u: return kStr_5432f0;
    case 0x88760237u: return kStr_543a0c;
    case 0x88760238u: return kStr_543710;
    case 0x88760239u: return kStr_5435d0;
    case 0x8876023au: return kStr_54386c;
    case 0x8876023bu: return kStr_5438dc;
    case 0x8876023cu: return kStr_54351c;
    case 0x8876023du: return kStr_5434e8;
    case 0x8876023eu: return kStr_543ae8;
    case 0x8876023fu: return kStr_543740;
    case 0x88760240u: return kStr_5436c4;
    case 0x88760241u: return kStr_543360;
    case 0x88760242u: return kStr_54354c;
    case 0x88760243u: return kStr_543760;
    case 0x88760244u: return kStr_5434a0;
    case 0x88760245u: return kStr_543958;
    case 0x88760246u: return kStr_54345c;
    case 0x88760247u: return kStr_543a6c;
    case 0x88760248u: return kStr_5433dc;
    case 0x88760249u: return kStr_543ac0;
    case 0x8876024au: return kStr_5436e4;
    case 0x8876024bu: return kStr_5432a0;
    case 0x8876024cu: return kStr_54381c;
    case 0x8876024du: return kStr_5433a4;
    case 0x887602bcu: return kStr_543288;
    case 0x887602bdu: return kStr_543270;
    case 0x887602c6u: return kStr_543250;
    case 0x887602c7u: return kStr_5431fc;
    case 0x887602c8u: return kStr_5431e0;
    case 0x887602c9u: return kStr_5431c0;
    case 0x887602cau: return kStr_543238;
    case 0x887602cbu: return kStr_54321c;
    case 0x887602ccu: return kStr_5431a8;
    case 0x887602cdu: return kStr_543188;
    case 0x887602d0u: return kStr_54316c;
    case 0x887602d1u: return kStr_543118;
    case 0x887602d2u: return kStr_5430f8;
    case 0x887602d3u: return kStr_5430dc;
    case 0x887602d4u: return kStr_5430bc;
    case 0x887602d5u: return kStr_5430a0;
    case 0x887602d7u: return kStr_543138;
    case 0x887602d8u: return kStr_543150;
    case 0x887602dau: return kStr_543080;
    case 0x887602dbu: return kStr_543060;
    case 0x887602dcu: return kStr_543040;
    case 0x887602deu: return kStr_543020;
    case 0x887602e4u: return kStr_543000;
    case 0x887602e5u: return kStr_542fe0;
    case 0x887602e6u: return kStr_542fc0;
    case 0x887602eeu: return kStr_542fa4;
    case 0x8876030du: return kStr_542f90;
    case 0x8876030eu: return kStr_542f7c;
    case 0x8876030fu: return kStr_542f68;
    case 0x88760310u: return kStr_542f54;
    case 0x88760311u: return kStr_542f40;
    case 0x88760312u: return kStr_542f28;
    case 0x88760313u: return kStr_542f0c;
    case 0x88760314u: return kStr_542ef8;
    case 0x88760315u: return kStr_542ee4;
    case 0x88760316u: return kStr_542ed0;
    case 0x88760317u: return kStr_542eb4;
    case 0x88760318u: return kStr_542e98;
    case 0x88760319u: return kStr_542e7c;
    default:          return kStr_542e54;
    }
}
RE_REPLACE_SIG(0x00422d60, D3DApp_ErrorToString, "d3dapp.cpp", "81f9054000");

// 0x00423590: __stdcall, 6 stack args, RET 0x18. Slot map verified against the
// asm this session: a1 GUID* (copy 16B -> +0x12c @0x004235da-0x00423600),
// a2 desc string -> acAbout (@0x004235ff MOV ECX,[ESP+0x1c] with ESP=E-0x14),
// a3 name string -> acName (@0x0042360a MOV EAX,[ESP+0x28] with ESP=E-0x1c),
// a4 = HW caps desc (dcmColorModel @0x00423593 MOV ESI,[ESP+0x1c], ESP=E-0xc),
// a5 = HEL caps desc (@0x0042363b MOV ESI,[ESP+0x24], ESP=E-0x10),
// a6 = context, never read.
HRESULT __stdcall D3DApp_EnumDeviceCallback(GUID *lpGuid, char *lpDeviceDescription,
                                            char *lpDeviceName, D3DAppDeviceDesc *lpHWDesc,
                                            D3DAppDeviceDesc *lpHELDesc, void *lpContext)
{
    (void)lpContext;

    // 0x00423598-0x004235b1: skip hardware drivers when SW-only is set
    // ([0x005fe394] = g_D3DAppAllowSW_5fe394, not a new global)
    if (lpHWDesc->dcmColorModel != 0 && g_D3DAppAllowSW_5fe394 != 0) {
        return 1;
    }

    // 0x004235b4-0x004235d8: EBX = 0x5fd4a8 + g_NumDrivers_5fd49c*0x150, zero the entry
    int idx = g_NumDrivers_5fd49c;
    D3DAppDriverInfo *drv = &g_D3DAppDrivers[idx];
    memset(drv, 0, sizeof(*drv));

    // 0x004235da-0x00423600: drv->Guid = *lpGuid (4 dwords)
    drv->Guid = *lpGuid;

    // 0x004235ff-0x0042361d: two strncpy into the entry header
    CRT_strncpy(drv->acAbout, lpDeviceDescription, 0x3f);
    CRT_strncpy(drv->acName, lpDeviceName, 0x1f);

    // 0x0042361a-0x00423665: HW vs HEL caps (REP MOVSD 0x33 dwords = 0xCC)
    if (lpHWDesc->dcmColorModel != 0) {
        drv->bIsHardware = 1;
        drv->Desc = *lpHWDesc;
    } else {
        drv->bIsHardware = 0;
        drv->Desc = *lpHELDesc;
        // 0x00423653-0x00423665: REP CMPSB 0x10 against the RGB device GUID
        if (memcmp(&drv->Guid, g_p_53b890, 16) == 0) {
            drv->bIsRGB = 1;
        }
    }

    // 0x0042366b-0x0042367b: g_RGBDriver follows the RGB entry (read back at
    // [EBX+0x14c] on both branches, so the HW branch just sees the zeroed 0)
    if (drv->bIsRGB != 0) {
        g_RGBDriver = g_NumDrivers_5fd49c;
    }

    // 0x00423681-0x0042369c: capability flags
    drv->bDoesTextures = drv->Desc.dwTriTextureCaps & 1u;
    drv->bDoesZBuffer = (drv->Desc.dwDeviceZBufferBitDepth != 0) ? 1 : 0;

    // 0x004236a2-0x004236c8: windowed capability = BPPToDBD(bpp) & render depth,
    // forced to 0 unless the primary-DDraw path ran ([0x005fe228] = g_IsPrimaryDDraw_5fe228)
    uint32_t dbd = D3DApp_BPPToDBD(g_DesktopBPP_5fe370);
    drv->bCanDoWindow = ((dbd & drv->Desc.dwDeviceRenderBitDepth) != 0) ? 1 : 0;
    if (g_IsPrimaryDDraw_5fe228 == 0) {
        drv->bCanDoWindow = 0;
    }

    // 0x004236d2-0x004236eb: ++g_NumDrivers_5fd49c; keep enumerating while != 5
    int nextIdx = g_NumDrivers_5fd49c + 1;
    g_NumDrivers_5fd49c = nextIdx;
    return (nextIdx != 5) ? 1 : 0;
}
RE_REPLACE_SIG(0x00423590, D3DApp_EnumDeviceCallback, "d3dapp.cpp", "5355568b74");

// NEW TYPE: one 0x80-byte texture-format block in the EnumTextureFormats
// results: array of 10 at 0x005FDC90 (0x004237f0 asm this session:
// REP MOVSD 0x20 dwords @0x00423b2f, stride SHL 7 @0x00423b26 from base
// 0x5fdc90; single current copy at 0x5fe190 = 0x5fdc90 + 10*0x80).
struct D3DAppTextureFormat {
    uint32_t dwords[32];              // +0x00, 0x80 total
};
static_assert(sizeof(D3DAppTextureFormat) == 0x80, "D3DAppTextureFormat size");

// Globals written by 0x00423530/0x004237f0 (all addresses from the asm read
// this session; the 0x005fe218 slot is the old globals.h g_RenderState15Value).

// 0x004234c0: __cdecl(void), RET 0. Asm read IN FULL this session (112 B):
// QueryInterface (vtbl +0) on the DirectDraw object [0x005fe224] for the IID
// at 0x0053b850 (IDirect3D2) -> [0x005fd484] and 0x0053b840 (IDirect3D) ->
// [0x005fd488]; each hr -> g_DDResult (0x005fd26c), on error
// D3DApp_ErrorToString(ECX=hr) + Strat_ReportError("Creation of IDirect3D2
// failed.\n%s" 0x00544c9c / "...IDirect3D..." 0x00544c78) and return 0;
// success returns 1.
int __cdecl D3DApp_QueryDirect3DInterfaces(void)
{
    typedef HRESULT (__stdcall *QueryInterfaceFn)(void *, const GUID *, void **);

    void *dd = g_pSfcFactory_5fe224;        // 0x004234c0 MOV EAX,[0x005fe224]
    HRESULT hr = ((QueryInterfaceFn)(*(void ***)dd)[0])(dd, g_p_53b850,
                                                       &g_pWorldParam_5fd484);  // 0x004234d0-0x004234d2
    g_DDResult = hr;                        // 0x004234d6
    if (hr != 0) {                          // 0x004234d4/0x004234db
        Strat_ReportError(kStr_544c9c, D3DApp_ErrorToString(hr)); // 0x004234df-0x004234ea
        return 0;                           // 0x004234f2-0x004234f4
    }

    dd = g_pSfcFactory_5fe224;              // 0x004234f5
    hr = ((QueryInterfaceFn)(*(void ***)dd)[0])(dd, g_p_53b840,
                                               &g_pD3DContext_5fd488);        // 0x00423505-0x00423507
    g_DDResult = hr;                        // 0x0042350b
    if (hr != 0) {                          // 0x00423509/0x00423510
        Strat_ReportError(kStr_544c78, D3DApp_ErrorToString(hr)); // 0x00423514-0x0042351f
        return 0;                           // 0x00423527-0x00423529
    }
    return 1;                               // 0x0042352a
}
RE_REPLACE_SIG(0x004234c0, D3DApp_QueryDirect3DInterfaces, "d3dapp.cpp", "a124e25f00");

// 0x00423530: __cdecl(void), RET 0. Asm read IN FULL this session (87 B):
// g_NumDrivers_5fd49c=0, g_RGBDriver=-1, IDirect3D2::EnumDevices (vtbl +0x0c) on
// [0x005fd484] with callback VA 0x00423590 (PUSH imm 0x0042354d - through
// the hook lands on D3DApp_EnumDeviceCallback above) and ctx 0; hr ->
// g_DDResult; on error D3DApp_ErrorToString + Strat_ReportError
// ("Enumeration of drivers failed.\n%s" 0x00544cc0) return 0; success sets
// g_CurrDriver=0 and returns 1.
int __cdecl D3DApp_EnumDrivers(void)
{
    typedef HRESULT (__stdcall *EnumDevicesFn)(void *, void *, void *);

    void *d3d2 = g_pWorldParam_5fd484;      // 0x00423530
    g_NumDrivers_5fd49c = 0;                       // 0x00423535
    g_RGBDriver = -1;                       // 0x0042353f
    HRESULT hr = ((EnumDevicesFn)(*(void ***)d3d2)[3])(d3d2,
                                                       (void *)D3DApp_EnumDeviceCallback, 0); // 0x00423549-0x00423553
    g_DDResult = hr;                        // 0x00423558
    if (hr != 0) {                          // 0x00423556/0x0042355d
        Strat_ReportError(kStr_544cc0, D3DApp_ErrorToString(hr)); // 0x00423561-0x0042356c
        return 0;                           // 0x00423574-0x00423576
    }
    g_CurrDriver = 0;                       // 0x00423577
    return 1;                               // 0x00423581
}
RE_REPLACE_SIG(0x00423530, D3DApp_EnumDrivers, "d3dapp.cpp", "a184d45f00");

#ifdef STRAT_STANDALONE
// 0x004236f0: texture-format callback (128-fix-9b). Passed at 0x00423af1 as
// the callback of the vtbl +0x38 (index 14) object call in D3DApp_CreateD3DDevice;
// the device code invokes it as CALLBACK(desc *, int *pOut) and it RET 8
// (0x004237e6), always returning 1. Entry at g_TextureFormats (0x005fdc90,
// stride 0x80) for index g_NumTextureFormats (0x005fdc88): 0x20 dwords zeroed,
// 0x1b dwords copied from the desc (0x00423706-1a). Then
// caps = dword[desc+0x4c] (0x0042371c): bit 0x20 -> entry+0x6c = 1, entry+0x7c
// = 8 (0x00423723-2a); else bit 8 -> 1 / 4 (0x0042373a-41); else if bit 1 SET
// the format is skipped entirely (JNZ 0x004237de: no *pOut write, no INC);
// else entry+0x6c = entry+0x7c = 0 and the mask run lengths of desc+0x58 /
// +0x5c / +0x60 go to entry+0x70 / +0x78 / +0x74 (0x00423752-7b4). Tail
// 0x004237b7-7d8: *pOut = -1 then *pOut = g_NumTextureFormats (again the same
// value when entry+0x6c != 0 - kept verbatim), then INC g_NumTextureFormats.
// Mask-run helper: 0x00423760-79 pattern (skip leading zero bits with
// SHR/TEST AL,1/JZ, then SHR+INC while bit 1). The original never terminates
// for a zero mask; the device only passes nonzero colour masks.
static uint32_t D3DApp_MaskRunLength(uint32_t uMask)
{
    while ((uMask & 1u) == 0) uMask >>= 1;               // 0x00423765-6b (AL bit0)
    uint32_t nRun = 0;
    while ((uMask & 1u) != 0) { uMask >>= 1; ++nRun; }   // 0x00423771-78
    return nRun;
}

static int32_t __attribute__((stdcall)) D3DApp_TextureFormatCallback_004236f0(const uint32_t *pDesc, int32_t *pOut)
{
    D3DAppTextureFormat *pEntry = &g_TextureFormats[g_NumTextureFormats]; // 0x004236f0-ff (index*0x80 + 0x5fdc90)
    memset(pEntry, 0, sizeof *pEntry);                   // 0x00423706-11 STOSD 0x20
    memcpy(pEntry, pDesc, 0x6c);                         // 0x00423713-1a MOVSD 0x1b
    uint32_t uCaps = pDesc[0x4c / 4];                    // 0x0042371c
    if ((uCaps & 0x20u) != 0) {                          // 0x0042371f TEST AL,0x20
        pEntry->dwords[0x6c / 4] = 1;                    // 0x00423723
        pEntry->dwords[0x7c / 4] = 8;                    // 0x0042372a
    } else if ((uCaps & 8u) != 0) {                      // 0x00423736 TEST AL,8
        pEntry->dwords[0x6c / 4] = 1;                    // 0x0042373a
        pEntry->dwords[0x7c / 4] = 4;                    // 0x00423741
    } else if ((uCaps & 1u) == 0) {                      // 0x0042374a-4c TEST AL,1 / JNZ 0x004237de
        pEntry->dwords[0x6c / 4] = 0;                    // 0x00423752
        pEntry->dwords[0x7c / 4] = 0;                    // 0x00423759
        pEntry->dwords[0x70 / 4] = D3DApp_MaskRunLength(pDesc[0x58 / 4]); // 0x00423760-7ae -> EDI -> +0x70
        pEntry->dwords[0x78 / 4] = D3DApp_MaskRunLength(pDesc[0x5c / 4]); // 0x0042377a-92 -> ESI -> +0x78
        pEntry->dwords[0x74 / 4] = D3DApp_MaskRunLength(pDesc[0x60 / 4]); // 0x00423794-4237ac -> ECX -> +0x74
    } else {
        return 1;                                        // skip: no pOut write, no INC
    }
    *pOut = -1;                                          // 0x004237bb MOV [EAX],0xffffffff (overwritten below, verbatim)
    *pOut = (int32_t)g_NumTextureFormats;                // 0x004237c1-4237c7
    if (pEntry->dwords[0x6c / 4] != 0)                   // 0x004237c9-4237ce
        *pOut = (int32_t)g_NumTextureFormats;            // 0x004237d0-4237d6 (same value; verbatim)
    g_NumTextureFormats = g_NumTextureFormats + 1;       // 0x004237d8 INC [0x005fdc88]
    return 1;                                            // 0x004237de-4237e6 RET 8
}
#endif

// 0x004237f0: __fastcall(int driver in ECX, MOV EBP,ECX @0x00423803), RET 0,
// frame 0x1a0 + 4 pushed regs. Asm read IN FULL this session (845 B,
// 0x004237f0..0x00423b3d). Note: [0x005fd48c]/[0x005fd490] are Device1/
// Device2 (M089b correction, ai_analysis_index:138 - the old briefs had them
// swapped); the repo names g_pD3DDevice_5fd48c / g_pRenderContext_5fd490
// stay, and GetCaps' 0xCC desc blocks sit in this function's frame.
int __fastcall D3DApp_CreateD3DDevice(int driver)
{
    typedef HRESULT (__stdcall *QueryInterfaceFn)(void *, const GUID *, void **);
    typedef ULONG   (__stdcall *ReleaseFn)(void *);
    typedef HRESULT (__stdcall *CreateDeviceFn)(void *, const GUID *, void *, void **);
    typedef HRESULT (__stdcall *EnumComFn)(void *, void *, void *);
    typedef HRESULT (__stdcall *GetCapsFn)(void *, D3DAppDeviceDesc *, D3DAppDeviceDesc *);

    // 0x004237f0-0x00423822: release existing Device1 then Device2, storing 0
    if (g_pD3DDevice_5fd48c != NULL) {
        ((ReleaseFn)(*(void ***)g_pD3DDevice_5fd48c)[2])(g_pD3DDevice_5fd48c); // vtbl +0x8
        g_pD3DDevice_5fd48c = NULL;         // 0x0042380d
    }
    if (g_pRenderContext_5fd490 != NULL) {
        ((ReleaseFn)(*(void ***)g_pRenderContext_5fd490)[2])(g_pRenderContext_5fd490);
        g_pRenderContext_5fd490 = NULL;     // 0x00423822
    }

    // 0x00423828-0x00423855: g_CurrDriver = driver; g_ThisDriver =
    // g_D3DAppDrivers[driver] (REP MOVSD 0x54, src 0x5fd4a8+driver*0x150)
    g_CurrDriver = driver;                  // 0x00423839
    g_ThisDriver = g_D3DAppDrivers[driver]; // 0x00423834/0x0042384f/0x00423855

    // 0x0042383f-0x0042386a: QI the render-target surface [0x005fe234]
    // (vtable +0, IID at 0x0053b7e0) -> lpSurf; hr -> g_DDResult
    void *lpSurf = NULL;
    void *rtSurf = g_BackBufferSurface_5fe234;
    HRESULT hr = ((QueryInterfaceFn)(*(void ***)rtSurf)[0])(rtSurf, g_p_53b7e0,
                                                           &lpSurf);
    g_DDResult = hr;                        // 0x00423863
    if (hr != 0) {                          // 0x00423868/0x0042386a (JZ -> 0x00423a45)
        Strat_ReportError(kStr_544d30, D3DApp_ErrorToString(hr)); // 0x00423872-0x0042387d
        goto cleanup_fail;                  // falls through to 0x00423885
    }

    // 0x00423a45-0x00423a9c: IDirect3D2::CreateDevice (vtbl +0x20) with the
    // driver's GUID (entry +0x12c, LEA [EBX+0x5fd5d4] @0x00423a56), lpSurf,
    // out Device2 -> [0x005fd490]; then Release lpSurf and RE-READ hr from
    // g_DDResult (0x00423a74); then QI Device2 (IID 0x0053b8a0) -> Device1
    {
        void *d3d2 = g_pWorldParam_5fd484;
        hr = ((CreateDeviceFn)(*(void ***)d3d2)[8])(d3d2, &g_D3DAppDrivers[driver].Guid,
                                                    lpSurf, (void **)&g_pRenderContext_5fd490);
        g_DDResult = hr;                    // 0x00423a61
        if (lpSurf != NULL) {               // 0x00423a66-0x00423a79
            ((ReleaseFn)(*(void ***)lpSurf)[2])(lpSurf);
            hr = g_DDResult;                // 0x00423a74
            lpSurf = NULL;                  // 0x00423a79
        }
        if (hr != 0) {                      // 0x00423a7d
            Strat_ReportError(kStr_544d10, D3DApp_ErrorToString(hr)); // 0x00423aa0-0x00423aab
            goto cleanup_fail;              // 0x00423ab3 JMP 0x00423885
        }
        void *dev2 = g_pRenderContext_5fd490;
        hr = ((QueryInterfaceFn)(*(void ***)dev2)[0])(dev2, g_p_53b8a0,
                                                     (void **)&g_pD3DDevice_5fd48c);
        g_DDResult = hr;                    // 0x00423a97
        if (hr != 0) {                      // 0x00423a95/0x00423a9c
            Strat_ReportError(kStr_544d10, D3DApp_ErrorToString(hr)); // 0x00423aa0
            goto cleanup_fail;
        }
    }

    // 0x00423ab8-0x00423b38: texture formats. g_CurrDriver re-stored and
    // g_NumTextureFormats zeroed; the enum runs only when the driver entry's
    // bDoesTextures (+0x140) is set; callback 0x004236f0 STAYS ORIGINAL
    // (V089: not registered by any reply yet - M089c/d open item); context
    // is a local int initialised to -1 (0x00423ad9).
    g_CurrDriver = driver;                  // 0x00423ab8
    g_NumTextureFormats = 0;                // 0x00423abe
    if (g_D3DAppDrivers[driver].bDoesTextures != 0) {   // 0x00423ac4 (JZ -> GetCaps)
        int startFormat = -1;               // 0x00423ad9
        g_NumTextureFormats = 0;           // 0x00423ae1
        void *dev1 = g_pD3DDevice_5fd48c;
        hr = ((EnumComFn)(*(void ***)dev1)[14])(dev1, CB_TEXFMT_004236F0, &startFormat); // vtbl +0x38
        g_DDResult = hr;                    // 0x00423af5
        if (hr != 0) {                      // 0x00423af3/0x00423afa
            Strat_ReportError(kStr_544ce4, D3DApp_ErrorToString(hr)); // 0x00423afe-0x00423b09
            goto cleanup_fail;              // 0x00423b11 JMP 0x00423885
        }
        // 0x00423b16-0x00423b31: g_ThisTextureFormat =
        // g_TextureFormats[startFormat] (REP MOVSD 0x20, stride 0x80) and
        // g_CurrTextureFormat = startFormat
        g_ThisTextureFormat = g_TextureFormats[startFormat];
        g_CurrTextureFormat = startFormat;
    }

    // 0x004238bc-0x00423a35: GetCaps (Device1 vtbl +0x10) into two 0xCC-byte
    // frame blocks (a2 = HAL at frame [ESP+0x1c]-side, a3 = HEL; slot order
    // verified at 0x004238d8-0x004238e7). hr is NOT stored to g_DDResult; on
    // failure the block is skipped and the function still returns 1.
    {
        D3DAppDeviceDesc halCaps;
        D3DAppDeviceDesc helCaps;
        halCaps.dwSize = 0xCC;              // 0x004238c8
        helCaps.dwSize = 0xCC;              // 0x004238cf
        g_SupportsAlphaFlatBlend_5fe210 = 0;       // 0x004238dd
        void *dev1 = g_pD3DDevice_5fd48c;
        hr = ((GetCapsFn)(*(void ***)dev1)[4])(dev1, &halCaps, &helCaps);
        if (hr == 0) {                      // 0x004238ea (JNZ -> 0x00423a35 return 1)
            // 0x004238f2-0x00423906: HAL+4 (dwFlags) bit 0x40 -> keep
            // HAL+0x80 (dwTriShadeCaps) & 0x4000, else 0
            if ((halCaps.dwFlags & 0x40u) != 0) {
                g_SupportsAlphaFlatBlend_5fe210 = halCaps.dwTriShadeCaps & 0x4000u;
            }

            // 0x0042390c: AL = low byte of HAL+0x8C (dwTriTextureBlendCaps);
            // five single-byte tests set the selector regs
            uint8_t tblend = (uint8_t)(halCaps.dwTriTextureBlendCaps & 0xFFu);
            int hasAdd = (tblend & 0x80u) ? 1 : 0;          // 0x0042391d -> EDX
            int hasDecalAlpha = (tblend & 0x04u) ? 1 : 0;   // 0x00423926 -> ESI
            int hasModulate = (tblend & 0x02u) ? 1 : 0;     // 0x0042392f -> EBX
            int hasModulateAlpha = (tblend & 0x08u) ? 1 : 0;// 0x00423938 -> ECX
            int hasDecalMask = (tblend & 0x20u) ? 1 : 0;    // 0x00423941 -> EBP

            // 0x0042394a-0x00423956: HAL+0x74 (dwTriSrcBlendCaps) bit 0x800
            // -> g_SupportsBothInvSrcAlpha = 1 (no else: the global is left
            // alone when the bit is clear)
            if ((halCaps.dwTriSrcBlendCaps & 0x800u) != 0) {
                g_SupportsBothInvSrcAlpha = 1;
            }

            // g_ModulateBlendMode_5fe214 (0x005fe214): 4 / 8 / 6 / 2 / (decalAlpha ? 3 : 1)
            if (hasModulateAlpha != 0) {
                g_ModulateBlendMode_5fe214 = 4;
            } else if (hasAdd != 0) {
                g_ModulateBlendMode_5fe214 = 8;
            } else if (hasDecalMask != 0) {
                g_ModulateBlendMode_5fe214 = 6;
            } else if (hasModulate != 0) {
                g_ModulateBlendMode_5fe214 = 2;
            } else {
                g_ModulateBlendMode_5fe214 = (hasDecalAlpha != 0) ? 3 : 1; // NEG/SBB/AND 2/INC @0x004239a0-0x004239a9
            }

            // g_RenderState15Value (0x005fe218): 4 / 8 / 3 / 6 / (modulate ? 2 : 1)
            if (hasModulateAlpha != 0) {
                g_RenderState15Value = 4;
                return 1;
            }
            if (hasAdd != 0) {
                g_RenderState15Value = 8;
                return 1;
            }
            if (hasDecalAlpha != 0) {
                g_RenderState15Value = 3;
                return 1;
            }
            if (hasDecalMask != 0) {
                g_RenderState15Value = 6;
                return 1;
            }
            g_RenderState15Value = (hasModulate != 0) ? 2 : 1; // SETNZ/INC @0x00423a27-0x00423a2e
        }
    }
    return 1;                               // 0x00423a35

cleanup_fail:
    // 0x00423885-0x004238bb: release Device1 then Device2 (store 0), return 0
    if (g_pD3DDevice_5fd48c != NULL) {
        ((ReleaseFn)(*(void ***)g_pD3DDevice_5fd48c)[2])(g_pD3DDevice_5fd48c);
        g_pD3DDevice_5fd48c = NULL;         // 0x00423894
    }
    if (g_pRenderContext_5fd490 != NULL) {
        ((ReleaseFn)(*(void ***)g_pRenderContext_5fd490)[2])(g_pRenderContext_5fd490);
        g_pRenderContext_5fd490 = NULL;     // 0x004238a9
    }
    return 0;
}
RE_REPLACE_SIG(0x004237f0, D3DApp_CreateD3DDevice, "d3dapp.cpp", "a18cd45f00");

// ============================================================================
// 0x00423b40 D3DApp_SetRenderState (prepared by AI Studio P089e; canonical
// name renderer_map.md:80). __cdecl(void), plain RET (0x00423f47). Checked IN
// FULL against decomp/strat_all.asm 0x00423b40..0x00423f47 this session. NOT
// self-tested: live Direct3D2 COM on g_pD3DDevice_5fd48c (CreateExecuteBuffer
// vtbl+0x18 @0x00423ba5, Lock +0x10 @0x00423bcf, Unlock +0x14 @0x00423e4f,
// SetData +0x18 @0x00423e9c with the result NOT stored, BeginScene +0x4c
// @0x00423ea7, Execute +0x20 with viewport [0x005fd494] and flags 2
// (D3DEXECUTE_UNCLIPPED) @0x00423ed8, EndScene +0x50 @0x00423efb, Release
// +0x08). Every hr except SetData's is stored to g_DDResult [0x005fd26c] and
// compared to DD_OK; on error: DD_ErrorString (0x00422d60, ECX=hr, RET at
// 0x00423371 = size 1554) + Strat_ReportError(fmt) @0x00423f14, fmts
// 0x00544e4c (Create), 0x00544e18 (Lock), 0x00544de0 (Unlock), 0x00544db8
// (BeginScene), 0x00544d90 (Execute), 0x00544d68 (EndScene), then the common
// tail @0x00423f14-27: after the two Strat_ReportError pushes and its CALL,
// MOV EAX,[ESP+0x18] reads the lpExBuf frame slot -> Release(lpExBuf) if
// non-NULL, return 0. Success @0x00423f34: Release(lpExBuf), return 1.
// Viewport [0x005fd494]==NULL -> return 1 (0x00423b56).
// The buffer is 0xBC bytes (REP STOSD 0x2f dwords @0x00423bf8):
//   D3DINSTRUCTION STATERENDER(8)/size 8/count 19, 19 D3DSTATEs,
//   D3DINSTRUCTION STATELIGHT(7)/size 8/count 3 (ids 4/5/6 = FOGMODE/FOGSTART/
//   FOGEND, all 0), D3DINSTRUCTION EXIT(11)/0/0.
// Software list (@0x00423c1b, taken when [0x005fdc74]==0 AND [0x00574b44]==0,
// gate @0x00423bfa-c15): ids 9,4,7,0xe,0x17,0x11,0x12,0x15,8,0x1a,0x1d,2,0x1c,
// 0x22,0x1b,0xf,0x29,0x21,0xb - values (gouraud?2:1),0,1,1,4,1,1,1,3,0,0,0,0,
// 0,0,0,1,0,1. Hardware list (@0x00423d15): ids 9,4,7,0xe,0x17,0x15,8,0x1a,
// 0x1d,0x1c,0x22,0x1b,0xf,0x21,0x29,0xb,2,0x11,0x12 - values (gouraud?2:1),0,
// 1,1,4,1,3,0,0,0,0,0,0,0,1,1,0,2,2 (TEXTUREMAG/MIN=2, ANTIALIAS=0 here).
// All ids except 0x29 match MinGW d3dtypes.h enums (checked against the header
// this session); id 0x29=41 is NOT SUBPIXEL (SDK 31) - use the literal, the
// DX5 name of 41 is COLORKEYENABLE (docs/ai_analysis_index.md:142, M089c cor-
// rection; the prep still misnamed it).
// Desc: ONE MinGW d3dcaps.h D3DEXECUTEBUFFERDESC (5 dwords: dwSize,dwFlags,
// dwCaps,dwBufferSize,lpData) at slot E-0x44 ([ESP+0x20] at the 0x00423b80 LEA, which
// after two arg pushes: same struct for create AND Lock, as the digest says).
// Init @0x00423b69-0x00423b99: {0x14, D3DDEB_BUFSIZE, 0, 0xbc, 0}; Lock fills
// desc.lpData (read at [ESP+0x28] @0x00423bed).
// D3DEXECUTEDATA (0x30-byte DX-era version per the digest, MinGW
// d3dtypes.h:1209-1217: dwInstructionOffset +0xc, dwInstructionLength +0x10,
// and D3DSTATUS (d3dtypes.h:1175-1179) is 0x18, so MinGW's sizeof == 0x30 ==
// the exe's dwSize literal - the same struct). CORRECTION F5/A981z29 (asm this session):
// 0x00423e6d-78 MOV ECX,0xc / XOR EAX,EAX / LEA EDI,[ESP+0x2c] / REP STOSD
// zeroes 12 dwords = 0x30 bytes (ECX is a DWORD count, not bytes), THEN
// dwSize=0x30 @0x00423e88 [ESP+0x2c] (slot E-0x30), dwInstructionOffset=0 @0x00423e90 ([ESP+0x38]),
// dwInstructionLength=p-lpInsStart @0x00423e94 ([ESP+0x3c]). So dwVertexOffset,
// dwVertexCount, dwHVertexOffset and dsStatus are ALL zero at the SetExecute-
// Data call - the reply's "memset 3 dwords, rest uninitialized" was wrong.

// NEW TYPE: the 0xBC-byte execute-buffer payload built at @0x00423c1b..
#pragma pack(push, 1)
struct D3DExecuteStateBlock {
    D3DINSTRUCTION instrRender;     // +0x00 STATERENDER, 19 states
    D3DSTATE renderStates[19];      // +0x04
    D3DINSTRUCTION instrLight;      // +0x9C STATELIGHT, 3 states
    D3DSTATE lightStates[3];        // +0xA0
    D3DINSTRUCTION instrExit;       // +0xB8 EXIT
};
#pragma pack(pop)
static_assert(sizeof(D3DExecuteStateBlock) == 0xBC, "D3DExecuteStateBlock size");
static_assert(offsetof(D3DExecuteStateBlock, renderStates) == 0x04, "renderStates");
static_assert(offsetof(D3DExecuteStateBlock, instrLight) == 0x9C, "instrLight");
static_assert(offsetof(D3DExecuteStateBlock, lightStates) == 0xA0, "lightStates");
static_assert(offsetof(D3DExecuteStateBlock, instrExit) == 0xB8, "instrExit");

// IDirect3DDevice slots used here that obb.h does not carry.
typedef HRESULT (__stdcall *D3DDev_BeginSceneFn)(void *dev);   // +0x4c @0x00423ea7
typedef HRESULT (__stdcall *D3DDev_EndSceneFn)(void *dev);     // +0x50 @0x00423efb

int __cdecl D3DApp_SetRenderState(void)
{
    void *lpExBuf = NULL;                      // frame [ESP+0x10]
    D3DEXECUTEBUFFERDESC desc;                 // frame [ESP+0x18] (one, reused)
    void *lpInsStart = NULL;                   // frame [ESP+0x14]

    if (g_pD3DRenderer_5fd494 == NULL) {       // 0x00423b43-54
        return 1;                              // 0x00423b56
    }

    // 0x00423b63-0x00423b99: {0x14, D3DDEB_BUFSIZE, 0, 0xbc, 0}
    desc.dwSize = sizeof(D3DEXECUTEBUFFERDESC);       // 0x14 @0x00423b8d
    desc.dwFlags = D3DDEB_BUFSIZE;                    // 1    @0x00423b95
    desc.dwCaps = 0;                                  // @0x00423b77/7c
    desc.dwBufferSize = sizeof(D3DExecuteStateBlock); // 0xbc @0x00423b99
    desc.lpData = NULL;                               // @0x00423b84

    void *dev = g_pD3DDevice_5fd48c;           // 0x00423b88
    // 0x00423ba5: CreateExecuteBuffer(dev, &desc, &lpExBuf, NULL)
    g_DDResult = Com_Slot<D3DDev_CreateExecBufFn>(dev, 0x18)(
        dev, &desc, &lpExBuf, NULL);
    if (g_DDResult != DD_OK) {                 // 0x00423ba8-ac
        Strat_ReportError(kStr_544e4c, DD_ErrorString(g_DDResult)); // 0x00423bb3-b9
        goto err_tail;                         // 0x00423f14
    }

    // 0x00423bcf: Lock(lpExBuf, &desc); the driver fills desc.lpData.
    g_DDResult = Com_Slot<D3DBuf_LockFn>(lpExBuf, 0x10)(lpExBuf, &desc);
    if (g_DDResult != DD_OK) {                 // 0x00423bd2-d9
        Strat_ReportError(kStr_544e18, DD_ErrorString(g_DDResult)); // 0x00423bdb-e3
        goto err_tail;
    }

    // 0x00423bed-bf8: zero the 0xBC-byte payload, ESI = desc.lpData walk.
    memset(desc.lpData, 0, sizeof(D3DExecuteStateBlock));
    lpInsStart = desc.lpData;                  // 0x00423c05
    // Plain declaration (no initializer): the error gotos above jump over it,
    // which C++ only allows for uninitialized PODs.
    uint8_t *p;
    p = (uint8_t *)desc.lpData;

    // The gate at 0x00423bfa-c15 picks EXACTLY ONE list (JNZ to 0x00423d15).
    if (g_IsSoftwareRenderer_5fdc74 == 0 && g_bWindowedMode_574b44 == 0) {
        // 0x00423c1b-0x00423d10: software state list.
        p[0] = D3DOP_STATERENDER;              // 8
        p[1] = (uint8_t)sizeof(D3DSTATE);      // 8 (MOV byte [ESI+1],CL)
        *(uint16_t *)(p + 2) = 19;             // 0x00423c20
        p += 4;
        uint32_t *s = (uint32_t *)p;
        s[0]  = D3DRENDERSTATE_SHADEMODE;      // 9  @0x00423c30
        s[1]  = (g_HardwareTnL != 0) ? 2u : 1u; // SETNZ/INC from [0x00574b10]
        s[2]  = D3DRENDERSTATE_TEXTUREPERSPECTIVE; // 4
        s[3]  = 0;
        s[4]  = D3DRENDERSTATE_ZENABLE;        // 7
        s[5]  = 1;
        s[6]  = D3DRENDERSTATE_ZWRITEENABLE;   // 0xe
        s[7]  = 1;
        s[8]  = D3DRENDERSTATE_ZFUNC;          // 0x17
        s[9]  = 4;                             // LEQUAL
        s[10] = D3DRENDERSTATE_TEXTUREMAG;     // 0x11
        s[11] = 1;
        s[12] = D3DRENDERSTATE_TEXTUREMIN;     // 0x12
        s[13] = 1;
        s[14] = D3DRENDERSTATE_TEXTUREMAPBLEND; // 0x15
        s[15] = 1;                             // MODULATE
        s[16] = D3DRENDERSTATE_FILLMODE;       // 8  @0x00423c9d
        s[17] = 3;                             // D3DFILL_SOLID
        s[18] = D3DRENDERSTATE_DITHERENABLE;   // 0x1a
        s[19] = 0;
        s[20] = D3DRENDERSTATE_SPECULARENABLE; // 0x1d
        s[21] = 0;
        s[22] = D3DRENDERSTATE_ANTIALIAS;      // 2
        s[23] = 0;
        s[24] = D3DRENDERSTATE_FOGENABLE;      // 0x1c
        s[25] = 0;
        s[26] = D3DRENDERSTATE_FOGCOLOR;       // 0x22
        s[27] = 0;
        s[28] = D3DRENDERSTATE_ALPHABLENDENABLE; // 0x1b
        s[29] = 0;
        s[30] = D3DRENDERSTATE_ALPHATESTENABLE; // 0xf
        s[31] = 0;
        s[32] = 0x29;                          // NOT SUBPIXEL(31): 41, see above
        s[33] = 1;
        s[34] = D3DRENDERSTATE_STIPPLEDALPHA;  // 0x21
        s[35] = 0;
        s[36] = D3DRENDERSTATE_MONOENABLE;     // 0xb
        s[37] = 1;
        p += 19 * sizeof(D3DSTATE);            // 0x00423d10 (ADD ESI,8 chain)
    } else {
        // 0x00423d15-0x00423e08: hardware state list (TEXTUREMAG/MIN=2 last,
        // ANTIALIAS id=2 value 0 in the middle @0x00423df0).
        p[0] = D3DOP_STATERENDER;
        p[1] = (uint8_t)sizeof(D3DSTATE);
        *(uint16_t *)(p + 2) = 19;             // 0x00423d1a
        p += 4;
        uint32_t *h = (uint32_t *)p;
        h[0]  = D3DRENDERSTATE_SHADEMODE;      // 9
        h[1]  = (g_HardwareTnL != 0) ? 2u : 1u;
        h[2]  = D3DRENDERSTATE_TEXTUREPERSPECTIVE;
        h[3]  = 0;
        h[4]  = D3DRENDERSTATE_ZENABLE;
        h[5]  = 1;
        h[6]  = D3DRENDERSTATE_ZWRITEENABLE;
        h[7]  = 1;
        h[8]  = D3DRENDERSTATE_ZFUNC;
        h[9]  = 4;
        h[10] = D3DRENDERSTATE_TEXTUREMAPBLEND; // 0x15 @0x00423d7b
        h[11] = 1;
        h[12] = D3DRENDERSTATE_FILLMODE;        // 8  (0x00423d86)
        h[13] = 3;
        h[14] = D3DRENDERSTATE_DITHERENABLE;
        h[15] = 0;
        h[16] = D3DRENDERSTATE_SPECULARENABLE;
        h[17] = 0;
        h[18] = D3DRENDERSTATE_FOGENABLE;
        h[19] = 0;
        h[20] = D3DRENDERSTATE_FOGCOLOR;
        h[21] = 0;
        h[22] = D3DRENDERSTATE_ALPHABLENDENABLE;
        h[23] = 0;
        h[24] = D3DRENDERSTATE_ALPHATESTENABLE;
        h[25] = 0;
        h[26] = D3DRENDERSTATE_STIPPLEDALPHA;   // 0x21 @0x00423dcf
        h[27] = 0;
        h[28] = 0x29;                           // id 41 (val EBP=1) @0x00423dda
        h[29] = 1;
        h[30] = D3DRENDERSTATE_MONOENABLE;      // 0xb
        h[31] = 1;
        h[32] = D3DRENDERSTATE_ANTIALIAS;       // 2 (MOV [ESI],EDX @0x00423df0)
        h[33] = 0;
        h[34] = D3DRENDERSTATE_TEXTUREMAG;      // 0x11 val 2
        h[35] = 2;
        h[36] = D3DRENDERSTATE_TEXTUREMIN;      // 0x12 val 2
        h[37] = 2;
        p += 19 * sizeof(D3DSTATE);
    }

    // 0x00423e0d: D3DOP_STATELIGHT, 3 light states.
    p[0] = D3DOP_STATELIGHT;                   // 7
    p[1] = (uint8_t)sizeof(D3DSTATE);
    *(uint16_t *)(p + 2) = 3;                  // MOV word [ESI+2],AX (AX=3)
    p += 4;
    uint32_t *ls;                              // no initializer: gotos jump over
    ls = (uint32_t *)p;
    ls[0] = D3DLIGHTSTATE_FOGMODE;             // 4  @0x00423e1a
    ls[1] = 0;
    ls[2] = D3DLIGHTSTATE_FOGSTART;            // 5
    ls[3] = 0;
    ls[4] = D3DLIGHTSTATE_FOGEND;              // 6
    ls[5] = 0;
    p += 3 * sizeof(D3DSTATE);

    // 0x00423e3b: D3DOP_EXIT, size 0, count 0.
    p[0] = D3DOP_EXIT;                         // 11
    p[1] = 0;
    *(uint16_t *)(p + 2) = 0;
    p += 4;

    // 0x00423e4f: Unlock(lpExBuf).
    g_DDResult = Com_Slot<D3DBuf_UnlockFn>(lpExBuf, 0x14)(lpExBuf);
    if (g_DDResult != DD_OK) {                 // 0x00423e52-59
        Strat_ReportError(kStr_544de0, DD_ErrorString(g_DDResult)); // 0x00423e5d-63
        goto err_tail;
    }

    // 0x00423e6d-9c: SetData(lpExBuf, &exData), result NOT stored.
    // F5/A981z29: the REP STOSD at 0x00423e78 zeroes 0xc dwords = 0x30 bytes
    // (ECX is a dword count; MinGW sizeof(D3DEXECUTEDATA) == 0x30 == the exe's
    // dwSize literal), so dwVertexOffset, dwVertexCount, dwHVertexOffset and
    // dsStatus reach the driver as 0, exactly like the original. The reply's
    // "memset(&exData, 0, 0xc)" left those four fields as stack garbage.
    D3DEXECUTEDATA exData;                       // no init: the error gotos
    static_assert(sizeof(exData) == 0x30, "exe D3DEXECUTEDATA size 0x30"); // jump over this
    memset(&exData, 0, sizeof(exData));          // REP STOSD 12 dwords @0x00423e78
    exData.dwSize = 0x30;                      // literal MOV [ESP+0x2c],0x30 -
                                               // the exe's DX-era struct size
    exData.dwInstructionOffset = 0;            // [ESP+0x38]
    exData.dwInstructionLength = (DWORD)((uint8_t *)p - (uint8_t *)lpInsStart); // SUB ESI,EDI @0x00423e82
    Com_Slot<D3DBuf_SetExecDataFn>(lpExBuf, 0x18)(lpExBuf, &exData); // 0x00423e9c

    // 0x00423ea7: BeginScene(dev).
    dev = g_pD3DDevice_5fd48c;
    g_DDResult = Com_Slot<D3DDev_BeginSceneFn>(dev, 0x4c)(dev);
    if (g_DDResult != DD_OK) {                 // 0x00423eaa-b1
        Strat_ReportError(kStr_544db8, DD_ErrorString(g_DDResult)); // 0x00423eb5-bb
        goto err_tail;
    }

    // 0x00423ed8: Execute(dev, lpExBuf, viewport, D3DEXECUTE_UNCLIPPED=2).
    dev = g_pD3DDevice_5fd48c;
    g_DDResult = Com_Slot<D3DDev_ExecuteFn>(dev, 0x20)(
        dev, lpExBuf, g_pD3DRenderer_5fd494, D3DEXECUTE_UNCLIPPED);
    if (g_DDResult != DD_OK) {                 // 0x00423edb-e2
        Strat_ReportError(kStr_544d90, DD_ErrorString(g_DDResult)); // 0x00423ee6-ec
        goto err_tail;
    }

    // 0x00423efb: EndScene(dev).
    dev = g_pD3DDevice_5fd48c;
    g_DDResult = Com_Slot<D3DDev_EndSceneFn>(dev, 0x50)(dev);
    if (g_DDResult != DD_OK) {                 // 0x00423efe-f05
        Strat_ReportError(kStr_544d68, DD_ErrorString(g_DDResult)); // 0x00423f09-f0f
        goto err_tail;
    }

    // 0x00423f34-47: success - Release(lpExBuf), return 1.
    Com_Slot<Com_Release_t>(lpExBuf, 0x08)(lpExBuf);
    return 1;

err_tail:
    // 0x00423f19-27: Release(lpExBuf) when non-NULL, return 0.
    if (lpExBuf != NULL) {
        Com_Slot<Com_Release_t>(lpExBuf, 0x08)(lpExBuf);
    }
    return 0;
}
RE_REPLACE_SIG(0x00423b40, D3DApp_SetRenderState, "d3dapp.cpp", "83ec4ca194");

// ============================================================================
// 0x00424100 WinMain (prepared by AI Studio P089f, which names it
// Stratosphere_WinMainCore; canonical name = live Ghidra "WinMain", verified
// this session with get_function_by_address, body 0x00424100..0x00424758).
// int __stdcall(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine,
// int nCmdShow) - FOUR stack params, every exit RET 0x10 (0x0042411d/14d/1d0/
// 1fb/242/571/756; V089 correction docs/ai_analysis_index.md:140: Ghidra C
// showed 3 params and dropped nCmdShow). Checked IN FULL against
// decomp/strat_all.asm 0x00424100..0x00424756 this session (4 slices). NOT
// self-tested: Win32 process startup + the app message/frame loop (live IAT
// thunks [0x0060055c GetDriveTypeA], [0x00600560/564 dirs], [0x00600568
// GlobalMemoryStatus], [0x006006c8 MessageBoxA], [0x006006d8
// RegisterWindowMessageA], [0x0060071c/720/724 Dispatch/Translate/Peek,
// hoisted into EBP/EDI/ESI at 0x00424580-8c]).
// Flow: SingleInstanceMutex_Acquire 0x004277a0 (0 -> return 0); GetDriveTypeA
// (NULL)==5 -> error box 0x00545238 caption 0x005424a0 MB_ICONHAND;
// GetWindowsDirectoryA/GetCurrentDirectoryA (260 B each, frame [ESP+0x29c]/
// [ESP+0x198]) inlined strcmp == 0 -> box 0x00545200; 0x004277f0 != 0 -> box
// 0x005451a4; MEMORYSTATUS dwLength 0x20 GlobalMemoryStatus, dwAvailPageFile
// <= 0x04e20000 (JA @0x0042421c) -> box 0x005450f0/0x0054519c MB_ICONHAND|
// MB_YESNO(0x14), IDNO(7) -> return 0.
// g_AppHInstance_5749c0 = hInstance (0x00424245-51); Hook_Keymap_InitDefault
// 0x004f42a0 thiscall ECX=g_ActiveKeymap; FK_SetOwner 0x004e0060 with
// ECX=hInstance (V089: MOV [0x005ee05c],ECX); [0x00574a58]=0; memset
// g_ModelLoadCtx_58afe8 100 dwords. Decrypt 18 in-place XOR 0xAB command-line
// switches at g_EncryptedCmdSwitches (0x00544f90, loop 0x0042428a-b7,
// EDI=0x12) into switches[] (frame [ESP+0x30], 18 x 4 B, MEMORYSTATUS right
// after at [ESP+0x78]). Defaults @0x004242c0-0x00424320 (see the store list
// below). Copy lpCmdLine (frame [ESP+0x3ac]) into 256 B at [ESP+0x98] via
// SCASB+REP MOVSD/MOVSB (strlen+1 bytes == strcpy), then _strtok 0x00528940
// with delims 0x005450ec and case-insensitive _stricmp 0x0052a470 against
// switches[0,1,8,9,10,11,12] (frame offsets [ESP+0x30/34/50/54/58/5c/60]
// verified @0x00424365-0x00424429).
// Win_CreateMainWindow 0x00424970 (canonical name; RE_NOTES:18507 forbids the
// reply name) is __fastcall with ECX=hInstance [ESP+0x3a4] and EDX=lpCmdLine
// [ESP+0x3ac] @0x00424549-57. FM_IsLeftDown/RightDown/MiddleDown and the
// press/release pair take ECX=NULL (XOR ECX,ECX before every call); the
// press/release fns are thiscall 3 x PUSH NULL, RET 0xc (dialogs.cpp:107).
// The 0x005ee0a1/a2/a4, 0x005ee1a1/a2/a4, 0x005ee3b9/ba/bc, 0x005ee4b9/ba/
// bc, 0x005ee5c1/c2/c4 latch bytes are KeyTable[1/2/4] of the canonical
// g_KeyLive/g_KeyCur/g_KeyAcc/g_KeyAccPrev/g_KeyPrev tables (globals.h:1236
// "One canonical name per slot"). FK_FrameStep ECX=g_pKeyHookMgr_5eefc8
// (0x00424592-97); FM_FrameSnapshot ECX=0x005eefd0 (0x00424696). The original
// NEVER zeroes the MSG struct (digest 1272) and returns msg.wParam
// ([ESP+0x1c] @0x00424748). g_frameHandler_5b89b0 NULL-checked CALL EAX per
// frame (0x004246e8-f1). Loop exits: msg.message==WM_QUIT (checked at
// 0x004246e1 after the pump; App_Shutdown 0x00425b00 called from the pump at
// 0x004246dc) or g_AppShouldExit (0x00574998) != 0 (pre-test 0x00424574,
// re-test 0x004246f3). Sound teardown 0x004246ff-43: Sound_Stop/Sound_
// DestroyStream(this=g_SoundMgr_5b78c8, arg=g_hMenuMusic_5bc1f0), then
// SoundShutdown(this=snd) + Mem_Free(snd) when snd != 0, then slot=0.

// ---- globals not defined yet in this file (V089 WinMain semantics in the
// comments; names from src/data/globals.h are reused where they exist) ----

// ---- .rdata strings (all PUSH immediates seen in the asm this session) ----

// ---- external callees (RE_FUNC at the original VAs; hooks installed there
// route to the rebuilt versions). Mem_Alloc/Mem_Free (0x00523420/0x00523220)
// and CRT_stricmp (menu_widgets.h:534) are already in scope. ----
// These three are now REBUILT in this file (I103 chunk 3, P090g): prototypes
// so the call sites between here and the definitions compile. Same-file callers
// reach the rebuilt code directly; callers in the original image reach it
// through the RE_REPLACE_SIG hooks on the original VAs.
int __cdecl SingleInstanceMutex_Acquire(void);
void __cdecl SingleInstanceMutex_Release(void);
int __cdecl Display_Is16ColorMode(void);
#define Win_CreateMainWindow        RE_FUNC(int (__fastcall *)(HINSTANCE, LPSTR), 0x00424970) // ECX/EDX @0x00424549-57
#define App_Shutdown                RE_FUNC(void (__cdecl *)(void), 0x00425b00)               // component.cpp:72 same macro
#define CFileManager_CreateGlobalInstance RE_FUNC(void (__cdecl *)(void), 0x004db930)
#define CSaveGameManager_ValidateAndApplyHeader RE_FUNC(int (__attribute__((thiscall)) *)(void *, const char *), 0x004be560) // RET 0x4 (dialogs.cpp:803)
#define FK_SetOwner                 RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004e0060)   // ECX=hInstance (0x0042425c)
#define FK_FrameStep                RE_FUNC(void (__fastcall *)(uint32_t *), 0x004e0980)             // ECX=g_pKeyHookMgr_5eefc8
#define FM_FrameSnapshot            RE_FUNC(void (__fastcall *)(uint32_t *, void *), 0x004e1580)     // ECX=g_pMouseHookMgr_5eefd0
#define FM_IsLeftDown               RE_FUNC(int (__cdecl *)(void), 0x004e1730)                      // cdecl(void) (menu.cpp:2060)
#define FM_IsRightDown              RE_FUNC(int (__cdecl *)(void), 0x004e1740)
#define FM_IsMiddleDown             RE_FUNC(int (__cdecl *)(void), 0x004e1750)
#define FM_GetLeftPress             RE_FUNC(int (__attribute__((thiscall)) *)(void *, uint32_t *, int32_t *, int32_t *), 0x004e1760) // RET 0xc, all NULL @0x0042460d-12
#define FM_GetRightPress            RE_FUNC(int (__attribute__((thiscall)) *)(void *, uint32_t *, int32_t *, int32_t *), 0x004e1800)
#define FM_GetMiddlePress           RE_FUNC(int (__attribute__((thiscall)) *)(void *, uint32_t *, int32_t *, int32_t *), 0x004e17b0)
#define FM_GetLeftRelease           RE_FUNC(int (__attribute__((thiscall)) *)(void *, uint32_t *, int32_t *, int32_t *), 0x004e1850)
#define FM_GetMiddleRelease         RE_FUNC(int (__attribute__((thiscall)) *)(void *, uint32_t *, int32_t *, int32_t *), 0x004e18a0)
#define FM_GetRightRelease          RE_FUNC(int (__attribute__((thiscall)) *)(void *, uint32_t *, int32_t *, int32_t *), 0x004e18f0)
#define Hook_Keymap_InitDefault     RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004f42a0) // ECX=g_ActiveKeymap (0x0042424c)
#define Hook_Options_LoadCurrentOrDefault RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004f4aa0) // ECX=g_OptionsLive_5ef048 @0x0042446a
#define Hook_Options_LoadDefault    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004f4d60)        // @0x00424471 (flag==0)
#define GameOptions_ApplyToEngineGlobals RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004f43a0)   // resolution.cpp:8 same name
#define SoundShutdown               RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x0051ed50)        // rebuilt msound.cpp:2552
#define Sound_Stop                  RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *), 0x00520a60) // RET 4 (menu.cpp:5579)
#define Sound_DestroyStream         RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *), 0x00520bb0) // RET 4 (menu.cpp:5580)
#define CRT_strtok crt_strtok  // M124i bridge (was RE_FUNC at 0x00528940)  // // ADD ESP,8 @0x0042435a

typedef void (__cdecl *MainLoopCallbackFn)(void);   // g_frameHandler_5b89b0

int __stdcall WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow)
{
#ifdef STRAT_STANDALONE
    // M127d-10: the exe has no DllMain, so the framework that dinput_proxy.cpp starts
    // there runs here, before the game code (src/core/standalone_init.cpp).
    Strat_StandaloneInit();
#endif
    (void)hPrevInstance;
    (void)nCmdShow;

    if (SingleInstanceMutex_Acquire() == 0) {     // 0x0042410a-11
        return 0;
    }

    if (GetDriveTypeA(NULL) == DRIVE_CDROM) {     // 0x00424123-2c (==5)
        MessageBoxA(NULL, kStr_NoRunFromCdRomError, g_StrErrorCaption_5424a0, MB_ICONHAND);
        return 0;
    }

    char winDir[260];                            // frame [ESP+0x29c]
    char curDir[260];                            // frame [ESP+0x198]
    GetWindowsDirectoryA(winDir, 0x104);         // 0x0042415d
    GetCurrentDirectoryA(0x104, curDir);         // 0x00424170
    if (strcmp(winDir, curDir) == 0) {           // inlined byte-walk 0x00424184-ad
        MessageBoxA(NULL, kStr_NoRunFromWinDirError, g_StrErrorCaption_5424a0, MB_ICONHAND);
        return 0;
    }

    if (Display_Is16ColorMode() != 0) {          // 0x004241d3-da
        MessageBoxA(NULL, kStr_Need256ColorError, g_StrErrorCaption_5424a0, MB_ICONHAND);
        return 0;
    }

    MEMORYSTATUS memStatus;                      // frame [ESP+0x78]
    memStatus.dwLength = sizeof(MEMORYSTATUS);   // 0x20 @0x00424202
    GlobalMemoryStatus(&memStatus);              // 0x0042420b
    if (memStatus.dwAvailPageFile <= 0x04e20000u) {   // JA 0x00424245 @0x00424211
        if (MessageBoxA(NULL, kStr_LowSwapFileWarning, kStr_WarningCaption,
                        MB_ICONHAND | MB_YESNO) == IDNO) {   // CMP EAX,7 @0x00424231
            return 0;
        }
    }

    g_AppHInstance_5749c0 = hInstance;           // 0x00424245-51
    Hook_Keymap_InitDefault(g_ActiveKeymap);     // 0x00424257 ECX=0x005eeeb0
    FK_SetOwner((void *)(uintptr_t)hInstance);   // 0x0042425c ECX=hInstance
    g_StartupZero_574a58 = 0;                    // 0x0042426f
    memset(g_ModelLoadCtx_58afe8, 0, 100 * sizeof(uint32_t)); // REP STOSD ECX=0x64 @0x00424263-75

    // 0x00424277-0x004242b7: in-place XOR 0xAB of the 18 encrypted switches.
    int loadCurrentSettings = 1;                 // [ESP+0x10]
    char *switches[18];                          // [ESP+0x30]
    uint8_t *switchTable = g_EncryptedCmdSwitches;
    int offset = 0;
    for (int i = 0; i < 18; ++i) {
        switches[i] = (char *)(switchTable + offset);
        uint8_t c = switchTable[offset];
        while (c != 0) {
            switchTable[offset] = (uint8_t)(c ^ 0xab);
            ++offset;
            c = switchTable[offset];
        }
        ++offset;
    }

    // 0x004242c0-0x00424320: startup defaults (EBX=0, EAX=EBP=1, EBP also 16).
    g_FullscreenFlag = 1;
    g_hasCdCheck = 1;                            // 0x00574b24
    g_dwCutscenesConfig_544e90 = 1;              // play intro FMVs
    g_bInMenuUiInput_5b75dc = 1;                 // boot in frontend mode
    g_DWord_544ea8 = 1;                    // 0x00544ea8
    g_ViewportWidth_5749a8 = 640;
    g_ViewportHeight = 480;
    g_TextureDepthBits = 16;                     // EBP (=0x10)
    g_dword_574b28 = 0;
    g_SkipInitialScriptSlice_574b3c = 0;         // V089: "load savegame from cmdline"
    g_IsSinglePlayerCustom_574b34 = 0;
    g_IsMultiplayer_574b38 = 0;
    g_bMultiplayerMode_5b8868 = 0;
    g_GameMode_5ba2dc = 7;

    // 0x00424327-0x0042443f: copy lpCmdLine (strlen+1, SCASB/REP MOVSD) and
    // _strtok against the decrypted switches.
    char cmdLineCopy[256];                       // [ESP+0x98]
    strcpy(cmdLineCopy, lpCmdLine);
    char *tok = CRT_strtok(cmdLineCopy, kStr_CmdLineDelims); // 0x00528940
    while (tok != NULL) {
        if (CRT_stricmp(tok, switches[0]) == 0) { // -window: [ESP+0x30]
            g_FullscreenFlag = 0;
            g_ViewportWidth_5749a8 = 640;
            g_ViewportHeight = 480;
            g_TextureDepthBits = 16;
        }
        if (CRT_stricmp(tok, switches[1]) == 0) { // -noavi: [ESP+0x34]
            g_dwCutscenesConfig_544e90 = 0;
        }
        if (CRT_stricmp(tok, switches[8]) == 0) {  // [ESP+0x50]
            g_CmdSwitchFlag_54557c = 1;
        }
        if (CRT_stricmp(tok, switches[9]) == 0) {  // [ESP+0x54]
            g_CmdSwitchFlag_54557c = 0;
        }
        if (CRT_stricmp(tok, switches[10]) == 0) { // [ESP+0x58]
            g_bClipCursorEnabled = 0;
        }
        if (CRT_stricmp(tok, switches[11]) == 0) { // [ESP+0x5c]
            g_bClipCursorEnabled = 1;
        }
        if (CRT_stricmp(tok, switches[12]) == 0) { // [ESP+0x60]
            loadCurrentSettings = 0;
        }
        tok = CRT_strtok(NULL, kStr_CmdLineDelims); // 0x00424433
    }

    // 0x00424445-0x00424476: file manager + options.
    CFileManager_CreateGlobalInstance();         // 0x004db930
    g_HardwareTnL = (*(int32_t *)g_FogTableManager_5be600 != 0) ? 1 : 0; // SETNZ @0x00424456-5d
    if (loadCurrentSettings != 0) {
        Hook_Options_LoadCurrentOrDefault(g_OptionsLive_5ef048);   // 0x0042446a
    } else {
        Hook_Options_LoadDefault(g_OptionsLive_5ef048);            // 0x00424471
    }
    GameOptions_ApplyToEngineGlobals(g_OptionsLive_5ef048);        // 0x0042447b

    if (g_bInMenuUiInput_5b75dc != 0) {          // 0x00424480 CMP byte, JZ else
        g_ViewportWidth_5749a8 = 640;            // 0x00424497
        memcpy(g_OptionsEdit_5ef1b0, g_OptionsLive_5ef048, 0x55 * 4); // REP MOVSD @0x004244a1
        g_ViewportHeight = 480;
        g_TextureDepthBits = 16;
        g_UseLowResRenderTarget = 0;
        g_GameMode_5ba2dc = 4;
    } else {
        g_wCurrentBiomeId = (int16_t)0xffff;     // 0x004244c7 MOV word
        if (g_SkipInitialScriptSlice_574b3c != 0) {
            g_pSaveGameManager = Mem_Alloc(0x74);            // 0x004244d4-40
            CSaveGameManager_ValidateAndApplyHeader(g_pSaveGameManager,
                g_szCurrentSaveFilename);                     // PUSH 0x005749d8 @0x004244e5
            Mem_Free(g_pSaveGameManager);                     // 0x004244f5
        }
        g_pSaveGameManager = NULL;                            // 0x004244fd
    }

    // 0x00424503-0x00424543: active-mode copies (16-bit stores) + WinMain msgs.
    g_nScreenWidth_5b75e0 = (int16_t)g_ViewportWidth_5749a8;  // MOV AX,[0x5749a8]
    g_nScreenHeight_5b7834 = (int16_t)g_ViewportHeight;
    g_bCutscenesEnabled_5b78cc = (uint8_t)g_FullscreenFlag;   // MOV DL,[0x544e8c]
    g_MsgWheelRoll = (uint16_t)RegisterWindowMessageA(kStr_MswheelRollMsg);
    g_MsgQueryCancelAutoPlay = (uint16_t)RegisterWindowMessageA(kStr_QueryCancelAutoPlay);

    if (Win_CreateMainWindow(hInstance, lpCmdLine) == 0) {    // fastcall @0x00424557
        SingleInstanceMutex_Release();                        // 0x00424560
        return 0;
    }

    // 0x00424574-0x004246f9: the main message/frame loop. MSG is NOT zeroed by
    // the original; msg.wParam is the exit code (0x00424748).
    MSG msg;
    if (g_AppShouldExit == 0) {                               // 0x00424574
        do {
            FK_FrameStep((uint32_t *)g_pKeyHookMgr_5eefc8);   // 0x00424592-97

            // prev-frame latch copies (0x0042459c-0x004245dc; KeyTable 1=left,
            // 2=right, 4=middle).
            g_KeyAccPrev_5ee4b8[2] = g_KeyAcc_5ee3b8[2];      // right up
            g_KeyAccPrev_5ee4b8[1] = g_KeyAcc_5ee3b8[1];      // left up
            g_KeyAccPrev_5ee4b8[4] = g_KeyAcc_5ee3b8[4];      // middle up
            g_KeyPrev_5ee5c0[2] = g_KeyCur_5ee1a0[2];         // right
            g_KeyPrev_5ee5c0[1] = g_KeyCur_5ee1a0[1];         // left
            g_KeyPrev_5ee5c0[4] = g_KeyCur_5ee1a0[4];         // middle

            g_KeyLive_5ee0a0[1] = (uint8_t)FM_IsLeftDown();   // ECX=NULL
            g_KeyLive_5ee0a0[2] = (uint8_t)FM_IsRightDown();
            g_KeyLive_5ee0a0[4] = (uint8_t)FM_IsMiddleDown();

            if (g_KeyLive_5ee0a0[1] != 0) {                   // 0x00424604-09
                g_KeyCur_5ee1a0[1] = 1;                       // LAB_00424621
            } else {
                int pressed = FM_GetLeftPress(NULL, NULL, NULL, NULL); // 0x00424612
                g_KeyCur_5ee1a0[1] = (pressed != 0) ? 1 : 0;  // BL store + JZ 0x00424628
            }
            if (g_KeyLive_5ee0a0[2] != 0) {                   // 0x00424628-2e
                g_KeyCur_5ee1a0[2] = 1;
            } else {
                int pressed = FM_GetRightPress(NULL, NULL, NULL, NULL); // 0x004e1800
                g_KeyCur_5ee1a0[2] = (pressed != 0) ? 1 : 0;
            }
            if (g_KeyLive_5ee0a0[4] != 0) {                   // 0x0042464b-51
                g_KeyCur_5ee1a0[4] = 1;
            } else {
                int pressed = FM_GetMiddlePress(NULL, NULL, NULL, NULL); // 0x004e17b0
                g_KeyCur_5ee1a0[4] = (pressed != 0) ? 1 : 0;
            }

            g_KeyAcc_5ee3b8[1] = (uint8_t)FM_GetLeftRelease(NULL, NULL, NULL, NULL);   // 0x004e1850 @0x00424673
            g_KeyAcc_5ee3b8[2] = (uint8_t)FM_GetRightRelease(NULL, NULL, NULL, NULL);  // 0x004e18f0 @0x00424682
            g_KeyAcc_5ee3b8[4] = (uint8_t)FM_GetMiddleRelease(NULL, NULL, NULL, NULL); // 0x004e18a0 @0x00424691

            FM_FrameSnapshot((uint32_t *)g_pMouseHookMgr_5eefd0, NULL); // 0x004246a0

            if (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {  // 0x004246a5-af
                do {
                    if (msg.message == WM_QUIT) {             // 0x004246b5
                        App_Shutdown();                       // 0x004246dc
                        break;
                    }
                    TranslateMessage(&msg);                   // 0x004246c1
                    DispatchMessageA(&msg);                   // 0x004246c8
                } while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)); // 0x004246d8
            }
            if (msg.message == WM_QUIT) {                     // 0x004246e1
                break;
            }

            MainLoopCallbackFn cb =
                (MainLoopCallbackFn)(uintptr_t)g_frameHandler_5b89b0; // 0x004246e8
            if (cb != NULL) {
                cb();                                         // 0x004246f1
            }
        } while (g_AppShouldExit == 0);                       // 0x004246f3
    }

    // 0x004246ff-0x0042473d: sound teardown.
    if (g_SoundMgr_5b78c8 != NULL) {
        Sound_Stop(g_SoundMgr_5b78c8, g_hMenuMusic_5bc1f0);   // arg = &handle slot
        Sound_DestroyStream(g_SoundMgr_5b78c8, g_hMenuMusic_5bc1f0); // this re-loaded @0x00424713
        void *snd = g_SoundMgr_5b78c8;
        if (snd != NULL) {
            SoundShutdown(snd);
            Mem_Free(snd);                                    // 0x00424735
        }
        g_SoundMgr_5b78c8 = NULL;
    }

    SingleInstanceMutex_Release();                            // 0x00424743
    return (int)msg.wParam;                                   // [ESP+0x1c] @0x00424748
}
RE_REPLACE_SIG(0x00424100, WinMain, "d3dapp.cpp", "81ec900300");

// =====================================================================
// I102 chunk 5 (P089g/P089h/P089i/P089j prepared by AI Studio, integrated
// session 523): Win_CreateMainWindow 0x00424970, Stratosphere_BuildDisplay-
// Config 0x00425100, Stratosphere_InitD3DAndClipper 0x00425180,
// Stratosphere_CreateD3DViewport 0x00425360, Stratosphere_ReleaseD3D-
// Viewport 0x00425510, SoftwareCursor_OnFrontBufferChanged 0x00425860,
// SoftwareCursor_OnBackBufferChanged 0x004258c0, Stratosphere_SetAppActive-
// Flag1 0x00425ae0.
// Prep-name adaptations (repo canonical): StratDisplayInitConfig == the
// existing D3DAppCreateParams (:9112, same 0x18 layout) - no new type;
// Mem_Alloc/Mem_Free -> Mem_Alloc/Mem_Free (:6018/6019); g_DirectDraw1/
// g_DirectDraw -> g_pUnk5fe220/g_pSfcFactory_5fe224 (:7509/7510);
// g_pD3DApp_5b89c0 -> g_pD3DApp_5b89c0 (:3266); Stratosphere_Shutdown-
// Application -> App_Shutdown (:10413); 0x00423b40 -> D3DApp_SetRender-
// State (real fn :9153); D3DApp_GetErrorString -> D3DApp_GetLastErrorString
// (real fn :8826); ErrorMsg -> D3DApp_ErrorToString (real fn :9728);
// DDrawEnumerate -> DDraw_DirectDrawEnumerateA (:7518); Hook_RegCreateKey
// (:535) + real CRegistryKey_Close/CRegistryKey_QueryValue (:3145/:3184);
// Explore_InitD3DDefaultMatricesAndStates is stdcall(pDevice, viewport)
// RET 0x8 per explore.cpp:2795-2833 (the prep's 4-arg fastcall model is
// rejected; call sites verified while asm-checking 0x00425360).
// =====================================================================

#include "cursor.h"   // CSoftwareCursorManager (:63) + SetClipWindow (:273)

// ---- macros the real functions below replace in THIS file ----
#ifdef SoftwareCursor_OnFrontBufferChanged
#undef SoftwareCursor_OnFrontBufferChanged
#endif
#ifdef SoftwareCursor_OnBackBufferChanged
#undef SoftwareCursor_OnBackBufferChanged
#endif
#ifdef Win_CreateMainWindow
#undef Win_CreateMainWindow
#endif

// ---- globals not yet defined in this file (names from src/data/globals.h
// where one exists; marked NEW where the slot was unnamed anywhere) ----
#ifndef g_hWnd
#endif
#ifndef g_hInstance
#endif
#ifndef g_ViewportWidth_5749a8
#endif
#ifndef g_ViewportHeight
#endif
#ifndef g_TextureDepthBits
#endif
#ifndef g_Accel3DEnabled
#endif
#ifndef g_WorldId_544e94
#endif
#ifndef g_MissionNumber_574b30
#endif
#ifndef g_FogMode_00566d18
#endif
#ifndef g_dword_574b88
#endif
#ifndef g_pKeyHandler_574a7c
#endif
#ifndef g_pMouseHandler_574b00
#endif
#ifndef g_wCurrentBiomeId
#endif
#ifndef g_lastBlitResult_5b3a50
#endif
#ifndef g_pWorldParam_5fd484
#endif
#ifndef g_pSoftwareCursorManager
#endif
#ifndef g_pSubMenuPopup_5b7590
#endif
#ifndef g_bInMenuUiInput_5b75dc
#endif
#ifndef g_pEncyclopediaScreen
#endif
#ifndef g_pFortYardScreenOld
#endif
#ifndef g_pFileDialog
#endif
#ifndef g_nDrawPage_5b7bd4
#endif
#ifndef g_ScrubStringTable0
#endif
#ifndef g_pMenuTooltipStrings_5ba2e8
#endif
#ifndef g_GameActive_5bb2b0
#endif
#ifndef g_pDirtyTracker_5bbd5c
#endif
#ifndef g_unk_5bc200
#endif
#ifndef g_GameStats_5bc4a8
#endif
#ifndef g_nBlitPage_5bc4d4
#endif
#ifndef g_mainMenuSel_5bd504
#endif
#ifndef g_bSpeaking_5efd7c
#endif
#ifndef g_unk_5fe240
#endif
#ifndef g_unk_5fe364
#endif
#ifndef g_nGameMode3
#endif
#ifndef g_defFilePath_5bbe68
#endif
#ifndef g_forFilePath_5bd970
#endif
// NEW names (slot was unnamed in src/):
#ifndef g_DisplayModeSetting_5ef188
#endif
#ifndef g_DDClipper2_5b7e48
#endif
#ifndef g_pLobbySavedState_5b7e44
#endif
#ifndef g_missionTextTable_5b7e3c
#endif
#ifndef g_pMouseState_5b9cd4
#endif
#ifndef g_stringTable1_5bb550
#endif
#ifndef g_ddEnumFlag_5fe3a4
#endif
#ifndef g_ddEnumDone_574b84
#endif
#ifndef g_DDrawCaps_5b9ce0
#endif
#ifndef g_DDrawHWCaps_5b78e8
#endif
#ifndef g_szFortSearchPath_5b7ee0
#endif

// ---- external callees (RE_FUNC at the original VAs; RET n to be re-read
// against the caller asm during the 0x00424970/0x00425180 checks) ----
#ifndef KeyboardHook_InstallSystemKeyBlocker
#define KeyboardHook_InstallSystemKeyBlocker RE_FUNC(void (__cdecl *)(void), 0x004286d0)
#endif
// 0x00425d80 is REBUILT in this file (I103 chunk 1); the WinMain call site
// below binds directly to the rebuilt body.
int __cdecl Stratosphere_InitCommandLineMultiplayer(void);
#ifndef BlackBackdropWindow_Create
#define BlackBackdropWindow_Create  RE_FUNC(void (__attribute__((fastcall)) *)(HINSTANCE), 0x004287e0) // ECX=hInstance only @0x00424c28
#endif
#ifndef BlackBackdropWindow_ShowFullscreen
#define BlackBackdropWindow_ShowFullscreen RE_FUNC(void (__attribute__((fastcall)) *)(HWND, int), 0x00428880)
#endif
#ifndef BlackBackdropWindow_Hide
#define BlackBackdropWindow_Hide    RE_FUNC(void (__attribute__((fastcall)) *)(HWND), 0x004288e0)
#endif
// 0x00425e70 is REBUILT in this file (I103 chunk 1). Single ECX arg = the
// [0x005fe220] value (WinMain: MOV ECX,[0x5fe220]; CALL 0x00425e70); kept in
// EBX and pushed as the Smacker Init a3 (PUSH EBX 0x00425f93).
void __attribute__((fastcall)) Stratosphere_PlayIntroFMVs(void *this_ptr);
#ifndef Explore_FatalErrorExit
#define Explore_FatalErrorExit      RE_FUNC(void (__attribute__((fastcall)) *)(const char *), 0x004ad770) // fastcall ECX, RET 0 (explore.cpp:3423)
#endif
#ifndef NullSub_00403f60
#define NullSub_00403f60            RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00403f60) // = msound.h:451
#endif
#ifndef CJoystickInput_InitializeDirectInputJoystick
#define CJoystickInput_InitializeDirectInputJoystick RE_FUNC(void (__attribute__((thiscall)) *)(void *, HINSTANCE, HWND), 0x004e3c30) // RET 8 (input.cpp:9)
#endif
#ifndef CTextInputBuffer_ctor
#define CTextInputBuffer_ctor       RE_FUNC(void *(__attribute__((thiscall)) *)(void *, uint16_t, int8_t, int8_t), 0x004e3e80) // RET 0xC (input.h:143)
#endif
#ifndef Menu_LoadBinaryResourceFile
#define Menu_LoadBinaryResourceFile RE_FUNC(void *(__cdecl *)(void), 0x004ef250)
#endif
#ifndef CDirtyRectTracker_Construct
#define CDirtyRectTracker_Construct RE_FUNC(void *(__attribute__((thiscall)) *)(void *, int), 0x004feb80) // RET 4, returns this (font.cpp:874 hook)
#endif
#ifndef ClearByteAtOffset3C
#define ClearByteAtOffset3C         RE_FUNC(void *(__attribute__((thiscall)) *)(void *), 0x004fac00) // RET 0, returns this (screens.cpp:2689 hook)
#endif
#ifndef CreateDirectoryForce
#define CreateDirectoryForce        RE_FUNC(int32_t (__attribute__((fastcall)) *)(const char *), 0x00502030) // image_util.cpp:986 hook
#endif
#ifndef CDaveArchive_ClearDirectoryPointers
#define CDaveArchive_ClearDirectoryPointers RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x005019f0) // image_util.cpp:689 hook, plain RET
#endif
#ifndef SoundInit
#define SoundInit                   RE_FUNC(void *(__attribute__((thiscall)) *)(void *, HWND), 0x0051ed00) // RET 4, returns this (msound.cpp:516)
#endif
#ifndef CRT_srand
#define CRT_srand crt_srand  // M124i bridge (was RE_FUNC at 0x00528390)  // // modelmgr.cpp:84, caller pops
#endif
#ifndef CRT_time
#define CRT_time crt_time  // M124i bridge (was RE_FUNC at 0x00528a30)
#endif
#ifndef CRT_getcwd
#define CRT_getcwd crt_getcwd  // M124i bridge (was RE_FUNC at 0x00528b60)
#endif
#ifndef Explore_InitD3DDefaultMatricesAndStates
// caller 0x004254c5-d7: ECX=[[0x005749b8]+0xda4], then PUSH pDevice([[..]+0xc]),
// PUSH pParam2(vp) is pushed EARLIER @0x004254c2; RET 8 (2 stack args).
// explore.cpp rebuilt the body as stdcall(pDevice, pParam2) and never reads
// ECX, but we reproduce the original ECX store for the still-original case.
#define Explore_InitD3DDefaultMatricesAndStates RE_FUNC(int32_t (__attribute__((fastcall)) *)(void *, void *, void *, void *), 0x004a79c0) // ECX/EDX + 2 stack, RET 8 (review 1126 #36; 004254cd/004254d4)
#endif

// 0x00425180 is called from Win_CreateMainWindow below before its own
// definition; forward-declare with the exact landing convention.
int __attribute__((fastcall)) Stratosphere_InitD3DAndClipper(D3DAppCreateParams *pParams);

#ifdef STRAT_STANDALONE
// 0x0050a170 menu frame step (M128-fix-7): defined below in this file after
// Win_CreateMainWindow; menu.cpp:5006 keeps the same declaration.
void MenuFrameStep_Init(void);
#endif
// M142l-6 (session 573): the two DDEnumCaps callbacks below were standalone-only
// (128-fix-9b); they now have RE_REPLACE_SIG hooks, so the bodies build for BOTH
// engines and the 0x00424760/0x00424870 lifted blocks go away.
// (C++11 identical-typedef redefinition - the typedef above at 7879 sits inside
// that old #ifdef STRAT_STANDALONE block; the two bodies below need it in proxy too.)
typedef HRESULT (__stdcall *D3DAppGetDeviceCapsFn)(void *pDD, void *pCaps1, void *pCaps2);

// 127g-1: the M127d-3 window procedure body Stratosphere_WndProc is published under
// THIS long spelling in src/debug/input_trace.cpp:146; the call site in
// Win_CreateMainWindow below uses the name directly. The short address spelling used
// in the proxy build resolves here to the raw 1998 address, which is not in the exe
// (it lands in the empty .o_resv section).
extern "C" void *const strat_re_callee_0x00425900;

// 0x00424760 (128-fix-9b): DDEnumCallbackA passed at 0x00424c6d (fullscreen
// path) and 0x00424c7b (always) below with ctx = the bss pair 0x00574b9c /
// 0x00574b98. Handles ONLY guid == NULL (JNZ 0x00424852). DirectDrawCreate
// (NULL) into frame [ESP+8]; hr tested with JL (0x00424783 - only a NEGATIVE
// hr aborts, unlike the 0x00420430 pair). QI IDirectDraw2 into frame [ESP+4];
// hr < 0 (0x0042479c TEST / 0x004247a2 JGE) -> Release(dd1), return 1.
// dd1 is then released at 0x004247b9 on every surviving path. Two 0x16c-byte
// caps blocks at frame [ESP+0xc]/[ESP+0x178], dwSize 0x16c stored at
// 0x004247e3/0x004247e7, GetDeviceCaps(dd2, c1, c2) @0x004247fe; hr < 0 ->
// Release(dd2), return 1; else 0x0042481e ALSO Releases dd2 (this callback
// stores no interface), then u = caps1[1] & 1 (0x00424824-4832): if ctx != 0
// *ctx = u (0x00424832-4836), and if u != 0 g_ddEnumFlag_5fe3a4 = 1
// (0x0042483c) with return 0 (STOPS the enumeration); u == 0 returns 1.
static BOOL __stdcall D3DApp_DDEnumCapsCallbackSys_00424760(LPGUID lpGuid, LPSTR pDriver, LPSTR pDevice, LPVOID lpContext)
{
    (void)pDriver; (void)pDevice;
    if (lpGuid != NULL) return TRUE;                     // 0x0042476d JNZ -> LAB_00424852
    void *pDD1 = NULL;                                   // frame [ESP+8]
    if (DDraw_DirectDrawCreate(NULL, (LPDIRECTDRAW *)&pDD1, NULL) < 0) // 0x0042477c-4783 (JL only)
        return TRUE;
    void *pDD2 = NULL;                                   // frame [ESP+4]
    HRESULT hrQi = ((ComQueryInterfaceFn)(*(void ***)pDD1)[0])(pDD1, g_IID_IDirectDraw2, &pDD2); // 0x00424789-479a
    if (hrQi < 0) {                                      // 0x0042479c/0x004247a2 (JGE skips)
        ((IUnknown *)pDD1)->Release();                   // 0x004247a4-47a7
        return TRUE;                                     // 0x004247aa
    }
    ((IUnknown *)pDD1)->Release();                       // 0x004247b9-47bc
    uint32_t caps1[0x5b], caps2[0x5b];                   // frame [ESP+0xc]/[ESP+0x178]
    memset(caps1, 0, sizeof caps1);                      // 0x004247bf-47cf
    memset(caps2, 0, sizeof caps2);                      // 0x004247d1-47dd
    caps1[0] = 0x16c; caps2[0] = 0x16c;                  // 0x004247e3 / 0x004247e7
    if (((D3DAppGetDeviceCapsFn)(*(void ***)pDD2)[11])(pDD2, caps1, caps2) < 0) { // 0x004247fe-4807
        ((IUnknown *)pDD2)->Release();                   // 0x00424809-480c
        return TRUE;                                     // 0x0042480f
    }
    ((IUnknown *)pDD2)->Release();                       // 0x0042481e-4821
    uint32_t uFlag = caps1[1] & 1u;                      // 0x00424824-4832 (caps1 dword +4, AND 1)
    if (lpContext != NULL) *(uint32_t *)lpContext = uFlag; // 0x00424832-4836
    if (uFlag != 0) {                                    // 0x00424838-483a
        g_ddEnumFlag_5fe3a4 = 1;                         // 0x0042483c
        return FALSE;                                    // 0x00424846 -> stops the enumeration
    }
    return TRUE;                                         // LAB_00424852
}
RE_REPLACE_SIG(0x00424760, D3DApp_DDEnumCapsCallbackSys_00424760, "d3dapp.cpp", "8b44240481");

// 0x00424870 (128-fix-9b): the fullscreen-path twin at 0x00424c55 (ctx
// 0x00574b9c). Same shape as 0x00424760 with the polarity flipped: JZ
// 0x00424961 -> handles ONLY the guid != NULL (hardware) entries, and
// DirectDrawCreate receives the GUID (PUSH EAX @0x0042488a). GetDeviceCaps
// @0x0042490d; dd1 Release 0x004248b3/0x004248c8, dd2 Release 0x00424918 /
// 0x0042492d; caps bit test 0x00424933-4947: *ctx (frame slot [ESP+0x2f4]) =
// caps1[1]&1, g_ddEnumFlag_5fe3a4 = 1 and return 0 (stop) iff the bit is set.
static BOOL __stdcall D3DApp_DDEnumCapsCallbackHw_00424870(LPGUID lpGuid, LPSTR pDriver, LPSTR pDevice, LPVOID lpContext)
{
    (void)pDriver; (void)pDevice;
    if (lpGuid == NULL) return TRUE;                     // 0x0042487d JZ -> LAB_00424961
    void *pDD1 = NULL;                                   // frame [ESP+8]
    if (DDraw_DirectDrawCreate(lpGuid, (LPDIRECTDRAW *)&pDD1, NULL) < 0) // 0x00424883-4892 (JL only)
        return TRUE;
    void *pDD2 = NULL;                                   // frame [ESP+4]
    HRESULT hrQi = ((ComQueryInterfaceFn)(*(void ***)pDD1)[0])(pDD1, g_IID_IDirectDraw2, &pDD2); // 0x00424898-48a9
    if (hrQi < 0) {                                      // 0x004248ab/0x004248b1 (JGE skips)
        ((IUnknown *)pDD1)->Release();                   // 0x004248b3-48b6
        return TRUE;                                     // 0x004248b9
    }
    ((IUnknown *)pDD1)->Release();                       // 0x004248c8-48cb
    uint32_t caps1[0x5b], caps2[0x5b];                   // frame [ESP+0xc]/[ESP+0x178]
    memset(caps1, 0, sizeof caps1);                      // 0x004248ce-48de
    memset(caps2, 0, sizeof caps2);                      // 0x004248e0-48ec
    caps1[0] = 0x16c; caps2[0] = 0x16c;                  // 0x004248fe / 0x00424902 (after the first PUSH)
    if (((D3DAppGetDeviceCapsFn)(*(void ***)pDD2)[11])(pDD2, caps1, caps2) < 0) { // 0x0042490d-4916
        ((IUnknown *)pDD2)->Release();                   // 0x00424918-491b
        return TRUE;                                     // 0x0042491e
    }
    ((IUnknown *)pDD2)->Release();                       // 0x0042492d-4930
    uint32_t uFlag = caps1[1] & 1u;                      // 0x00424933-4941
    if (lpContext != NULL) *(uint32_t *)lpContext = uFlag; // 0x00424941-4945
    if (uFlag != 0) {                                    // 0x00424947-4949
        g_ddEnumFlag_5fe3a4 = 1;                         // 0x0042494b
        return FALSE;                                    // 0x00424955 -> stops the enumeration
    }
    return TRUE;                                         // LAB_00424961
}
RE_REPLACE_SIG(0x00424870, D3DApp_DDEnumCapsCallbackHw_00424870, "d3dapp.cpp", "8b44240481");

// ---------------------------------------------------------------------
// 0x00424970: __fastcall(HINSTANCE ECX, LPSTR lpCmdLine EDX), RET 0
// (WinMain call @0x00424549-57). Canonical name per RE_NOTES:18507.
// ---------------------------------------------------------------------
int __attribute__((fastcall)) Win_CreateMainWindow(HINSTANCE hInstance, LPSTR lpCmdLine)
{
    // asm-checked IN FULL 0x00424970..0x004250f0 (session 523): ECX=hInstance
    // (-> ESI); EDX=lpCmdLine is passed by WinMain but NEVER read here.
    (void)lpCmdLine;

    g_hWnd = NULL;                                   // 0x00424973
    g_hInstance = NULL;
    g_AppShouldExit = 0;                             // 0x00574998

    memset(((void *)(uintptr_t)&g_SkyGroundBltFx), 0, 0x19 * sizeof(uint32_t)); // 0x00424984 (25 dwords)

    // 0x00424995..0x00424ad7: 17 DaveArchive blocks of 0x13E bytes (REP STOSD
    // 0x4f + STOSW), interleaved with the scalar clears below in this order.
    memset(g_daveArchive_5b9b80, 0, 318);
    memset(g_daveArchive_5b9a40, 0, 318);
    g_n_5749b8 = 0;             // ppInfoOut slot (0x00422260 fills it)
    memset(g_p_5b7a90, 0, 318);
    g_pMouseHandler_574b00 = NULL;                   // 0x004249ed
    memset((void *)(uintptr_t)g_pMenuArchive_5b8870, 0, 318);
    g_pKeyHandler_574a7c = NULL;                     // 0x004249d7
    memset((void *)(uintptr_t)ARCHIVE_5ba198, 0, 318);
    *(uint32_t *)g_hGameMusicB_5b7a60 = 0;           // globals.h body is the SLOT ADDRESS; clear CONTENTS
    memset((void *)(uintptr_t)g_pMenuBgArchive_5b8728, 0, 318);
    *(uint32_t *)g_hGameMusicA_5bb408 = 0;           // globals.h body is the SLOT ADDRESS; clear CONTENTS
    memset(g_chronicleArchive, 0, 318);
    *g_hMenuMusic_5bc1f0 = NULL;                     // 0x005bc1f0
    memset(g_daveArchive, 0, 318);
    g_SkyGroundBltFx.dwSize = 100;                   // DDBLTFX dwSize at [0x005be008] (0x64)
    memset(kSetupScreenArchive, 0, 318);
    memset(g_unitArt1Archive, 0, 318);
    memset(g_unitArt2Archive, 0, 318);
    memset(g_libraryArchive, 0, 318);
    g_hInstance = hInstance;
    memset(kStatsScreenArchive, 0, 318);
    memset((void *)(uintptr_t)g_pMenuButtonArchive_5b85e0, 0, 318);
    memset(g_yardArchive, 0, 318);
    memset(g_yardMetersArchive, 0, 318);
    memset(g_chronicleImageArchive, 0, 318);

    if (g_bClipCursorEnabled != 0) {                 // 0x00424ad9
        KeyboardHook_InstallSystemKeyBlocker();
    }
    if (Stratosphere_InitCommandLineMultiplayer() == 0) { // 0x00424ae6
        return 0;
    }
    if (g_bClipCursorEnabled != 0) {                 // 0x00424af6
        SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);
    }
    Cursor_Hide();

    WNDCLASSA wc;                                    // 0x00424b15
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS; // 0xb
#ifdef STRAT_STANDALONE
    // 127g-1: the exe contains no 1998 code at 0x00425900, so register the rebuilt
    // window procedure (the pointer above, published by src/debug/input_trace.cpp).
    wc.lpfnWndProc = (WNDPROC)strat_re_callee_0x00425900;
#else
    wc.lpfnWndProc = RE_FUNC(WNDPROC, 0x425900); // original window proc (0x00425900; in the
    // proxy build the 1998 WndProc body is still in strat.exe at that address)
#endif
    wc.cbClsExtra = 0;
    wc.cbWndExtra = 0;
    wc.hInstance = hInstance;
    wc.hIcon = LoadIconA(Strat_GetResourceModule(hInstance), (LPCSTR)(uintptr_t)0x0054533c);
    wc.hCursor = NULL;
    wc.hbrBackground = (HBRUSH)(uintptr_t)GetStockObject(BLACK_BRUSH);
    wc.lpszMenuName = NULL;
    wc.lpszClassName = (LPCSTR)(uintptr_t)0x0054532c; // "StratWinClass"
    if (RegisterClassA(&wc) == 0) {
        return 0;
    }

    RECT rc;                                         // 0x00424b76
    SetRect(&rc, 0, 0, g_ViewportWidth_5749a8, g_ViewportHeight);
    AdjustWindowRectEx(&rc, WS_VISIBLE | WS_POPUP, FALSE, 0); // style 0x90000000
    HWND hWnd = CreateWindowExA(0, (LPCSTR)(uintptr_t)0x0054532c,
                                (LPCSTR)(uintptr_t)0x0054531c, // "Stratosphere"
                                WS_VISIBLE | WS_POPUP, 0, 0,
                                rc.right - rc.left, rc.bottom - rc.top,
                                NULL, NULL, hInstance, NULL);
    g_hWnd = hWnd;
    if (hWnd == NULL) {
        Stratosphere_FatalErrorBox(kStr_545304);
        return 0;
    }

    SetWindowTextA(hWnd, (LPCSTR)(uintptr_t)0x0054531c); // 0x00424bf3
    ShowWindow(hWnd, SW_SHOWNORMAL);
    UpdateWindow(hWnd);
    g_pD3DApp_5b89c0 = hWnd;                        // 0x00424c22 MOV [0x005b89c0],hWnd
    BlackBackdropWindow_Create(hInstance);           // 0x00424c28 ECX=hInstance only
    BlackBackdropWindow_ShowFullscreen(hWnd, g_FullscreenFlag);
    CJoystickInput_InitializeDirectInputJoystick(((void *)(uintptr_t)&g_JoystickInputObj), hInstance, hWnd);

    g_ddEnumFlag_5fe3a4 = 0;                         // 0x00424c50
    if (g_FullscreenFlag != 0) {
        DDraw_DirectDrawEnumerateA(CB_DDENUMCAPSHW_00424870, (LPVOID)(uintptr_t)0x00574b9c);
    }
    DDraw_DirectDrawEnumerateA(CB_DDENUMCAPSSYS_00424760, (LPVOID)(uintptr_t)0x00574b98);
    g_ddEnumDone_574b84 = 1;
    Sleep(800);

    D3DAppCreateParams params;                       // 0x00424c92 (640x480x16 default path)
    params.mode_type = 0;
    params.width = 640;
    params.height = 480;
    params.bpp = 16;
    params.use_saved_mode = g_FullscreenFlag;        // +0x10 <- 0x00544e8c
    params.allow_hw = g_Accel3DEnabled;              // +0x14 <- 0x00574b74
    D3DApp_DDrawCreate((int *)&params);              // real fn :7543 (0x004205f0)

    Cursor_Hide();
    Stratosphere_PlayIntroFMVs((IDirectDraw *)(g_pUnk5fe220));
    Cursor_Hide();

    if (Stratosphere_InitD3DAndClipper(&params) == 0) {  // 0x00424cdf
        Stratosphere_FatalErrorBox(kStr_5452f0); // "D3D Init failed.\n"
        BlackBackdropWindow_Hide(g_pD3DApp_5b89c0);
        App_Shutdown();                              // 0x00425b00 (never returns)
    }
    BlackBackdropWindow_Hide(g_pD3DApp_5b89c0);
    Cursor_Hide();

    // review 1126 #1 (asm 00424d19-23 read this session: MOV EAX,0x16c; MOV [0x005b9ce0],EAX;
    // MOV [0x005b78e8],EAX): the blocks are DDCAPS_DX5. DDCAPS is the version-dependent
    // typedef (DX3/DX5/DX6/DX7 by DIRECTDRAW_VERSION), so sizeof(DDCAPS) was not 0x16c.
    static_assert(sizeof(DDCAPS_DX5) == 0x16c, "DDCAPS_DX5 size vs the 0x16c dwSize at 00424d19");
    g_DDrawCaps_5b9ce0.dwSize = sizeof(DDCAPS_DX5);   // 0x16c, 0x00424d19
    g_DDrawHWCaps_5b78e8.dwSize = sizeof(DDCAPS_DX5);
    ((IDirectDraw2 *)(g_pSfcFactory_5fe224))->GetCaps((LPDDCAPS)(uintptr_t)0x005b9ce0,   // driver caps, PUSH 0x5b9ce0 at 00424d32
                                                      (LPDDCAPS)(uintptr_t)0x005b78e8);  // hel caps, PUSH 0x5b78e8 at 00424d2d

    void *pSound = Mem_Alloc(0x8a8);                 // 0x00424d3d
    // pre-existing macros in this file: SoundInit takes/returns SoundManager*
    // and g_SoundMgr_5b78c8 is a SoundManager* slot.
    SoundManager *pSoundMgr = (pSound != NULL)
        ? (SoundManager *)SoundInit((SoundManager *)pSound, g_pD3DApp_5b89c0)
        : NULL;
    g_SoundMgr_5b78c8 = pSoundMgr;

    g_nBlitPage_5bc4d4 = 0;                          // 0x00424d69
    g_unk_5bc200 = NULL;
    g_nDrawPage_5b7bd4 = (g_unk_5fe240 != 0 && g_unk_5fe364 != 0) ? 2 : 1;  // 0x00424d69-8e CMP EAX,EBX(0)

    // 0x00424d95: the 17 archives again, same order minus the scalars
    CDaveArchive_ClearDirectoryPointers(g_daveArchive_5b9b80);
    CDaveArchive_ClearDirectoryPointers(g_daveArchive_5b9a40);
    CDaveArchive_ClearDirectoryPointers((void *)(uintptr_t)g_pMenuBgArchive_5b8728);
    CDaveArchive_ClearDirectoryPointers(g_chronicleArchive);
    CDaveArchive_ClearDirectoryPointers((void *)(uintptr_t)g_pMenuArchive_5b8870);
    CDaveArchive_ClearDirectoryPointers((void *)(uintptr_t)g_pMenuButtonArchive_5b85e0);
    CDaveArchive_ClearDirectoryPointers(g_yardArchive);
    CDaveArchive_ClearDirectoryPointers(g_yardMetersArchive);
    CDaveArchive_ClearDirectoryPointers((void *)(uintptr_t)ARCHIVE_5ba198);
    CDaveArchive_ClearDirectoryPointers(kStatsScreenArchive);
    CDaveArchive_ClearDirectoryPointers(g_unitArt1Archive);
    CDaveArchive_ClearDirectoryPointers(g_unitArt2Archive);
    CDaveArchive_ClearDirectoryPointers(g_libraryArchive);
    CDaveArchive_ClearDirectoryPointers(kSetupScreenArchive);
    CDaveArchive_ClearDirectoryPointers(g_daveArchive);

    g_pEncyclopediaScreen = NULL;                    // 0x00424e2b
    g_pFileDialog = NULL;
    g_pSubMenuPopup_5b7590 = NULL;
    g_GameStats_5bc4a8 = NULL;
    g_pModalDialog_5b9a18 = NULL;            // prep: g_pObj_5b9a18 (unnamed)
    g_GameActive_5bb2b0 = 1;

    void *menuData = Menu_LoadBinaryResourceFile();  // 0x00424e3f
    if (menuData == NULL) {
        Explore_FatalErrorExit(kStr_5452d0);
    }
    MenuScript_ParseMenuPagesAndWidgets((int32_t *)menuData); // menu_widgets.h:567 (0x004ef300)
    Mem_Free(menuData);

    g_ScrubStringTable0 = LoadStringTableResource(0);          // 0x00424e78 (menu_widgets.h:650)
    g_stringTable1_5bb550 = (void *)LoadStringTableResource(1);
    g_missionTextTable_5b7e3c = LoadStringTableResource(2);
    g_pMenuTooltipStrings_5ba2e8 = LoadStringTableResource(3);

    void *drt = Mem_Alloc(0x10);                     // 0x00424eb1
    g_pDirtyTracker_5bbd5c = (drt != NULL) ? CDirtyRectTracker_Construct(drt, 0x14) : NULL;
    void *tib = Mem_Alloc(0x1c);
    g_pMouseState_5b9cd4 = (tib != NULL) ? (uint8_t *)CTextInputBuffer_ctor(tib, 0x100, 0x20, 0x7e) : NULL;
    void *lobby = Mem_Alloc(0x1a78);
    g_pLobbySavedState_5b7e44 = (lobby != NULL)
        ? (void *)CMultiplayerLobbySavedState_Clear((CMultiplayerLobbySavedState *)lobby) : NULL;
    void *c3c = Mem_Alloc(0x40);
    g_pFortYardScreenOld = (c3c != NULL) ? ClearByteAtOffset3C(c3c) : NULL;

    CreateDirectoryForce(kStr_5452c8); // 0x00424f47 (4 paths)
    CreateDirectoryForce(kStr_5452b8);
    CreateDirectoryForce(kStr_5452a8);
    CreateDirectoryForce(kStr_54529c);

    CRT_getcwd(g_defFilePath_5bbe68, 260);           // 0x00424f6f
    strcat(g_defFilePath_5bbe68, kStr_545290);
    CRT_getcwd(g_forFilePath_5bd970, 260);
    strcat(g_forFilePath_5bd970, kStr_545280);
    CRT_getcwd(g_szFortSearchPath_5b7ee0, 260);
    strcat(g_szFortSearchPath_5b7ee0, kStrBackslash_54527c);

    long t = CRT_time(NULL);                         // 0x0042500f PUSH 0 / 0x0042502d CALL 0x00528a30
    CRT_srand((uint32_t)t);                          // 0x00425036 CALL 0x00528390, caller pops

    int16_t bIndex = g_wCurrentBiomeId;              // 0x0042503b
    if (bIndex != -1) {
        int32_t off = (int32_t)bIndex * 0x18;
        g_WorldId_544e94 = RE_GLOBAL(int32_t, 0x0056d678 + off);
        g_MissionNumber_574b30 = RE_GLOBAL(int32_t, 0x0056d67c + off);
    }

    g_nGameMode3 = 3;                                // 0x0042506b
    CRegistryKey regKey;
    Hook_RegCreateKey(&regKey, SZ_SUBKEY_PATH, HKEY_LOCAL_MACHINE);
    DWORD showTutorial = 0;
    if (CRegistryKey_QueryValue(&regKey, SZ_SHOW_TUTMENU, 4, &showTutorial, sizeof(DWORD)) == 0) {
        g_bSpeaking_5efd7c = 1;
    } else {
        g_bSpeaking_5efd7c = (showTutorial != 0) ? 1 : 0;
    }
    CRegistryKey_Close(&regKey);

#ifdef STRAT_STANDALONE
    g_frameHandler_5b89b0 = (g_bInMenuUiInput_5b75dc != 0)
        ? (void *)&MenuFrameStep_Init                // menu frame step (body below, M128-fix-7)
        : RE_FUNC(void *, 0x004260a0);               // game frame step
#else
    g_frameHandler_5b89b0 = (g_bInMenuUiInput_5b75dc != 0)
        ? RE_FUNC(void *, 0x0050a170)                // menu frame step
        : RE_FUNC(void *, 0x004260a0);               // game frame step
#endif

    g_mainMenuSel_5bd504 = 0;
    return 1;
}
RE_REPLACE_SIG(0x00424970, Win_CreateMainWindow, "d3dapp.cpp", "83ec5c33c0");

#ifdef STRAT_STANDALONE
// Forward decls for functions defined later in this file (their bodies/prototypes
// are below; the standalone build must see them before this body).
struct WindowSizeConfig;
void __attribute__((fastcall)) D3DApp_ApplyWindowStyle(WindowSizeConfig *pCfg);
int __attribute__((fastcall)) Stratosphere_SetAppActiveFlag1(uintptr_t value);
int __attribute__((fastcall)) Stratosphere_SetAppActiveFlag2(uintptr_t flag);
void __attribute__((fastcall)) Stratosphere_BuildDisplayConfig(D3DAppCreateParams *pOut, int useDefault);
void __cdecl CFortress_RebuildGeometryAndPhysics(void);       // defined at 0x0042a7b0 below

// =====================================================================
// M128-fix-7 (session 316): 0x0050a170..0x0050a9ad MenuFrameStep_Init
// (the g_frameHandler_5b89b0 menu-frame step Win_CreateMainWindow :10941
// installs when g_bInMenuUiInput_5b75dc != 0). LAB_ block: check_hooks
// rule (a) forbids a hook at the VA, so only the standalone exe compiles
// this body; the proxy keeps the original code (A/B). Read IN FULL from
// asm THIS session: asm.py dumps 0x0050a170/0x0050a3d5/0x0050a62d/0x0050a873/
// 0x0050a951 + Ghidra read_memory of the IAT thunk [0x0060054c] (= OpenFile,
// hint 0x1af) and the string 0x005f0000. cdecl(void), no stack args, RET at
// 0x0050a9ad. Frame: SUB ESP,0x2b0; PUSH EBX/ESI/EDI; ESI=1 (0050a179),
// EDI=0 (0050a17e); EBX set to 0x280 at 0050a1d9 (BX later stored as the
// screen width; BL = 0x80 stored as the game mode at 0050a995).
// Locals (E = entry ESP): search-path list {0x00559d00, 0x00559cf8, 0} at
// E-0x2b0..E-0x2a7 (0050a186..96), D3DAppCreateParams at E-0x2a0 (0050a182
// LEA ECX,[ESP+0x1c] -> Stratosphere_BuildDisplayConfig(&params, 1)), asset
// path buffer E-0x288..E-0x261 (0x28 B), FMV path buffer E-0x100..E-0x187
// (0x88 B), OFSTRUCT at E-0x188 with cBytes=0x88 (0050a2ff).
// =====================================================================
#ifndef File_ResolveAssetPath
#define File_ResolveAssetPath RE_FUNC(void (__attribute__((fastcall)) *)(char *out_path, \
        const char *name, const void *search_paths, const void *extensions), 0x004d3f90) // RET 8 (dialogs.cpp:102)
#endif
#ifndef CDaveArchive_OpenAndReadDirectory
#define CDaveArchive_OpenAndReadDirectory RE_FUNC(void (__attribute__((fastcall)) *)(const char *path, \
        void *archiveSlot), 0x004fd830) // ECX=path EDX=archive (explore.cpp:4420)
#endif
#ifndef CursorGallery_Construct
#define CursorGallery_Construct RE_FUNC(void *(__attribute__((thiscall)) *)(void *, int), 0x004e6e40) // RET 4
#endif
#ifndef CursorGallery_LoadAnimatedCursorSlot
#define CursorGallery_LoadAnimatedCursorSlot RE_FUNC(void (__attribute__((thiscall)) *)(void *, int, \
        void *, int, int, int, int), 0x004e6fa0) // RET 0x18 (explore.cpp:4406)
#endif
#ifndef CursorGallery_SetCursorStyle
#define CursorGallery_SetCursorStyle RE_FUNC(void (__attribute__((thiscall)) *)(void *, int), 0x004e7030) // RET 4
#endif
#ifndef MenuEngine_Construct
#define MenuEngine_Construct RE_FUNC(void *(__attribute__((thiscall)) *)(void *), 0x004e9dd0)
#endif
#ifndef OptionsMenuState_Constructor
#define OptionsMenuState_Constructor RE_FUNC(void *(__attribute__((thiscall)) *)(void *), 0x004f40a0)
#endif
#ifndef CTacticalMapScreen_Construct
#define CTacticalMapScreen_Construct RE_FUNC(void *(__attribute__((thiscall)) *)(void *), 0x0050c300)
#endif
#ifndef CFontManager_Construct
#define CFontManager_Construct RE_FUNC(void *(__attribute__((thiscall)) *)(void *), 0x004ff0c0) // returns self (st_font:102)
#endif
#ifndef CFontManager_SelectAndLoadFont
#define CFontManager_SelectAndLoadFont RE_FUNC(uint8_t (__attribute__((thiscall)) *)(void *, uint8_t), \
        0x004ff140) // RET 4 (dialogs.cpp:110)
#endif
#ifndef CMainMenuBackground_Construct
#define CMainMenuBackground_Construct RE_FUNC(void *(__attribute__((thiscall)) *)(void *), 0x00508ea0) // menu.cpp:5558
#endif
#ifndef CMainMenuButton_Construct
#define CMainMenuButton_Construct RE_FUNC(void *(__attribute__((thiscall)) *)(void *), 0x00509610) // st_menu.cpp:301
#endif
#ifndef InitMainMenuButtons
#define InitMainMenuButtons RE_FUNC(void (__cdecl *)(void), 0x00509a50)
#endif
#ifndef PlayCampaignMissionFMV
#define PlayCampaignMissionFMV RE_FUNC(void (__cdecl *)(void), 0x0050b030)
#endif
#ifndef ConvertColor1555ToNative16Bit
#define ConvertColor1555ToNative16Bit RE_FUNC(uint32_t (__attribute__((fastcall)) *)(uint32_t), \
        0x00500d80) // ECX=colour1555 -> AX (dialogs.cpp:767)
#endif
#ifndef WindGrid_RebuildFromWindObjects
#define WindGrid_RebuildFromWindObjects RE_FUNC(void (__cdecl *)(void), 0x0045c4e0) // world.cpp:2475
#endif
#ifndef SoundBankLoad
#define SoundBankLoad RE_FUNC(int (__attribute__((thiscall)) *)(void *, const char *), 0x00521200) // RET 4
#endif
#ifndef SoundStreamCreate
#define SoundStreamCreate RE_FUNC(int (__attribute__((thiscall)) *)(void *, const char *, void **), \
        0x00521810) // msound.cpp:1831
#endif
#ifndef Sound_SetVolume
#define Sound_SetVolume RE_FUNC(int (__attribute__((thiscall)) *)(void *, void *, int), 0x00520cb0) // menu.cpp:2042
#endif
#ifndef Sound_Play
#define Sound_Play RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *, int), 0x005208a0) // msound.cpp:216
#endif
#ifndef Sound_Pause
#define Sound_Pause RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *), 0x00520930) // menu.cpp:2038
#endif
#ifndef CTextInputBuffer_Clear
#define CTextInputBuffer_Clear RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004e3f40) // input.cpp:413 RET 0
#endif
// Run-length of the low set-bit run of a DDPIXELFORMAT mask (0050a42b..0x0050a44d:
// skip trailing 0 bits, then count set bits; mask == 0 stores 0).
static uint8_t mask_run_len(uint32_t m)
{
    if (m == 0)
        return 0;
    while ((m & 1) == 0)
        m >>= 1;
    uint8_t n = 0;
    while (m & 1) {
        m >>= 1;
        ++n;
    }
    return n;
}

// ===========================================================================
// 0x0050ad30  MenuFrameStep_Run (142l-4, session 570): the STEADY menu frame
// handler (0x0050a170 = MenuFrameStep_Init installs THIS at 0050a99c into
// g_frameHandler_5b89b0). Body read IN FULL from asm this session (asm.py
// 0x0050ad30: 521 B, block 0050ad30..0x0050af39, plain RET at 0x0050aeb6,
// tail-JMP 0x0050af34). cdecl(void). Flow: SetCursor(NULL) (PUSH 0;
// CALL [0x006006dc] = SetCursor per RE_NOTES:4701); return if
// g_GameActive_5bb2b0 == 0 (0050ad38-3f); restore the software cursor over the
// back buffer (0050ad45-51); switch (g_mainMenuSel_5bd504) through the jump
// table at 0x0050af3c (14 dwords read via Ghidra read_memory THIS session:
// [3]=[4]=[5]=0x0050ae93 = the common tail; JA >0xd same tail); tail: re-read
// g_GameActive, sel==5 -> install 0x0050a9b0 as the NEXT frame handler and
// game mode 6 (0050aea5-b0: 0x0050a9b0 is LIVE, reached only through this
// store - the "refs 0" claim of docs/lifted_code_audit.md misses the
// immediate); else modal-dialog update, and unless sel==0x0a the cursor/flip/
// keyboard/mouse steps (with g_GameActive re-tested after each - callees may
// flip it), then fall into (or jump for sel==0x0a to) the sound tail:
// SoundFlushQueues + re-read + TAILCALL SoundAccumFlush (0050af23-39).
// The 0050af29/af2e pair re-reads g_SoundMgr_5b78c8 between the two calls.
// case 6 keeps the original quirk: if the 0x3c0 allocation fails the mission-
// briefing call STILL runs with ECX = 0 (0050add7-df falls through to 0050adde).
// case 9 mirrors the unconditional g_mainMenuSel=1 store at 0050ae2f (between
// TEST and JNZ), the 16-bit INC word at 0050ae1c, and the +0x22 byte set on the
// chronicle object (field store through void*, layout owned by screens.cpp).
// FM_FrameSnapshot's EDX slot: 0x004e1580 writes EDX in its FIRST instruction
// (strat_all.asm 291585, read this session), so the 1998 register residue is
// dead; 0 is passed.
// ===========================================================================
#ifndef UpdateMainMenuLoop
#define UpdateMainMenuLoop RE_FUNC(void (__attribute__((cdecl)) *)(void), 0x00509850) // menu.cpp:7716
#endif
#ifndef CChronicleScreen_UpdateAndRender
#define CChronicleScreen_UpdateAndRender RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004fb150) // screens.cpp:3222, RET 0
#endif
#ifndef MenuEngine_UpdateAndRender
#define MenuEngine_UpdateAndRender RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004e9550) // menu.cpp:4013
#endif
#ifndef CTacticalMapScreen_UpdateAndRenderMissionBriefing
#define CTacticalMapScreen_UpdateAndRenderMissionBriefing RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x0050d7b0) // tacmap.cpp:1606
#endif
#ifndef CGameStatsScreen_TickAndRender
#define CGameStatsScreen_TickAndRender RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x005195f0) // stats.cpp:384
#endif
#ifndef CEncyclopediaScreen_UpdateAndRender
#define CEncyclopediaScreen_UpdateAndRender RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004f9390) // screens.cpp:2141
#endif
#ifndef CChronicleScreen_Ctor
#define CChronicleScreen_Ctor RE_FUNC(void *(__attribute__((thiscall)) *)(void *), 0x004fadb0) // screens.cpp:3173, RET 0, returns this
#endif
#ifndef CMultiplayerSetupScreen_UpdateAndRender
#define CMultiplayerSetupScreen_UpdateAndRender RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00510cb0) // mpsetup.cpp:558
#endif
#ifndef CFileDialogScreen_UpdateAndRender
#define CFileDialogScreen_UpdateAndRender RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x005059a0) // menu.cpp:8140
#endif
#ifndef CSubMenuPopup_UpdateAndRender
#define CSubMenuPopup_UpdateAndRender RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x0050b6a0) // tacmap.cpp:315
#endif
#ifndef UpdateAndRenderActiveModalDialog
#define UpdateAndRenderActiveModalDialog RE_FUNC(void (__attribute__((cdecl)) *)(void), 0x004fd490) // dialogs.cpp:502
#endif
#ifndef SoundFlushQueues
#define SoundFlushQueues RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x005227b0) // msound.cpp:2297
#endif
#ifndef SoundAccumFlush
#define SoundAccumFlush RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00522a30) // msound.cpp:2270
#endif
#ifndef CursorGallery_RestoreCursorBackground
#define CursorGallery_RestoreCursorBackground RE_FUNC(void (__attribute__((thiscall)) *)(void *gallery, void *surface), 0x004e7310) // menu.cpp:1678, RET 4
#endif
#ifndef CursorGallery_RenderSoftwareCursorAt
#define CursorGallery_RenderSoftwareCursorAt RE_FUNC(void (__attribute__((thiscall)) *)(void *gallery, void *surface, int16_t x, int16_t y), 0x004e7130) // menu.cpp:1602, RET 0xc
#endif

void MenuFrameStep_Run(void)
{
    SetCursor(NULL);                                       // 0050ad30-32 PUSH 0; CALL [0x006006dc]
    if (g_GameActive_5bb2b0 == 0)                          // 0050ad38-3f
        return;                                            // JZ 0x0050aeb6 (RET)
    CursorGallery_RestoreCursorBackground(g_pCursorGallery_5b78dc,
                                          g_pBackBuffer_5fe230); // 0050ad45-51 (ECX + PUSH surf)
    switch (g_mainMenuSel_5bd504) {                        // 0050ad56-64 (JA > 0xd -> tail; table 0x0050af3c)
    case 0:
        UpdateMainMenuLoop();                              // 0050ad6b (caseD_0)
        break;                                             // 0050ad70 JMP tail
    case 1:
        if (g_pChronicle_5bb3f8 != NULL)                   // 0050ad75-7d
            CChronicleScreen_UpdateAndRender(g_pChronicle_5bb3f8); // 0050ad83
        break;
    case 2:
        if (g_pMenuEngine_5bda78 != NULL)                  // 0050ad8d-95
            MenuEngine_UpdateAndRender(g_pMenuEngine_5bda78); // 0050ad9b
        break;
    case 3: case 4: case 5:                                // table -> 0x0050ae93 (tail, no arm)
        break;
    case 6: {
        void *terrain = g_pWorldTerrain_5bc1f8;            // 0050ada5
        if (terrain == NULL) {                             // 0050adaa JNZ keeps
            terrain = Mem_Alloc(0x3c0);                    // 0050adae-b8 (PUSH 0x3c0; CALL 0x00523420; ADD ESP,4)
            if (terrain == NULL) {                         // 0050adbb-bd JZ 0x0050add7
                g_pWorldTerrain_5bc1f8 = NULL;             // 0050add7-d9 (XOR/store)
                // falls through: LAB_0050adde calls WITH ECX = EAX = 0 (quirk)
            } else {
                void *con = CTacticalMapScreen_Construct(terrain); // 0050adbf-c1 (ECX = mem)
                g_pWorldTerrain_5bc1f8 = con;              // 0050adc6-8 ECX=EAX, store EAX (ctor returns this)
                CTacticalMapScreen_UpdateAndRenderMissionBriefing(con); // 0050adcd
                break;                                     // 0050add2 JMP tail
            }
        }
        CTacticalMapScreen_UpdateAndRenderMissionBriefing(terrain); // 0050adde-e0 (NULL when alloc failed)
        break;                                             // 0050ade5 JMP tail
    }
    case 7:
        if (g_GameStats_5bc4a8 != NULL)                    // 0050adea-f2
            CGameStatsScreen_TickAndRender(g_GameStats_5bc4a8); // 0050adf8
        break;
    case 8:
        if (g_pEncyclopediaScreen != NULL)                 // 0050ae02-0a
            CEncyclopediaScreen_UpdateAndRender(g_pEncyclopediaScreen); // 0050ae10
        break;
    case 9: {
        void *chron = g_pChronicle_5bb3f8;                 // 0050ae17
        g_wCurrentBiomeId = (int16_t)(g_wCurrentBiomeId + 1); // 0050ae1c INC word [0x005bb400] (16-bit wrap)
        g_mainMenuSel_5bd504 = 1;                          // 0050ae2f UNCONDITIONAL store (between TEST and JNZ)
        if (chron == NULL) {                               // 0050ae25 JNZ 0x0050ae5b
            void *fresh = Mem_Alloc(0x3e4);                // 0050ae31-3b
            if (fresh == NULL) {                           // 0050ae3e JZ 0x0050ae54
                g_pChronicle_5bb3f8 = NULL;                // 0050ae54-56 (no +0x22 store on this path)
            } else {
                void *con = CChronicleScreen_Ctor(fresh);  // 0050ae42-44
                g_pChronicle_5bb3f8 = con;                 // 0050ae49 (EAX return)
                ((uint8_t *)con)[0x22] = 1;                // 0050ae4e MOV byte [EAX+0x22],1
            }
        } else {
            ((uint8_t *)chron)[0x22] = 1;                  // 0050ae5b
        }
        break;
    }
    case 0xa:
        CNetLobbyStateMachine_Tick((CNetLobbyStateMachine *)g_NetLobbyWizard); // 0050ae61-67 (NO NULL guard)
        break;
    case 0xb:
        CMultiplayerSetupScreen_UpdateAndRender(g_pObj_5b7cec); // 0050ae6e-74 (NO NULL guard)
        break;
    case 0xc:
        CFileDialogScreen_UpdateAndRender(g_pFileDialog);  // 0050ae7b-81 (NO NULL guard)
        break;
    case 0xd:
        CSubMenuPopup_UpdateAndRender(g_pSubMenuPopup_5b7590); // 0050ae88-8e, then FALLS into the tail
        break;                                             // (0050ae93 = the tail follows directly)
    default:                                               // JA 0x0050ae93
        break;
    }

    // ---- common tail 0x0050ae93 ----
    if (g_GameActive_5bb2b0 == 0)                          // 0050ae93-9a (re-read: an arm may clear it)
        return;                                            // 0050ae9a JZ RET
    if (g_mainMenuSel_5bd504 == 5) {                       // 0050ae9c-a3
        g_frameHandler_5b89b0 = RE_FUNC(void *, 0x0050a9b0); // 0050aea5 (hooked since 142l-4 batch G)
        g_GameMode_5ba2dc = 6;                             // 0050aeb0 MOV byte,6
        return;                                            // 0050aeb6 RET
    }
    if (g_pModalDialog_5b9a18 != NULL)                     // 0050aeb7-be
        UpdateAndRenderActiveModalDialog();                // 0050aec0 (cdecl, no ECX set)
    if (g_mainMenuSel_5bd504 != 0x0a) {                    // 0050aec5-cc JZ 0x0050af23 (sound block)
        CursorGallery_RenderSoftwareCursorAt(g_pCursorGallery_5b78dc, g_pBackBuffer_5fe230,
                                             (int16_t)g_CursorX_5b7874,
                                             (int16_t)g_CursorY_5b7878); // 0050aece-ee (WORD loads 0x5b7874/78)
        if (g_GameActive_5bb2b0 == 0)                      // 0050aef0-f6
            return;
        FlipOrBlitPrimarySurface();                        // 0050aef8 (cdecl, no ECX)
        if (g_GameActive_5bb2b0 == 0)                      // 0050aefd-f04
            return;
        FK_FrameStep(g_pKeyMgrBlock_5b9a20);               // 0050af06-0b MOV ECX,0x5b9a20
        if (g_GameActive_5bb2b0 == 0)                      // 0050af10-17
            return;
        // ECX = the slot ADDRESS 0x5b9cdc (MOV ECX,imm), as renderqueue.cpp:3296 - not its
        // value (the frame stamp, 0 at the main menu: the standalone crashed here 2026-11-30).
        FM_FrameSnapshot((uint32_t *)&g_pMouseHookMgr_5b9cdc,
                         (void *)0);                       // 0050af19-1e (EDX dead: callee writes EDX first)
    }
    SoundFlushQueues(g_SoundMgr_5b78c8);                   // 0050af23-29
    SoundAccumFlush(g_SoundMgr_5b78c8);                    // 0050af2e-34 global RE-READ; original TAIL-JUMPs
}
RE_REPLACE_SIG(0x0050ad30, MenuFrameStep_Run, "menu", "6a00ff15dc");

// ===========================================================================
// 0x0050ac90  MenuMsgFilter_0050ac90 (142l-4, session 570): the menu-side twin
// of AppMsgFilter_004e3830 (explore.cpp:4921-4941). Body read IN FULL from asm
// this session (asm.py 0x0050ac90: 153 B, RET 0x4 at 0050acbd/0050acdc/
// 0050acf0/0050ad1d/0050ad26). Convention (identical to the twin, see the
// comment at explore.cpp:4928-4930): ECX = message, EDX = wParam, ONE stack
// argument (lParam) -> GCC __attribute__((fastcall)), RET 0x4. Installed by
// MenuFrameStep_Init at 0050a93a/0050a944 (the two SetAppActiveFlag calls in
// the body below). Dispatch 0050ac93-ab: 0x100 WM_KEYDOWN -> CTextInputBuffer
// vtable slot +4 (0050acf3-98, same idiom as explore.cpp:4155-4161), F12
// (0x7b) consumed -> 1, else the DefWindowProcA result; 0x102 WM_CHAR ->
// vtable slot +0 then 1 (0050acdf-e8); 0x200 WM_MOUSEMOVE -> cursor globals
// from the two lParam words then 1; anything else -> the DefWindowProcA
// result (POP ESI/RET 4 with no MOV EAX,1 - BOTH DWProc paths RETURN the
// DWProc result, like the twin's explore.cpp:4163-4170). CALL [0x0060077c]
// = DefWindowProcA (RE_NOTES:6515-16/6847; Ghidra-named in d3dapp.cpp:
// 14351-14352); hwnd = g_pD3DApp_5b89c0 read at 0050acb5/0050ad0b.
// ===========================================================================
uint32_t __attribute__((fastcall)) MenuMsgFilter_0050ac90(uint32_t uMsg, uint32_t wParam,
                                                          uint32_t lParam)
{
    if (uMsg == 0x100) {                                  // 0050ac93-9a SUB 0x100 / JZ
        void *o = (void *)g_pMouseState_5b9cd4;           // 0050acf3
        // 0050acf9-fc: PUSH ESI; MOV EDX,[ECX]; CALL [EDX+4] - vtable slot +4 of the
        // CTextInputBuffer at this slot (OnSpecialKeyInput 0x004e4100 is RET 4 per
        // explore.cpp:4159; NO NULL guard in the original).
        ((int32_t (__attribute__((thiscall)) *)(void *, uint32_t))(*(void ***)o)[0x04 / 4])(o, wParam);
        if (wParam == 0x7b)                               // 0050acff-b0 CMP ESI,0x7b / JZ
            return 1;                                     // 0050ad20-26
        return (uint32_t)DefWindowProcA(g_pD3DApp_5b89c0, 0x100,
                                        (WPARAM)wParam, (LPARAM)lParam); // 0050ad04-1d
    }
    if (uMsg == 0x102) {                                  // 0050ac9c-9f SUB 2 / JZ
        void *o = (void *)g_pMouseState_5b9cd4;           // 0050acdf
        // 0050ace5-e8: PUSH ESI; MOV EAX,[ECX]; CALL [EAX] - vtable slot +0
        // (explore.cpp:4191-4196 idiom).
        ((int32_t (__attribute__((thiscall)) *)(void *, uint32_t))(*(void ***)o)[0])(o, wParam);
        return 1;                                         // 0050acea-ef
    }
    if (uMsg == 0x200) {                                  // 0050aca1-aa SUB 0xfe / JZ (flags kept
                                                          // across the EAX reload at 0050aca6)
        g_CursorX_5b7874 = (int32_t)(lParam & 0xffff);    // 0050acc2-85 EDX -> [0x005b7874]
        g_CursorY_5b7878 = (int32_t)(lParam >> 16);       // 0050acc8-89 EAX -> [0x005b7878]
        return 1;                                         // 0050acd6-dc
    }
    return (uint32_t)DefWindowProcA(g_pD3DApp_5b89c0, uMsg,
                                    (WPARAM)wParam, (LPARAM)lParam); // 0050acac-bd
}
RE_REPLACE_SIG(0x0050ac90, MenuMsgFilter_0050ac90, "menu", "8bc1562d00");

// M142l-4 (session 570): register the hook the 128-fix-7 note above left out.
// check_hooks rule (a) is satisfied by the tools/scripts/extra_entries.tsv row for
// 0050a170 (same pattern the 142l-1/2/3 gap-LAB hooks use). Sig = first 5 exe bytes
// 0050a170 SUB ESP,0x2b0 (decomp/strat_all.asm line 344246, read this session).
RE_REPLACE_SIG(0x0050a170, MenuFrameStep_Init, "menu", "81ecb00200");

void MenuFrameStep_Init(void)
{
    D3DAppCreateParams params;                                // E-0x2a0
    const char *searchPaths[3];                               // E-0x2b0 (0050a186..96)
    char pathBuf[0x28];                                       // E-0x288
    char fmvPath[0x88];                                       // E-0x100
    OFSTRUCT of;                                              // E-0x188

    searchPaths[0] = (const char *)0x00559d00;
    searchPaths[1] = (const char *)0x00559cf8;
    searchPaths[2] = NULL;

    // 0050a19a..c9: reset the renderer/driver flags before the config build.
    g_bSoftwareBlit_5b7fe4 = 0;
    g_ClipEnabled_574afc = 0;
    g_DebugDraw = 0;
    g_bWindowedMode_574b44 = 0;
    g_RenderFlag78 = 1;
    g_Accel3DEnabled = 1;
    g_TextureDepthBits = 0x10;
    g_UseLowResRenderTarget = 0;
    Stratosphere_BuildDisplayConfig(&params, 1);              // 0050a1cf (EDX = ESI = 1)

    // ---- 0050a1d4..0050a383: does the intro FMV for this biome exist? ----
    uint32_t ebx = 0;
    bool runInit3D = false;
    ebx = 0x280;                                              // 0050a1d9 (before the gates)
    if (g_IsSoftwareRenderer_5fdc74 != 0                      // 0050a1de JNZ 0x0050a315
        || RE_GLOBAL(int32_t, 0x005fe354) != 640              // 0050a1e6 (MOV EBX,0x280)
        || RE_GLOBAL(int32_t, 0x005fe358) != 0x1e0            // 0050a1f2
        || RE_GLOBAL(int32_t, 0x005fe35c) != 0x10) {          // 0050a202
        runInit3D = true;                                     // not the 640x480x16 desktop path
    } else if (g_nGameType_5b9a1c == 1) {                     // 0050a20f JNZ 0x0050a385
        if (g_bCutscenesEnabled_5b78cc != 0                   // 0050a21b JZ 0x0050a385
            && g_dwCutscenesConfig_544e90 != 0                // 0050a228
            && g_GameStats_5bc4a8 != NULL                     // 0050a234
            && ((const int32_t *)((const uint8_t *)g_GameStats_5bc4a8 + 0x28))
               [45 * (int32_t)(*(const int8_t *)((const uint8_t *)g_GameStats_5bc4a8 + 2)) + 16] != 0) {
            // LEA *5/*9 = 45 entries per sector, dword at +0x40 (0050a242..53)
            int32_t cnt = g_dwFMVTableCount_56ea00;           // 0050a259
            if (cnt > 0) {                                    // 0050a263 JLE
                // g_FMVTable_56e9b8 (stride 0xc): dword@+0 = biome id, dword@+4 = movie
                // file name. The type is menu.cpp's; use the asm offsets directly.
                const uint8_t *base = (const uint8_t *)(uintptr_t)0x0056e9b8;
                int32_t key = (int32_t)g_wCurrentBiomeId;     // 0050a269 MOVSX
                int32_t i = 0;                                // EDX
                for (; i < cnt; ++i)                          // 0050a275 CMP ESI,[EAX]; ADD EAX,0xc
                    if ((int32_t)*(const uint32_t *)(base + 0xc * i) == key)
                        break;
                if (i < cnt) {                                // 0050a286 found:
                    // strcpy(fmvPath, str@0x005f0000) then strcat the record's movie name
                    // (the MOVSD/MOVSB pair appends at the copied string's end,
                    // 0050a28b..0x0050a2f6). movie name = [base + 0xc*i + 4].
                    strcpy(fmvPath, (const char *)(uintptr_t)0x005f0000);
                    strcat(fmvPath, (const char *)(uintptr_t)
                           *(const uint32_t *)(base + 0xc * i + 4));
                    of.cBytes = 0x88;                         // 0050a2ff byte store at &of+0
                    HFILE h = OpenFile(fmvPath, &of, 0x4000); // 0050a308 [IAT 0x0060054c] =
                                                              // OpenFile OF_EXIST (file exists?)
                    runInit3D = (h != (HFILE)-1);             // 0050a30e CMP EAX,-1
                }
            }
        }
    }

    if (runInit3D) {
        // ---- 0050a315..0050a381: the same DDraw/D3D init block as Win_CreateMainWindow ----
        SoftwareCursor_Destroy();                                       // SoftwareCursor_Destroy
        BlackBackdropWindow_ShowFullscreen(g_pD3DApp_5b89c0, g_FullscreenFlag); // 0050a31a-26
        D3DApp_ClearBuffers();                                // 0050a32b
        D3DApp_Destroy();                                     // 0050a330
        D3DApp_ApplyWindowStyle((WindowSizeConfig *)&params); // 0050a339 (ECX = the same struct)
        D3DApp_DDrawCreate((int *)&params);                   // 0050a342
        PlayCampaignMissionFMV();                             // 0050a347
        if (Stratosphere_InitD3DAndClipper(&params) == 0) {   // 0050a350 TEST/JNZ
            BlackBackdropWindow_Hide(g_pD3DApp_5b89c0);       // 0050a35f
            Stratosphere_FatalErrorBox(kStr_5452f0);          // 0050a369 "D3D Init failed."
            App_Shutdown();                                   // 0050a371
            BlackBackdropWindow_Hide(g_pD3DApp_5b89c0);       // 0050a37c
        }
    }

    // ---- 0050a385..: the mode/palette setup every path runs ----
    SoftwareCursor_InitAndLoadCursors(1, 1, 1);                                    // 0050a38e software cursor (re)init
    if (g_pSoftwareCursorManager != NULL)                     // 0050a399 CMP ECX,EDI
        CSoftwareCursorManager_SetActiveCursorSprite(g_pSoftwareCursorManager,
                (CCursorSprite *)(uintptr_t)g_pCursorSpriteStyle3_5b7cf4); // 0050a3a4 (cursor.cpp:781 RET 4)
    g_nScreenWidth_5b75e0 = (int16_t)ebx;                     // 0050a3ae MOV [0x5b75e0],BX
    g_nScreenHeight_5b7834 = (int16_t)0x1e0;                  // 0050a3b5
    g_PrimaryPixelFormat.dwSize = 0x20;                       // 0050a3be
    {
        IDirectDrawSurface3 *surf = g_pBackBuffer_5fe230;     // 0050a3a9
        // 0050a3d0 CALL [ECX+0x54]: vtable slot 0x54/4 = 21 with (surface, &g_PrimaryPixelFormat)
        // pushed right-to-left, callee pops (RET 8); DD_OK(0) = continue, else fatal string.
        typedef int (__attribute__((stdcall)) *DDSurf_GetPixelFormatFn)(void *, void *);
        int hr = ((DDSurf_GetPixelFormatFn)((*(void ***)surf)[0x54 / 4]))(
                surf, &g_PrimaryPixelFormat);
        if (hr != 0)                                          // 0050a3d3 TEST/JZ
            Explore_FatalErrorExit(kStr_5454c8);              // 0050a3dc "GUI cannot determine pixel format..."
    }

    uint32_t esi = 0x10;                                      // 0050a408/0050a412 (SI = 16)
    uint32_t bitCount = g_PrimaryPixelFormat.dwRGBBitCount;   // 0050a3e1 CMP [0x5bc4bc]
    ebx = 5;                                                  // 0050a3e6 MOV EBX,0x5 (unconditional, before bitCount == 8!)
    if (bitCount == 8) {                                      // 0050a3ee
        g_wPixelBpp_5bb3fc = 8;                               // 0050a3f0 MOV [0x5bb3fc],AX
        g_fmtSel_5b78c4 = (uint8_t)ebx;                       // 0050a3f6/0x0050a3fc/0x0050a402
        g_fmtSel_5b9a28 = (uint8_t)ebx;
        g_fmtSel_5ba2e0 = (uint8_t)ebx;
    } else if (bitCount == 16) {
        g_wPixelBpp_5bb3fc = (uint16_t)esi;                   // 0050a424 MOV [0x5bb3fc],SI
        g_fmtSel_5b78c4 = mask_run_len(g_PrimaryPixelFormat.dwRBitMask); // 0050a43d
        g_fmtSel_5b9a28 = mask_run_len(g_PrimaryPixelFormat.dwGBitMask); // 0050a46a
        g_fmtSel_5ba2e0 = mask_run_len(g_PrimaryPixelFormat.dwBBitMask); // 0050a497
    } else {
        Explore_FatalErrorExit(kStr_5454a0);                  // 0050a4b4 "Pixel Bit Depth must be either 8 or 16"
    }

    if ((uint32_t)g_wPixelBpp_5bb3fc != esi) {                // 0050a4b9 CMP word [0x5bb3fc],SI
        // 0050a4c2..: 8bpp (or unknown) - no menu 3D: run the game frame step instead.
        RE_GLOBAL(int32_t, 0x005ef17c) = 0;
        RE_GLOBAL(int32_t, 0x005ef2e4) = 0;
        g_frameHandler_5b89b0 = RE_FUNC(void *, 0x004260a0);  // 0050a4ce
        return;
    }

    // ---- 0050a4e2..: the menu-3D / main-menu init ----
    g_bCloudsOn_5b8720 = 1;                                   // 0050a4f5
    g_GameActive_5bb2b0 = 1;                                  // 0050a4fc
    RE_GLOBAL(int32_t, 0x005b9ccc) = 0;                       // 0050a506 (0x005b9ccc: no globals.h name)
    g_pEncyclopediaScreen = NULL;                             // 0050a50c [0x005b7870]
    RE_GLOBAL(int32_t, 0x005b76e8) = 0;                       // 0050a512
    RE_GLOBAL(int32_t, 0x005b7ff0) = 0;                       // 0050a518
    g_wPixelBpp_5bb3fc = (uint16_t)esi;                       // 0050a51e
    g_pScreenRect_5b9e60->left = 0;                           // 0050a52b/0x0050a525
    g_pScreenRect_5b9e60->top = 0;
    g_pScreenRect_5b9e60->right = (LONG)g_nScreenWidth_5b75e0;   // MOVSX 0050a4e2 -> 0050a531
    g_pScreenRect_5b9e60->bottom = (LONG)g_nScreenHeight_5b7834; // 0050a537
    uint32_t native = ConvertColor1555ToNative16Bit(0x3e0);   // 0050a4f0 ECX=0x3e0, 0050a53c
    g_word_5bd500 = (uint16_t)native;                         // 0050a543
    *(uint32_t *)(uintptr_t)g_colorKey_5b7a88 = (uint32_t)(uint16_t)native; // 0050a549-4c (ECX = zext AX)
    g_uGreenColorNative2 = (uint32_t)(uint16_t)native;        // 0050a552
    if (g_NetSession_574644 != NULL)                          // 0050a558
        CNetWorldSyncManager_EnablePacketLogger((CNetSessionFacade *)g_NetSession_574644); // 0050a562 (:4676)
    SoundBankLoad(g_SoundMgr_5b78c8, (const char *)0x0056eaac);          // 0050a572
    SoundStreamCreate(g_SoundMgr_5b78c8, (const char *)0x0056ea90,
                      (void **)g_hMenuMusic_5bc1f0);          // 0050a587
    if (*g_hMenuMusic_5bc1f0 != NULL) {                       // 0050a58c
        Sound_SetVolume(g_SoundMgr_5b78c8, (void *)g_hMenuMusic_5bc1f0, // 0050a5ad
                        ((const int32_t *)0x0056e988)[g_MusicVolumeIdx_5ef06c]); // 0050a594-9a
    }

    // ---- 0050a5b2..0x0050a74f: 11 (File_ResolveAssetPath, CDaveArchive_OpenAndReadDirectory)
    // pairs; the same 0x28-byte pathBuf is reused for all (searchPaths = the E-0x2b0 list,
    // extensions list = 0x005d49b8). Names/target archive slots from the asm (this session).
    {
        static const struct { const char *name; void *slot; } kArchives[11] = {
            { (const char *)0x00559b8c, (void *)0x005b9b80 },
            { (const char *)0x00559b78, (void *)0x005b9a40 },
            { (const char *)0x00559b30, (void *)0x005b8870 },
            { (const char *)0x00559b68, (void *)0x005b8728 },
            { (const char *)0x00559b58, (void *)0x005bc208 },
            { (const char *)0x0056ea7c, (void *)0x005b85e0 },
            { (const char *)0x00559b20, (void *)0x005b8040 },
            { (const char *)0x00559b10, (void *)0x005b8180 },
            { (const char *)0x00559b44, (void *)0x005ba198 },
            { (const char *)0x0056ea68, (void *)0x005bc350 },
            { (const char *)0x0056ea54, (void *)0x005b7cf8 },
        };
        for (int n = 0; n < 11; ++n) {
            File_ResolveAssetPath(pathBuf, kArchives[n].name, searchPaths, (const void *)0x005d49b8);
            CDaveArchive_OpenAndReadDirectory(pathBuf, kArchives[n].slot);
        }
    }

    // ---- 0050a754..0x0050a7d3: the cursor gallery (640 wide) ----
    void *gallery = NULL;                                     // 0050a75e JZ -> EAX=0
    void *mem = Mem_Alloc(0x28);                              // 0050a756
    if (mem != NULL)
        gallery = CursorGallery_Construct(mem, (int)ebx);     // 0050a762 PUSH EBX (=0x280), RET 4
    g_pCursorGallery_5b78dc = gallery;                        // 0050a77e
    CursorGallery_LoadAnimatedCursorSlot(gallery, 1, (void *)0x005b8728, 0, 1, 7, 7); // 0050a783
    CursorGallery_LoadAnimatedCursorSlot(gallery, 3, (void *)0x005b8728, 1, 1, 0, 0); // 0050a79b
    CursorGallery_LoadAnimatedCursorSlot(gallery, (int)ebx, (void *)0x005b8728, 2, 1, 7, 7); // 0050a7b4
    if (g_pSoftwareCursorManager == NULL)                     // 0050a7b9 JZ path
        CursorGallery_SetCursorStyle(gallery, 0);             // 0050a7c8 PUSH EDI
    if (g_bClipCursorEnabled != 0)                            // 0050a7cd
        ClipCursor(g_pScreenRect_5b9e60);                     // 0050a7da CALL [0x00600780] =
                                                              // ClipCursor (the g_pfnClipCursor
                                                              // macro :11597 is below this body)

    // ---- 0050a7e0..0x0050a8bd: clear six UI slots, then the alloc+ctor chain ----
    g_NetLobbyWizard = NULL;                                  // 0050a7e5 (0x5ba2e4)
    g_pObj_5b7cec = NULL;                                     // 0050a7eb
    g_pChronicle_5bb3f8 = NULL;                               // 0050a7f1
    g_pGameModeState_5b78d0 = NULL;                           // 0050a7f7
    g_pWorldTerrain_5bc1f8 = NULL;                            // 0050a7fd
    g_pScreen5bbe64 = NULL;                                   // 0050a803
    mem = Mem_Alloc(0x3318);                                  // 0050a7e0 PUSH 0x3318
    g_pFontManager_5b7e50 = (mem != NULL) ? CFontManager_Construct(mem) : NULL; // 0050a817/0x0050a823
    mem = Mem_Alloc(0x814);                                   // 0050a829
    g_pMenuEngine_5bda78 = (mem != NULL) ? (UiSkin *)MenuEngine_Construct(mem) : NULL; // 0050a848
    mem = Mem_Alloc(0x120);                                   // 0050a84e
    g_pMenuBg_5bc4ac = (mem != NULL) ? (uint8_t *)CMainMenuBackground_Construct(mem) : NULL; // 0050a861
    mem = Mem_Alloc(0x3c0);                                   // 0050a873
    g_pWorldTerrain_5bc1f8 = (mem != NULL) ? CTacticalMapScreen_Construct(mem) : NULL; // 0050a886
    mem = Mem_Alloc(0x84);                                    // 0050a898
    g_pScreen5bbe64 = (mem != NULL) ? (ScreenView5bbe64 *)OptionsMenuState_Constructor(mem) : NULL; // 0050a8ab
    g_pMainMenuButtons_5b7fec = (CMainMenuButton **)Mem_Alloc(esi); // 0050a8bd PUSH ESI (0x10)
    for (uint32_t i = 0; i < 4; ++i) {                        // 0050a8cb..0050a8f9 (ESI=0,4,8,12 -> [EDX+0..12])
        mem = Mem_Alloc(0xd4);
        void *btn = (mem != NULL) ? CMainMenuButton_Construct(mem) : NULL; // 0050a8e0
        ((CMainMenuButton **)g_pMainMenuButtons_5b7fec)[i] = (CMainMenuButton *)btn;
        // [EDX+ESI-4] after ADD ESI,4 with EDX re-read from [0x005b7fec] at 0050a8e9 each iteration.
    }
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 0); // 0050a902 PUSH EDI
    g_pMouseState_5b9cd4[4] = g_bSpeaking_5efd7c ? 1 : 0;     // 0050a907..0x0050a91b
    CTextInputBuffer_Clear(g_pMouseState_5b9cd4);             // 0050a925
    InitMainMenuButtons();                                    // 0050a92a
    g_dword_574b88 = 0;                                       // 0050a934
    Stratosphere_SetAppActiveFlag1((uintptr_t)RE_FUNC(void *, 0x0050ac90)); // 0050a93a ECX = 0x0050ac90 (127g-4)
    Stratosphere_SetAppActiveFlag2((uintptr_t)RE_FUNC(void *, 0x0050ac90)); // 0050a944 (127g-4: lifted copy in the standalone)
    if (*g_hMenuMusic_5bc1f0 != NULL) {                       // 0050a949
        Sound_Play(g_SoundMgr_5b78c8, (void *)g_hMenuMusic_5bc1f0, -1); // 0050a95e PUSH -1
        if (g_MusicVolumeIdx_5ef06c == 0)                     // 0050a963 JNZ
            Sound_Pause(g_SoundMgr_5b78c8, (void *)g_hMenuMusic_5bc1f0); // 0050a976
    }
    WindGrid_RebuildFromWindObjects();                        // 0050a97b
    CFortress_RebuildGeometryAndPhysics();                    // 0050a980
    if (g_NetSession_574644 != NULL)                          // 0050a985
        CNetWorldSyncManager_DisablePacketLogger((CNetSessionFacade *)g_NetSession_574644); // 0050a98f (:4697)
    g_GameMode_5ba2dc = (uint8_t)ebx;                         // 0050a995 BL (= 0x80 on this path)
    g_frameHandler_5b89b0 = RE_FUNC(void *, 0x0050ad30);      // 0050a99c next menu frame step
}
#endif // STRAT_STANDALONE

// M142l-4 (session 570): the 0x0050a9b0 handler installed above, rebuilt from asm
// read IN FULL (asm.py 0x0050a9b0: 724 B, strat_all.asm 344822..345034, plain RET
// at 0x0050ac6b/0x0050ac83, no args, no RET n). The audit packet called it a
// "zero-reference closure" - wrong: the MOV [0x005b89b0],0x50a9b0 at 0x0050aea5
// above is its only entry (see the LIVE note at 11767). It tears the game world
// down for the menu return and arms the next frame handler + game mode.
#define CSoftwareCursorManager_SetActiveCursorSprite \
    RE_FUNC(int (__attribute__((thiscall)) *)(void *, void *), 0x004e2530) // RET 4 (menu.cpp:412)
#define Sound_StopFade  RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *), 0x00520d00) // RET 4 (menu.cpp:6381)
#define CChronicleScreen_Dtor                RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004fafa0) // RET 0 (screens.cpp:3219)
#define CMainMenuButton_ScalarDeletingDestructor   RE_FUNC(void (__attribute__((thiscall)) *)(void *, int), 0x0050b320) // RET 4 (tacmap.cpp:223)
#define CMenuEngine_ScalarDeletingDestructor       RE_FUNC(void (__attribute__((thiscall)) *)(void *, int), 0x0050b340) // RET 4 (tacmap.cpp:234)
#define CMainMenuBackground_ScalarDeletingDestructor RE_FUNC(void (__attribute__((thiscall)) *)(void *, int), 0x0050b360) // RET 4 (tacmap.cpp:245)
// Same token sequences as the (later) defines at 0x00427080's preamble below -> benign
// redefinition there; needed here first:
#define CursorGallery_Destruct        RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004e6e60) // @0x00427327
#define OptionsMenuState_Destructor   RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004f40c0) // @0x004272c7
#define CFontManager_Destruct         RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004ff100) // rebuilt font.cpp:1091, CALL @0x004273f3
#define CTacticalMapScreen_Destruct   RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x0050c3b0) // @0x00427413
void MenuTeardownFrameHandler(void)
{
    g_GameMode_5ba2dc = 6;                                      // 0x0050a9b8
    if (g_pSoftwareCursorManager != NULL) {                     // 0x0050a9b0-c6
        g_pSoftwareCursorManager->bSaveUnder1Valid = 0;         // 0x0050a9c8 [+0x94]
        CSoftwareCursorManager_SetActiveCursorSprite(
            g_pSoftwareCursorManager, g_pCursorSpriteStyle3_5b7cf4); // 0x0050a9ce-da (0x004e2530)
    }
    // 0x0050a9df-04 and 0x0050aa0c-25: two identical colour-key-fill blits of the
    // back buffer (dest = g_pScreenRect_5b9e60, src surf/rect = 0, flags
    // 0x1000400) with a 100-byte DDBLTFX: dwSize = 100, the dword at +0x50 = 0
    // (black fill, [E-0x14]); the rest is an uninitialized frame read in the
    // original -> memset 0 per the project rule. The second blt reuses the SAME
    // local block (no store between them).
    DDBLTFX bltfx;
    memset(&bltfx, 0, sizeof bltfx);                            // rest is an uninitialized frame read
    bltfx.dwSize = 0x64;                                        // 0x0050a9ef [E-0x64]
    bltfx.dwFillColor = 0;                                      // 0x0050a9f7 [E-0x14] = +0x50
    void *surf = (void *)g_pBackBuffer_5fe230;                  // MOV EAX,[0x005fe230] @0x0050a9df
    Surf_Blt_t pfnBlt = ((Surf_Blt_t *)(*(void ***)surf))[5];   // CALL [ECX+0x14] @0x0050aa04
    pfnBlt(surf, g_pScreenRect_5b9e60, NULL, NULL, 0x1000400, &bltfx); // result ignored
    FlipOrBlitPrimarySurface();                                 // 0x0050aa07 (0x0050af80 cdecl)
    surf = (void *)g_pBackBuffer_5fe230;                        // re-read @0x0050aa0c
    pfnBlt = ((Surf_Blt_t *)(*(void ***)surf))[5];              // CALL [ECX+0x14] @0x0050aa25
    pfnBlt(surf, g_pScreenRect_5b9e60, NULL, NULL, 0x1000400, &bltfx); // SAME fx block
    Sound_StopFade(g_SoundMgr_5b78c8, g_hMenuMusic_5bc1f0);     // 0x0050aa28-33 (0x00520d00)
    g_pMouseState_5b9cd4[0x04] = 0;                             // 0x0050aa38-3d [tib+4] = BL
                                                                // (CTextInputBuffer.bActive, input.h:69)
    if (g_pFontManager_5b7e50 != NULL) {                        // 0x0050aa40-47 (the redundant
        CFontManager_Destruct(g_pFontManager_5b7e50);           // 0x0050aa4b-4d re-test skipped
        Mem_Free(g_pFontManager_5b7e50);                        // 0x0050aa56-5c
        g_pFontManager_5b7e50 = NULL;                           // 0x0050aa5f
    }
    if (g_pChronicle_5bb3f8 != NULL) {                          // 0x0050aa65-7f
        CChronicleScreen_Dtor(g_pChronicle_5bb3f8);
        Mem_Free(g_pChronicle_5bb3f8);
        g_pChronicle_5bb3f8 = NULL;
    }
    if (g_pCursorGallery_5b78dc != NULL) {                      // 0x0050aa85-9f
        CursorGallery_Destruct(g_pCursorGallery_5b78dc);        // 0x004e6e60
        Mem_Free(g_pCursorGallery_5b78dc);
        g_pCursorGallery_5b78dc = NULL;
    }
    if (g_pWorldTerrain_5bc1f8 != NULL) {                       // 0x0050aaa5-abf
        CTacticalMapScreen_Destruct(g_pWorldTerrain_5bc1f8);    // 0x0050c3b0
        Mem_Free(g_pWorldTerrain_5bc1f8);
        g_pWorldTerrain_5bc1f8 = NULL;
    }
    if (g_pScreen5bbe64 != NULL) {                              // 0x0050aac5-adf
        OptionsMenuState_Destructor(g_pScreen5bbe64);           // 0x004f40c0
        Mem_Free(g_pScreen5bbe64);
        g_pScreen5bbe64 = NULL;
    }
    if (g_NetLobbyWizard != NULL) {                             // 0x0050aae5-af (free only)
        Mem_Free(g_NetLobbyWizard);
        g_NetLobbyWizard = NULL;
    }
    if (g_pObj_5b7cec != NULL) {                                // 0x0050aafd-b17
        CMultiplayerSetupScreen_Destruct(g_pObj_5b7cec);        // 0x00510970
        Mem_Free(g_pObj_5b7cec);
        g_pObj_5b7cec = NULL;
    }
    if (g_pModalDialog_5b9a18 != NULL) {                        // 0x0050ab1d-2d: vtable slot 0
        ((void (__attribute__((thiscall)) *)(void *, int))(*(void ***)g_pModalDialog_5b9a18)[0])( // CALL [EAX]
            g_pModalDialog_5b9a18, 1);
        g_pModalDialog_5b9a18 = NULL;                           // (dtor deletes; no Mem_Free)
    }
    // 0x0050ab33-67: the four CMainMenuButton* entries (stride 4, CMP EDI,0x10) of
    // the heap array at g_pMainMenuButtons_5b7fec: scalar-dtor(flags 1) + clear,
    // then free the array itself (global re-read at 0x0050ab4d before the CMP at
    // 0x0050ab5a; nothing writes it in between, so one read mirrors it).
    {
        CMainMenuButton **arr = g_pMainMenuButtons_5b7fec;      // 0x0050ab33
        for (int off = 0; off < 0x10; off += 4) {               // 0x0050ab52-58 ADD/CMP/JL
            if (arr[off / 4] != NULL) {                         // 0x0050ab40-42
                CMainMenuButton_ScalarDeletingDestructor(arr[off / 4], 1); // 0x0050b320
                arr[off / 4] = NULL;                            // 0x0050ab4b MOV [ESI],EBX
            }
        }
        if (g_pMainMenuButtons_5b7fec != NULL) {                // 0x0050ab5a-c6
            Mem_Free(g_pMainMenuButtons_5b7fec);
            g_pMainMenuButtons_5b7fec = NULL;
        }
    }
    if (g_pMenuEngine_5bda78 != NULL) {                         // 0x0050ab6d-7e
        CMenuEngine_ScalarDeletingDestructor(g_pMenuEngine_5bda78, 1); // 0x0050b340
        g_pMenuEngine_5bda78 = NULL;
    }
    if (g_pMenuBg_5bc4ac != NULL) {                             // 0x0050ab84-95
        CMainMenuBackground_ScalarDeletingDestructor(g_pMenuBg_5bc4ac, 1); // 0x0050b360
        g_pMenuBg_5bc4ac = NULL;
    }
    // 0x0050ab9b-ac40 (17 MOV ECX,imm / CALL 0x004fe570 pairs, order kept; thiscall
    // RET 0). Here the name resolves to the rebuilt typed prototype (vfs.h:646), so
    // the address-integer macros get an explicit (CDaveArchive *) cast.
    #define AR (CDaveArchive *)(uintptr_t)
    CDaveArchive_FreeAllLoadedChunks(g_daveArchive_5b9b80);     // 0050ab9b
    CDaveArchive_FreeAllLoadedChunks(g_daveArchive_5b9a40);     // 0050aba5
    CDaveArchive_FreeAllLoadedChunks(AR g_pMenuArchive_5b8870);       // 0050abaf
    CDaveArchive_FreeAllLoadedChunks(AR g_chronicleArchive);          // 0050abb9
    CDaveArchive_FreeAllLoadedChunks(AR g_pMenuBgArchive_5b8728);     // 0050abc3
    CDaveArchive_FreeAllLoadedChunks(AR g_pMenuButtonArchive_5b85e0); // 0050abcd
    CDaveArchive_FreeAllLoadedChunks(AR ARCHIVE_5ba198);              // 0050abd7
    CDaveArchive_FreeAllLoadedChunks(kSetupScreenArchive);      // 0050abe1
    CDaveArchive_FreeAllLoadedChunks(AR g_p_5b7a90);                   // 0050abeb
    CDaveArchive_FreeAllLoadedChunks(g_daveArchive);            // 0050abf5
    CDaveArchive_FreeAllLoadedChunks(AR g_unitArt1Archive);           // 0050abff
    CDaveArchive_FreeAllLoadedChunks(AR g_unitArt2Archive);           // 0050ac09
    CDaveArchive_FreeAllLoadedChunks(AR g_libraryArchive);            // 0050ac13
    CDaveArchive_FreeAllLoadedChunks(kStatsScreenArchive);      // 0050ac1d
    CDaveArchive_FreeAllLoadedChunks(AR g_yardArchive);               // 0050ac27
    CDaveArchive_FreeAllLoadedChunks(AR g_yardMetersArchive);         // 0050ac31
    CDaveArchive_FreeAllLoadedChunks(AR g_chronicleImageArchive);     // 0050ac3b
    #undef AR
    uint8_t mp = g_bMultiplayerMode_5b8868;                     // 0x0050ac45
    g_bInMenuUiInput_5b75dc = 0;                                // 0x0050ac4a
    if (mp != 0) {                                              // 0x0050ac50-5b
        g_GameMode_5ba2dc = 1;
        g_frameHandler_5b89b0 = RE_FUNC(void *, 0x00426ab0);    // 0050ac5b (lifted root)
    } else {                                                    // 0x0050ac6c-75
        g_GameMode_5ba2dc = 7;
        g_frameHandler_5b89b0 = RE_FUNC(void *, 0x004260a0);    // 0050ac75 (lifted root)
    }
}
RE_REPLACE_SIG(0x0050a9b0, MenuTeardownFrameHandler, "menu", "a1e04b5700");

// ---------------------------------------------------------------------
// 0x00425100: __fastcall(D3DAppCreateParams *out ECX, int useDefault EDX),
// plain RET. Fills the 0x18-byte request struct for 0x00422260/0x004205f0.
// ---------------------------------------------------------------------
void __attribute__((fastcall)) Stratosphere_BuildDisplayConfig(D3DAppCreateParams *pOut, int useDefault)
{
    if (useDefault != 0) {                           // 0x00425102 TEST EDX,EDX / JZ
        pOut->mode_type = 0;                         // 0x00425104
        pOut->width = 640;
        pOut->height = 480;
        pOut->bpp = 16;
        pOut->use_saved_mode = g_FullscreenFlag;     // [ECX+0x10] <- 0x00544e8c
        pOut->allow_hw = g_Accel3DEnabled;           // [ECX+0x14] <- 0x00574b74
        return;
    }
    int32_t modeVal = g_DisplayModeSetting_5ef188;   // 0x00425131
    if (modeVal == 1) {
        pOut->mode_type = 2;                         // 0x0042513b
    } else {
        pOut->mode_type = (modeVal == 2) ? 3 : 0;    // SETNZ/DEC/AND 3 idiom 0x00425143
    }
    pOut->width = g_ViewportWidth_5749a8;            // 0x00425151
    pOut->height = g_ViewportHeight;
    pOut->bpp = g_TextureDepthBits;                  // <- 0x005749b0
    pOut->use_saved_mode = g_FullscreenFlag;
    pOut->allow_hw = g_Accel3DEnabled;
}
RE_REPLACE_SIG(0x00425100, Stratosphere_BuildDisplayConfig, "d3dapp.cpp", "85d2742dc7");

#ifdef STRAT_STANDALONE
// 0x004252d0 / 0x00425340 (128-fix-9b): the (init, destroy) callback pair
// passed to D3DApp_CreateWindowAndDevice (0x00422260) at 0x004251f9-0x00425217
// below; they run later through g_D3DAppInitCallback / g_D3DAppDestroyCallback
// via D3DApp_InvokeInitCallback (0x00428a10: ECX = width, EDX = height, PUSH
// &g_pD3DRenderer_5fd494, PUSH ctx, CALL, RET 8) and D3DApp_InvokeDestroyCallback
// (0x004289e0: ctx in ECX, plain CALL). Full asm read THIS session:
// 0x004252d0-0x0042533f and 0x00425340-0x0042535f.

// Defined below in this file (0x00425360); forward decl must match exactly.
int __attribute__((fastcall)) Stratosphere_CreateD3DViewport(int width, int height, LPDIRECT3DVIEWPORT2 *ppViewport);

// 0x004252d0: init callback. PUSH [ESP+4] (arg1 = the ppViewport cell =
// &g_pD3DRenderer_5fd494 from the 0x00428a30 site) and CALL 0x00425360 with
// ECX/EDX as entered (width/height). Result 0 -> return 0 (RET 8 pops both
// stack args). g_bWindowedMode_574b44 == 0 -> return 1. Else walk the device
// object *g_p_5749b8: n = dword[+0x808] (0x004252f2), entries at +0x87c with
// stride 0x80 (0x004252fc): count entries with dword entry+0 != 0 from the
// front (loop 0x00425302-10 breaks on a zero entry or at i == n). If the
// walk did NOT consume all n entries -> return 1 (0x00425314 JNZ). n == 0
// (and any n < 0 -> JLE skips the loop, then 0 != n -> return 1; n == 0 ->
// 0 == 0 -> the fatal path) means every listed entry is used: fatal box
// "This driver does not support 16 bit textures" (0x005453a8, string read via
// Ghidra read_memory 0x005453a4 this session: "%s" at +0, text at +4) +
// App_Shutdown, then XOR EAX / RET 8 (unreachable in the original too).
int32_t __attribute__((fastcall)) D3DApp_InitCallbackCreateViewport_004252d0(int32_t nWidth, int32_t nHeight, void *ppViewportCell, void *pCtx)
{
    (void)pCtx;                                          // arg2 ([ESP+8]) never read
    if (Stratosphere_CreateD3DViewport(nWidth, nHeight, (LPDIRECT3DVIEWPORT2 *)ppViewportCell) == 0)
        return 0;                                        // 0x004252d5-4252de
    if (g_bWindowedMode_574b44 == 0)                     // 0x004252e1-4252e8
        return 1;                                        // LAB_0042532d
    uint8_t *pDevObj = (uint8_t *)(uintptr_t)*g_p_5749b8; // 0x004252ea MOV ECX,[0x005749b8]
    int32_t nCount = *(const int32_t *)(pDevObj + 0x808); // 0x004252f2
    int32_t i = 0;                                       // 0x004252f0 XOR EAX,EAX
    if (nCount > 0) {                                    // 0x004252f8-4252fa (JLE skips)
        const uint32_t *pEnt = (const uint32_t *)(pDevObj + 0x87c); // 0x004252fc
        for (;;) {                                       // LAB_00425302
            if (*pEnt == 0) break;                       // 0x00425302-425305
            ++i;                                         // 0x00425307
            pEnt = (const uint32_t *)((const uint8_t *)pEnt + 0x80); // 0x00425308
            if (i >= nCount) break;                      // 0x0042530e-425310 (JL loops)
        }
    }
    if (i != nCount) return 1;                           // 0x00425312-425314
    Stratosphere_FatalErrorBox((LPCSTR)(uintptr_t)0x005453a8); // 0x00425316-425320
    App_Shutdown();                                      // 0x00425323
    return 0;                                            // 0x00425328-42532a
}

// 0x00425340: destroy callback (run by 0x004289e0 with ctx in ECX - never
// read). Plain RET (0x0042535e): pops nothing. If g_pD3DRenderer_5fd494 != 0:
// vtable +8 Release (PUSH this, callee pops), then zero the global. Always
// returns 1 (0x00425359).
int32_t __attribute__((cdecl)) D3DApp_DestroyCallbackReleaseRenderer_00425340(void)
{
    if (g_pD3DRenderer_5fd494 != NULL) {                 // 0x00425340-425347
        ((IUnknown *)g_pD3DRenderer_5fd494)->Release();  // 0x00425349-42534c
        g_pD3DRenderer_5fd494 = NULL;                    // 0x0042534f
    }
    return 1;                                            // 0x00425359-42535e
}
#endif

// ---------------------------------------------------------------------
// 0x00425180: __fastcall(D3DAppCreateParams *pParams ECX), plain RET.
// Sets the mission biome/mission/fog globals, then creates the D3D device
// (0x00422260) + default render states (0x00423b40) and the 0x005b7e48
// clipper on the primary surface. NOT TESTABLE (live DDraw/HWND).
// ---------------------------------------------------------------------
int __attribute__((fastcall)) Stratosphere_InitD3DAndClipper(D3DAppCreateParams *pParams)
{
    if (g_GameMode_5ba2dc != 2) {                    // 0x00425180 MOV AL,[0x005ba2dc]; CMP; JZ
        int16_t mission = g_wCurrentBiomeId;         // 0x0042518f MOV AX,[0x005bb400]
        if (mission != -1) {
            if (mission == 1 && g_dword_574b88 != 0) {
                g_WorldId_544e94 = 5;                // 0x004251ab
                g_MissionNumber_574b30 = 9;
                g_FogMode_00566d18 = 2;
            } else {
                int32_t off = (int32_t)mission * 0x18; // MOVSX; LEA EAX,[EAX+EAX*2]; SHL 3
                g_WorldId_544e94 = RE_GLOBAL(int32_t, 0x0056d678 + off);
                g_MissionNumber_574b30 = RE_GLOBAL(int32_t, 0x0056d67c + off);
                g_FogMode_00566d18 =
                    (RE_GLOBAL(uint8_t, 0x0056d684 + off) != 0) ? 1 : 2; // NEG AL; SBB; +2
            }
        }
    }

    // 0x004251f9-0x00425217: PUSH 0x5749b8 (the ADDRESS of the ppInfoOut cell,
    // not its value - 0x00422260 fills [0x5749b8]), 0, 0x425340, 0, 0x4252d0; ECX=pParams,
    // EDX=g_hWnd; RET 0x14 (D3DApp_CreateWindowAndDevice, real fn :9331).
    int res = D3DApp_CreateWindowAndDevice(pParams, g_hWnd,
                                           CB_INITVP_004252D0, 0,
                                           CB_DESTROYP_00425340, 0,
                                           g_p_5749b8);
    if (res != 0 && D3DApp_SetRenderState() != 0) {  // 0x0042521b
        HRESULT hr = ((IDirectDraw2 *)(g_pSfcFactory_5fe224))->CreateClipper(
            0, &g_DDClipper2_5b7e48, NULL);          // vtable +0x10 @0x0042523b
        g_lastBlitResult_5b3a50 = (int32_t)hr;       // MOV [0x005b3a50],EAX
        if (hr != DD_OK) {
            NullSub_00403f60((void *)(uintptr_t)hr); // 0x00425258 MOV ECX,EAX(hr); CALL 0x00403f60
            Explore_FatalErrorExit(kStr_545388); // "Can't create BackClipper"
        }
        hr = g_DDClipper2_5b7e48->SetHWnd(0, g_pD3DApp_5b89c0); // +0x20 @0x00425269
        g_lastBlitResult_5b3a50 = (int32_t)hr;
        if (hr != DD_OK) {
            NullSub_00403f60((void *)(uintptr_t)hr); // 0x00425286 MOV ECX,EAX(hr)
            Explore_FatalErrorExit(kStr_545360); // "Can't get StratWindHand for BackClipper"
        }
        hr = g_pPrimarySurface_5fe22c->SetClipper(g_DDClipper2_5b7e48); // +0x70 @0x00425297
        g_lastBlitResult_5b3a50 = (int32_t)hr;
        if (hr != DD_OK) {
            NullSub_00403f60((void *)(uintptr_t)hr); // 0x004252b2 MOV ECX,EAX(hr)
            Explore_FatalErrorExit(kStr_545344); // "Can't attach BackClipper"
        }
        return 1;                                    // MOV EAX,1 @0x004252c3
    }
    Stratosphere_FatalErrorBox(g_szFmtString_5453a4,
                               D3DApp_GetLastErrorString()); // 0x00425224
    return 0;
}
RE_REPLACE_SIG(0x00425180, Stratosphere_InitD3DAndClipper, "d3dapp.cpp", "a0dca25b00");

// ---------------------------------------------------------------------
// 0x00425360: __fastcall(int w ECX, int h EDX, LPDIRECT3DVIEWPORT2 *ppVp
// pushed), RET 4. Creates the D3D viewport on the game device and makes it
// current. NOT TESTABLE (live D3D2 COM).
// ---------------------------------------------------------------------
int __attribute__((fastcall)) Stratosphere_CreateD3DViewport(int width, int height, LPDIRECT3DVIEWPORT2 *ppViewport)
{
    LPDIRECT3D2 d3d = (LPDIRECT3D2)g_pWorldParam_5fd484; // 0x00425366: read BEFORE test
    LPDIRECT3DVIEWPORT2 vp = *ppViewport;            // 0x00425374 MOV EAX,[EDI]
    if (d3d == NULL) {
        return 1;                                    // 0x00425376-JZ tail
    }
    if (vp != NULL) {                                // 0x0042538a
        vp->Release();                               // vtable +0x08
        *ppViewport = NULL;
        d3d = (LPDIRECT3D2)g_pWorldParam_5fd484;
        vp = NULL;
    }

    HRESULT hr = Com_Slot<HRESULT(__stdcall *)(void *, LPDIRECT3DVIEWPORT2 *, void *)>(
        d3d, 0x18)(d3d, &vp, NULL);                  // IDirect3D2::CreateViewport 0x004253a8
    if (hr != 0) {
        Stratosphere_FatalErrorBox(kStrCreateVpFailed_545428, D3DApp_ErrorToString(hr));
        App_Shutdown();
        return 0;
    }

    // 0x004253de: device handle from the 0x00422260 info block at [0x005749b8]
    // (info = *ppInfoOut = 0x005fd480, so pInfo+0x10 is the g_pRenderContext_
    // 5fd490 slot). AddViewport = vtable +0x18 (0x004253ef).
    uint8_t *pInfo = (uint8_t *)(uintptr_t)*g_p_5749b8;
    void *dev = *(void **)(pInfo + 0x10);            // 0x004253e4 MOV EAX,[ECX+0x10]
    Com_Slot<HRESULT(__stdcall *)(void *, void *)>(dev, 0x18)(dev, vp); // AddViewport

    D3DVIEWPORT2 vp2;                                // 0x004253f2
    long double aspect = (long double)height;        // FILD height / (long double)width
    memset(&vp2, 0, sizeof(D3DVIEWPORT2));
    aspect /= (long double)width;
    vp2.dwSize = sizeof(D3DVIEWPORT2);               // 0x2c
    vp2.dwX = 0;
    vp2.dwY = 0;
    vp2.dwWidth = (DWORD)width;
    vp2.dwHeight = (DWORD)height;
    vp2.dvClipX = -1.0f;
    vp2.dvClipY = (D3DVALUE)aspect;
    vp2.dvClipWidth = 2.0f;
    vp2.dvClipHeight = (D3DVALUE)(aspect + aspect);  // FADD st,st (80-bit sum)
    vp2.dvMinZ = 0.0f;
    vp2.dvMaxZ = 1.0f;

    hr = Com_Slot<HRESULT(__stdcall *)(void *, D3DVIEWPORT2 *)>(vp, 0x44)(vp, &vp2); // SetViewport2
    if (hr != 0) {
        Stratosphere_FatalErrorBox(kStr_54540c, D3DApp_ErrorToString(hr));
        App_Shutdown();
        return 0;
    }

    pInfo = (uint8_t *)(uintptr_t)*g_p_5749b8; // 0x0042547d-83
    dev = *(void **)(pInfo + 0x10);
    hr = Com_Slot<HRESULT(__stdcall *)(void *, void *)>(dev, 0x34)(dev, vp); // SetCurrentViewport (0x0042548e CALL [ECX+0x34])
    if (hr != 0) {
        Stratosphere_FatalErrorBox(kStr_5453ec, D3DApp_ErrorToString(hr));
        App_Shutdown();
        return 0;
    }

    *ppViewport = vp;                                // 0x004254c5 (before the CALL, asm-verified)
    // 0x004254c2-08: PUSH vp; PUSH [pInfo+0xc]; 004254cd MOV ECX,[pInfo+0xda4];
    // 004254d4 MOV EDX,[pInfo+0x8]; CALL 0x004a79c0 (RET 8). review 1126 #36:
    // fastcall with EDX = *(void **)(pInfo + 0x8) modelled too (the 1998 body
    // leaves both registers dead, but they are live at the first vtable call).
    // [pInfo+0xc] is the g_pD3DDevice_5fd48c slot itself.
    pInfo = (uint8_t *)(uintptr_t)*g_p_5749b8;
    int32_t initRes = Explore_InitD3DDefaultMatricesAndStates(
        *(void **)(pInfo + 0xda4),                   // ECX
        *(void **)(pInfo + 0x8),                     // EDX (004254d4)
        *(void **)(pInfo + 0xc),                     // pDevice = [0x005fd48c]
        vp);                                         // pParam2
    if (initRes == 0) {
        Stratosphere_FatalErrorBox(kStr_5453d8);
        App_Shutdown();
        return 0;
    }
    return 1;
}
RE_REPLACE_SIG(0x00425360, Stratosphere_CreateD3DViewport, "d3dapp.cpp", "83ec385355");

// ---------------------------------------------------------------------
// 0x00425510: __fastcall(LPDIRECT3DVIEWPORT2 *ppViewport ECX), plain RET.
// Releases the viewport interface and clears the slot; always returns 1.
// ---------------------------------------------------------------------
int __attribute__((fastcall)) Stratosphere_ReleaseD3DViewport(LPDIRECT3DVIEWPORT2 *ppViewport)
{
    LPDIRECT3DVIEWPORT2 vp = *ppViewport;            // 0x00425513 MOV EAX,[ESI] (no NULL guard on ppViewport)
    if (vp != NULL) {                                // 0x00425515 TEST EAX,EAX
        vp->Release();                               // vtable +0x08
        *ppViewport = NULL;
    }
    return 1;
}
RE_REPLACE_SIG(0x00425510, Stratosphere_ReleaseD3DViewport, "d3dapp.cpp", "568bf18b06");

// ---------------------------------------------------------------------
// 0x00425530 D3D_Present (M089d reply name: Stratosphere_PresentBackBuffer-
// WithCursor; canonical name per V089 row / RE_NOTES table / display_map,
// and Ghidra's live name): __fastcall(uint32_t flags ECX; caller's EDX is
// passed through untouched to the tail CALL 0x00422750 at 0x0042555b), plain
// RET (0x00425568/0x004256b0/0x00425851/0x0042585c). 813 B, body read IN
// FULL this session (decomp/strat_all.asm lines 49733..49986; callee RET n
// re-read too: 0x00429010 RET 0x8 @0x00429057, 0x00429060 RET 0x10
// @0x004293ef). This REPLACES the texture_restore.cpp wrap of Hook_Present
// (11 B prologue a1e04b5700 plus SUB ESP,0x3c8) exactly like chunk 2 did for
// 0x00422750: the lost-surface watch now brackets the rebuilt body via the
// exported TextureRestore_PresentBegin/End shims, one hook per address.
// NOT TESTABLE: live DDraw surface COM (IsLost/Restore/Flip/Blt) + the
// 0x178-byte cursor manager; selftest would hang on the cursor worker CS.
// Frame: SUB ESP,0x3c8 + PUSH ESI/EDI; int slots frame+0x8 / frame+0xc =
// the two rect counts; RECT[30] arrays at frame+0x10 (dst/blt-dst, also the
// fullscreen scratch) and frame+0x1f0 (src/blt-src) - contiguous, same
// layout as ShowBBRects (SetRect LEAs 0x004256cc [ESP+0x1fc]/F-0xc and
// 0x004256fe [ESP+0x1c]/F-0xc; MergeRectLists out EDX 0x00425723 [ESP+0x200] (slot E-0x1e0)
// [ESP+0x200]/F-0x10 = 0x1f0 exactly, i.e. NO skew at THIS site, unlike the
// 0x00422750 site - see the corrected note at :9377). The merged rects are
// read back from the SAME slot they were written (copy src 0x00425733,
// blit src 0x00425807: both [ESP+0x1f0]/F).
// Gates: cursor mgr [0x00574be0]==0 -> front/back non-null -> tail CALL
// 0x00422750 (ECX=flags, EAX=result returned) else return 0 (0x00425852);
// cursor != NULL -> [0x005fe3a0] (g_D3DAppDeviceReady) && [0x005fe22c] &&
// [0x005fe230] non-null else 0. [0x005fe364] (g_unk_5fe364) != 0 =
// fullscreen: IsLost(vtbl+0x60)/Restore(+0x6c) on front, back, gui
// 0x005fe238 - NO null guard on gui/render (0x004255ce/0x004255e8 deref
// straight), render 0x005fe234 only when != back; then FlipWith-
// SoftwareCursor 0x004e2d50 (ECX=mgr, back, flag=(g_IsSoftwareRenderer_
// 5fdc74==0)?1:0, RET 0x8) -> g_DDResult; fail -> 0. Dirty-list rotate via
// 3 x CopyRectList 0x00429010: scratch(frame+0x10/+8) <- front(0x005fc73c/
// 0x005fd280); front <- back(0x005fd274/0x005fcf80); back <- scratch
// (0x00425640-87); g_unk_5fe248 = !g_unk_5fe248 (SETZ 0x0042568c-99);
// CALL 0x00500b00; return 1. Windowed (0x005fe364==0): flags&1 (0x004256b1)
// -> count=1 into frame+8 (MOV [ESP+0x1c],1 at 0x004256d6 after 5 SetRect
// pushes at ESP=F-0x14) + SetRect(src[0]=(0,0,w,h)) + SetRect(dst[0]=
// (ox,oy,ox+w,oy+h), ox/oy = g_D3DAppClientOrigin) and NO offset loop
// (JMP 0x0042578b); else MergeRectLists 0x00429060 (frame+8 & frame+0x1f0,
// counts/rects of both globals) + ONE CopyRectList merged->dst (count out
// frame+0xc) + in-place offset loop over dst (0x00425765-89: +0x4+=y,
// +0x0+=x, +0xc+=y, +0x8+=x) - there is NO second copy into a separate
// srcRects: the blit's src array IS the merge output. Then the same four
// IsLost/Restore checks, BlitDirtyRectsWithSoftwareCursor 0x004e3080
// (ECX=mgr; stack RET 0x10: dst, back, src, count=[frame+8] in both
// sub-paths) -> g_DDResult; fail -> 0; front <- back CopyRectList
// (0x0042582a-3f); return 1. Reply deviations fixed here: no gui/render
// NULL guards, no second srcRects copy, name D3D_Present.
struct PresentRects {
    RECT dst[30];   // frame+0x10 (windowed blt dst / fullscreen rotate scratch)
    RECT src[30];   // frame+0x1f0 (blt src = merge output directly after dst)
};
static_assert(sizeof(PresentRects) == 0x3c0, "PresentRects size");
static_assert(offsetof(PresentRects, src) == 0x1e0, "rect arrays contiguous");

static int D3D_PresentBody(uint32_t flags)
{
    PresentRects r;
    int numA = 0, numB = 0;                            // frame+0x8 / frame+0xc

    CSoftwareCursorManager *mgr = g_pSoftwareCursorManager;  // 0x00425530
    if (mgr == NULL) {                                 // 0x0042553b-3f
        if (g_pPrimarySurface_5fe22c != NULL && g_pBackBuffer_5fe230 != NULL)
            return D3DApp_ShowBackBuffer(flags);       // 0x0042555b tail CALL (EDX passthrough; body ignores it)
        return 0;                                      // 0x00425852
    }
    if (g_D3DAppDeviceReady == 0                       // 0x00425569-70
        || g_pPrimarySurface_5fe22c == NULL             // 0x00425576-7d
        || g_pBackBuffer_5fe230 == NULL)                // 0x00425583-8b
        return 0;

    if (g_unk_5fe364 != 0) {                           // 0x00425591-99: fullscreen
        if (g_pPrimarySurface_5fe22c->IsLost() != DD_OK)  // 0x0042559f-ab
            g_pPrimarySurface_5fe22c->Restore();          // 0x004255a9-b1
        if (g_pBackBuffer_5fe230->IsLost() != DD_OK)      // 0x004255b4-c1
            g_pBackBuffer_5fe230->Restore();              // 0x004255c3-cb
        if (g_pSurface_5fe238->IsLost() != DD_OK)      // 0x004255ce-db (no null guard, 0x004255d4 derefs)
            g_pSurface_5fe238->Restore();              // 0x004255dd-e5
        if (g_BackBufferSurface_5fe234 != g_pBackBuffer_5fe230) { // 0x004255e8-f5
            if (g_BackBufferSurface_5fe234->IsLost() != DD_OK)   // (no null guard)
                g_BackBufferSurface_5fe234->Restore();
        }
        HRESULT hr = CSoftwareCursorManager_FlipWithSoftwareCursor(
            mgr, (IDirectDrawSurface2 *)(void *)g_pBackBuffer_5fe230, // ddraw.h interfaces are separate structs: void* cast
            g_IsSoftwareRenderer_5fdc74 == 0 ? 1 : 0);  // 0x0042560c-27 push flag then back
        g_DDResult = hr;                               // 0x00425635
        if (hr != DD_OK)                               // 0x0042563a
            return 0;
        D3DApp_CopyRectList(&numA, r.dst, g_D3DAppFrontDirtyCount_5fc73c,
                            g_D3DAppFrontDirtyRects);  // 0x00425640-54: scratch <- front
        D3DApp_CopyRectList(&g_D3DAppFrontDirtyCount_5fc73c, g_D3DAppFrontDirtyRects,
                            g_D3DAppBackDirtyCount_5fd274, g_D3DAppBackDirtyRects); // 0x00425659-6e: front <- back
        D3DApp_CopyRectList(&g_D3DAppBackDirtyCount_5fd274, g_D3DAppBackDirtyRects,
                            numA, r.dst);              // 0x00425673-87: back <- scratch
        g_unk_5fe248 = (g_unk_5fe248 == 0);            // 0x0042568c-99
        AdvanceBackbufferPageIndex();                  // 0x0042569e
        return 1;                                      // 0x004256a3
    }

    if (flags & 1) {                                   // 0x004256b1 TEST CL,1
        numA = 1;                                      // 0x004256d6 MOV [ESP+0x1c],1 = frame+8
        SetRect(&r.src[0], 0, 0, g_5fe378, g_5fe37c);  // 0x004256c8-de lpr=[ESP+0x1fc]@F-0xc = frame+0x1f0
        SetRect(&r.dst[0], g_D3DAppClientOrigin.x, g_D3DAppClientOrigin.y,
                g_5fe378 + g_D3DAppClientOrigin.x,
                g_5fe37c + g_D3DAppClientOrigin.y);    // 0x004256e0-04 lpr=frame+0x10
    } else {                                           // 0x0042570b
        D3DApp_MergeRectLists(&numA, r.src,           // 0x00425723/2a: EDX = frame+0x1f0 = blt src slot,
                              g_D3DAppFrontDirtyCount_5fc73c, g_D3DAppFrontDirtyRects,
                              g_D3DAppBackDirtyCount_5fd274, g_D3DAppBackDirtyRects); // ECX = frame+8
        D3DApp_CopyRectList(&numB, r.dst, numA, r.src); // 0x00425733-48: ONE copy merged->dst (count -> frame+0xc)
        for (int i = 0; i < numB; i++) {               // 0x0042574d JLE skip
            r.dst[i].top += g_D3DAppClientOrigin.y;    // 0x00425765-6d
            r.dst[i].left += g_D3DAppClientOrigin.x;   // 0x00425770-75
            r.dst[i].bottom += g_D3DAppClientOrigin.y; // 0x00425778-7d
            r.dst[i].right += g_D3DAppClientOrigin.x;  // 0x00425780-86
        }
    }

    if (g_pPrimarySurface_5fe22c->IsLost() != DD_OK)    // 0x0042578b-98
        g_pPrimarySurface_5fe22c->Restore();            // 0x0042579a-a2
    if (g_pBackBuffer_5fe230->IsLost() != DD_OK)        // 0x004257a5-b2
        g_pBackBuffer_5fe230->Restore();                // 0x004257b4-bc
    if (g_pSurface_5fe238->IsLost() != DD_OK)        // 0x004257bf-cc (no null guard)
        g_pSurface_5fe238->Restore();                // 0x004257ce-d6
    if (g_BackBufferSurface_5fe234 != g_pBackBuffer_5fe230) { // 0x004257d9-e6
        if (g_BackBufferSurface_5fe234->IsLost() != DD_OK) // (no null guard)
            g_BackBufferSurface_5fe234->Restore();
    }
    HRESULT hr = CSoftwareCursorManager_BlitDirtyRectsWithSoftwareCursor(
        mgr, r.dst, (IDirectDrawSurface2 *)(void *)g_pBackBuffer_5fe230, // ddraw.h interfaces are separate structs: void* cast
        r.src, numA);                               // 0x0042581c; count = frame+8 in BOTH sub-paths
    g_DDResult = hr;                                   // 0x00425823
    if (hr != DD_OK)                                   // 0x00425828
        return 0;
    D3DApp_CopyRectList(&g_D3DAppFrontDirtyCount_5fc73c, g_D3DAppFrontDirtyRects,
                        g_D3DAppBackDirtyCount_5fd274, g_D3DAppBackDirtyRects); // 0x0042582a-3f: front <- back
    return 1;                                          // 0x00425844
}

int __attribute__((fastcall)) D3D_Present(uint32_t flags)
{
    TextureRestore_PresentBegin("Present(425530)", flags);
    int r = D3D_PresentBody(flags);
    return TextureRestore_PresentEnd(r, "Present(425530)");
}
RE_REPLACE_SIG(0x00425530, D3D_Present, "d3dapp.cpp", "a1e04b5700");

// ---------------------------------------------------------------------
// 0x00425860: thiscall-in-ECX(IDirectDrawSurface3 *front), plain RET
// (call sites 0x004216e8/0x00420aab/0x00420c62/0x00420f49). NOT TESTABLE
// (Win32 CS + surface COM GetSurfaceDesc).
// ---------------------------------------------------------------------
void __attribute__((thiscall)) SoftwareCursor_OnFrontBufferChanged(IDirectDrawSurface3 *pSurface)
{
    CSoftwareCursorManager *mgr = g_pSoftwareCursorManager; // 0x00425864 MOV ESI,[0x00574be0]
    if (mgr == NULL) {
        return;
    }
    EnterCriticalSection(&mgr->csLock);              // +0x140
    mgr->pPrimarySurface = (IDirectDrawSurface2 *)(void *)pSurface; // +0x08
    if (pSurface == NULL) {
        SetRect(&mgr->rcSurface, 0, 0, 0, 0);        // +0x10
    } else {
        DDrawUtil_GetSurfaceRect((IDirectDrawSurface2 *)(void *)pSurface, &mgr->rcSurface); // macro cursor.h:188 (0x00422100, real fn :8664)
    }
    CSoftwareCursorManager_SetClipWindow(mgr, mgr->hWndClip); // +0xFC; 0x004e2c60 (cursor.cpp)
    LeaveCriticalSection(&mgr->csLock);
    mgr->bSaveUnder1Valid = 0;                       // +0x94
}
RE_REPLACE_SIG(0x00425860, SoftwareCursor_OnFrontBufferChanged, "d3dapp.cpp", "568b35e04b");

// ---------------------------------------------------------------------
// 0x004258c0: thiscall-in-ECX(IDirectDrawSurface3 *back), plain RET.
// NOT TESTABLE (IDirectDrawSurface::GetCaps COM call).
// ---------------------------------------------------------------------
void __attribute__((thiscall)) SoftwareCursor_OnBackBufferChanged(IDirectDrawSurface3 *pSurface)
{
    CSoftwareCursorManager *mgr = g_pSoftwareCursorManager; // 0x004258c4
    if (mgr == NULL) {
        return;
    }
    mgr->pBackBuffer = (IDirectDrawSurface2 *)(void *)pSurface; // +0x0C; store BEFORE null test (0x004258cc)
    if (pSurface != NULL) {
        // 0x004258d3: LEA EDX,[ESP+0x4] -> the caps slot still holds the pushed
        // ECX (the surface pointer); GetCaps overwrites it. NO zeroing memset.
        DDSCAPS caps;
        caps.dwCaps = (DWORD)(uintptr_t)pSurface;
        pSurface->GetCaps(&caps);                    // vtable +0x38
        mgr->unk_20 = (int32_t)((caps.dwCaps >> 11) & 1); // DDSCAPS_SYSTEMMEMORY bit -> +0x20
    }
    mgr->bSaveUnder1Valid = 0;                       // +0x94 (0x004258eb)
}
RE_REPLACE_SIG(0x004258c0, SoftwareCursor_OnBackBufferChanged, "d3dapp.cpp", "51568b35e0");

// ---------------------------------------------------------------------
// 0x00425ae0: __fastcall(intptr_t value ECX), plain RET. Stores the per-
// screen mouse/input handler slot (globals.h:674 g_pMouseHandler_574b00)
// and returns 1. Pair 0x00425af0 (Flag2) is NOT in this chunk.
// ---------------------------------------------------------------------
int __attribute__((fastcall)) Stratosphere_SetAppActiveFlag1(uintptr_t value)
{
    g_pMouseHandler_574b00 = (void *)value;          // MOV [0x00574b00],ECX @0x00425ae0
    return 1;                                        // MOV EAX,1; RET
}
RE_REPLACE_SIG(0x00425ae0, Stratosphere_SetAppActiveFlag1, "d3dapp.cpp", "890d004b57");

// =====================================================================
// I103 chunk 1 (M090_reply.txt, PREP P090a/P090b/P090c/P090d/P090e,
// session 533). Six functions landed. P090a's 0x00425b00 / 0x00425cb0 are
// NOT in this chunk. Canonical names: 0x00426000 = D3DApp_ApplyWindowStyle
// (live Ghidra name, RE_NOTES:1055, display_map:368 - the reply name
// "Stratosphere_UpdateWindowStyleAndSize" is NOT adopted); 0x004267f0 =
// Stratosphere_ClearScreenBuffers (menu.cpp:4957 already RE_FUNCs it); the
// rest per the reply (Stratosphere_SetAppActiveFlag2 already in Ghidra).
// =====================================================================

// ---- macros needed by this chunk (guarded; existing repo names reused) ----
#ifndef g_nCmdLineMultiplayerCount
#endif
#ifndef g_StrCannotStartNetwork_545464
#endif
#ifndef g_StrLogoFmvName_545494
#endif
#ifndef g_StrIntroFmvName_545488
#endif
// M132b: CNetSessionFacade_Ctor (0x0041bff0) and CNetWorldSyncManager_InitAndRunWizard
// (0x0041c150) are REBUILT above, but the call sites in this WinMain-side block still
// route through the original VAs (patched) exactly as the 1998 code did -> re-open the
// RE_FUNC thunk macros here (undef'd before each rebuilt definition).
#ifndef CNetSessionFacade_Ctor
#define CNetSessionFacade_Ctor                RE_FUNC(CNetWorldSyncManager *(__attribute__((thiscall)) *)(void *), 0x0041bff0)
#endif
#ifndef CNetWorldSyncManager_InitAndRunWizard
#define CNetWorldSyncManager_InitAndRunWizard RE_FUNC(int32_t (__attribute__((thiscall)) *)(CNetWorldSyncManager *, HWND, HINSTANCE, int32_t, void *, int32_t, int32_t, int32_t), 0x0041c150)
#endif
#ifndef CNetWorldSyncManager_WaitForHostStart
#define CNetWorldSyncManager_WaitForHostStart RE_FUNC(int32_t (__attribute__((thiscall)) *)(CNetWorldSyncManager *, int32_t *, int32_t *), 0x0041c4f0) // rebuilt CNetWorldSyncManager_WaitForHostStart, RET 0x8 (:4119)
#endif
// Smacker player methods: rebuilt in smack_player.cpp; call through the
// original VAs (hooked). Self = the stack player object (LEA [ESP+0x298]).
#ifndef CSmackMoviePlayer_Constructor
#define CSmackMoviePlayer_Constructor  RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x0051d2f0) // plain RET @0x00425f6e
#endif
#ifndef CSmackMoviePlayer_Destructor
#define CSmackMoviePlayer_Destructor   RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x0051d310) // plain RET @0x00425fe2
#endif
#ifndef CSmackMoviePlayer_InitDisplayAndSurfaces
#define CSmackMoviePlayer_InitDisplayAndSurfaces RE_FUNC(int (__attribute__((thiscall)) *)(void *, void *, void *, int, int), 0x0051d320) // RET 0x10 @0x00425f9c
#endif
#ifndef CSmackMoviePlayer_PlayMovieFile
#define CSmackMoviePlayer_PlayMovieFile RE_FUNC(int (__attribute__((thiscall)) *)(void *, const char *, int), 0x0051d880) // RET 8 @0x00425fb2/0x00425fc8
#endif
#ifndef CSmackMoviePlayer_Cleanup
#define CSmackMoviePlayer_Cleanup      RE_FUNC(void (__attribute__((thiscall)) *)(void *, int), 0x0051dcd0) // RET 4 @0x00425fd6
#endif
#ifndef VFS_NotifyWrite
#define VFS_NotifyWrite RE_FUNC(void (__attribute__((fastcall)) *)(CVirtualFile *, int32_t), 0x004de2c0) // ECX=pFile, EDX=nWritten, plain RET (modelmgr.cpp:79 "no ADD ESP @0x004cef52")
#endif

// NEW TYPE: the {w,h} holder D3DApp_ApplyWindowStyle reads through ECX
// (MOV EAX,[ECX+8] / MOV ECX,[ECX+4] @0x00426037-3a).
struct WindowSizeConfig {
    int unk_00; // +0x00 (not read in this function)
    int width;  // +0x04
    int height; // +0x08
};
static_assert(sizeof(WindowSizeConfig) == 0x0c, "WindowSizeConfig size");
static_assert(offsetof(WindowSizeConfig, width) == 0x04, "WindowSizeConfig width");
static_assert(offsetof(WindowSizeConfig, height) == 0x08, "WindowSizeConfig height");

// 0x00425af0: __fastcall(uintptr_t flag ECX), plain RET. Sibling of the
// landed 0x00425ae0 Stratosphere_SetAppActiveFlag1: MOV [0x00574a7c],ECX
// (g_pKeyHandler_574a7c, globals.h:665) then MOV EAX,1; RET (12 B, V090
// row confirmed + Ghidra-renamed this VA). Self-tested.
int __attribute__((fastcall)) Stratosphere_SetAppActiveFlag2(uintptr_t flag)
{
    g_pKeyHandler_574a7c = (void *)flag;
    return 1;
}
RE_REPLACE_SIG(0x00425af0, Stratosphere_SetAppActiveFlag2, "d3dapp.cpp", "890d7c4a57");

// 0x00425d80: __cdecl(void), plain RET (EAX = 1 success / 0 failure).
// Command-line multiplayer startup: no-op success when [0x00574b58] <= 1
// (JLE @0x00425d88). Else allocate the 0x90 facade on the game heap
// (PUSH 0x90 / CALL 0x00523420 @0x00425d8e, store [0x00574644] even on ctor
// failure @0x00425da8-AC), run the connection wizard 0x0041c150 (stack:
// 0, hInst[0x005749c0], 1, 0x005bd928, count, 1, 0 @0x00425dc3-d0, ECX =
// facade), wait for the host start 0x0041c4f0 (this, &0x00544e94,
// &local @0x00425df0-ff; local = SETNZ([0x005be600] != 1) @0x00425dec),
// then fog mode = local ? 2 : 1 with -1.0f/-1.0f via 0x004d4e30
// (ECX=0x005be600 @0x00425e2f-34). Wizard/wait failure: MessageBoxA(NULL,
// "Cannot startup network services.", "Error", MB_ICONHAND) + 0x0041ce00
// teardown, return 0. ASM-CHECKED IN FULL this session (size 235,
// 0x00425d80..0x00425e6a). NOT self-testable (heap + DirectPlay wizard +
// MessageBox).
int __cdecl Stratosphere_InitCommandLineMultiplayer(void)
{
    if (g_nCmdLineMultiplayerCount <= 1) {          // CMP/JLE @0x00425d81-88
        return 1;                                   // 0x00425e64
    }
    void *pMem = Mem_Alloc(0x90);                   // 0x00425d8e-98 (cdecl, ADD ESP,4)
    if (pMem != NULL) {
        g_NetSession_574644 = CNetSessionFacade_Ctor(pMem); // CNetSessionFacade_Ctor, ECX = pMem @0x00425d9f-01
    } else {
        g_NetSession_574644 = NULL;               // XOR EAX,EAX; MOV [0x574644] @0x00425da8-ac
    }
    if (g_NetSession_574644 != NULL) {            // 0x00425db1
        if (CNetWorldSyncManager_InitAndRunWizard(g_NetSession_574644, (HWND)0, g_AppHInstance_5749c0, 1,
                         g_GameClockObj_5bd928, g_nCmdLineMultiplayerCount, 1, 0) != 0) { // @0x00425db7-d4
            uint32_t bFogEnabled = (uint32_t)(*(int32_t *)g_FogTableManager_5be600 != 1); // SETNZ @0x00425de3-ec
            if (CNetWorldSyncManager_WaitForHostStart(g_NetSession_574644, &g_WorldId_544e94, (int32_t *)&bFogEnabled) != 0) { // 0x00425df0-ff
                CFogTableManager_SetFogParametersIfChanged(g_FogTableManager_5be600,
                    (bFogEnabled != 0) ? 2 : 1, -1.0f, -1.0f); // SETNZ+INC EDX, PUSH 0xbf800000 x2 @0x00425e18-34
                return 1;                           // 0x00425e39
            }
            CNetWorldSyncManager_ShutdownAndDestroyGlobal(&g_NetSession_574644, 0); // 0x00425e0f
            return 0;                               // 0x00425e14
        }
    }
    // 0x00425e40-4e: IAT [0x006006c8] MessageBoxA(NULL, 0x545464, 0x5424a0, 0x10)
    MessageBoxA(NULL, g_StrCannotStartNetwork_545464, g_StrErrorCaption_5424a0, MB_ICONHAND);
    CNetWorldSyncManager_ShutdownAndDestroyGlobal(&g_NetSession_574644, 0);         // 0x00425e5b
    return 0;                                       // 0x00425e60
}
RE_REPLACE_SIG(0x00425d80, Stratosphere_InitCommandLineMultiplayer, "d3dapp.cpp", "51833d584b");

// 0x00425e70: __fastcall(void *this_ptr ECX; the original keeps it in EBX),
// plain RET (ADD ESP,0x3748 epilogue @0x00425feb). Builds "<prefix>logo.fmv"
// and "<prefix>intro.fmv" from the exe sprintf 0x00528320 + inline strcat
// (0x00425e7a-00425f25), ofs.cBytes = 0x88 (0x00425f0f), and when
// [0x005b78cc] != 0 AND [0x00544e90] != 0 (0x00425f05/0x00425f14) and either
// OpenFile(..., OF_EXIST) succeeds (0x00425f2b-61), constructs the 0x34c0
// Smacker player (0x0051d2f0 @0x00425f67), sets the cooperative level
// (ECX=[0x005b89c0], EDX=1 @0x00425f73), inits display/surfaces
// (Init args: [0x005b89c0], EBX(=this_ptr), 0x280, 0x1e0 @0x00425f83-9c),
// plays logo (flag 0, 0x00425fa1) then intro (flag 1, 0x00425fb7),
// Cleanup(1) 0x0051dcd0, Destructor 0x0051d310. Self-test drives the path
// formatting + early-out; the active branch was read IN FULL against
// decomp/strat_all.asm 50619-50644 this session.
void __attribute__((fastcall)) Stratosphere_PlayIntroFMVs(void *this_ptr)
{
    OFSTRUCT ofs;
    char logoPath[256];                             // ESP+0x98 in the original frame
    char introPath[256];                            // ESP+0x198
    uint8_t player[0x34c0];                         // SmackPlayerFrame 0x34C0 (menu.cpp:5676)

    CRT_sprintf(logoPath, g_szCdPrefix_5f0000);     // CALL 0x00528320 + inline SCASB/MOVSB
    strcat(logoPath, g_StrLogoFmvName_545494);
    CRT_sprintf(introPath, g_szCdPrefix_5f0000);
    strcat(introPath, g_StrIntroFmvName_545488);
    ofs.cBytes = 0x88;                              // 0x00425f0f
    if (g_bCutscenesEnabled_5b78cc != 0 && g_dwCutscenesConfig_544e90 != 0) {
        if (OpenFile(logoPath, &ofs, OF_EXIST) != HFILE_ERROR ||
            OpenFile(introPath, &ofs, OF_EXIST) != HFILE_ERROR) {
            CSmackMoviePlayer_Constructor(player);  // ECX = player @0x00425f67
            D3DApp_SetCooperativeLevel(g_pD3DApp_5b89c0, 1); // ECX=[0x005b89c0], EDX=1 @0x00425f73
            CSmackMoviePlayer_InitDisplayAndSurfaces(player, (void *)g_pD3DApp_5b89c0,
                this_ptr, 640, 480);                // PUSH 0x1e0/0x280/EBX/[0x5b89c0] @0x00425f83-9c
            CSmackMoviePlayer_PlayMovieFile(player, logoPath, 0);  // 0x00425fa1
            CSmackMoviePlayer_PlayMovieFile(player, introPath, 1); // 0x00425fb7
            CSmackMoviePlayer_Cleanup(player, 1);   // 0x00425fcd
            CSmackMoviePlayer_Destructor(player);   // 0x00425fe2
        }
    }
}
RE_REPLACE_SIG(0x00425e70, Stratosphere_PlayIntroFMVs, "d3dapp.cpp", "b848370000");

// 0x00426000: __fastcall(WindowSizeConfig * ECX, no stack args), plain RET.
// ASM-CHECKED IN FULL this session (156 B): guard [0x00574990] (g_hWnd);
// style = [0x00544e8c] != 0 ? 0x90000000 : (([0x00544ea8] != 0 ? WS_POPUP
// : 0) | WS_VISIBLE) via the NEG/SBB/AND/ADD chain @0x00426021-31; SetRect
// (IAT [0x00600730]) from [ECX+4]/[ECX+8]; AdjustWindowRectEx (IAT
// [0x00600788], bMenu=0, exStyle=0); SetWindowLongA GWL_STYLE (IAT
// [0x006006c0]); SetWindowPos (IAT [0x006006b0]) HWND_TOPMOST, size =
// adjusted rect extents, SWP_NOZORDER. NOT self-testable (USER32 window
// APIs); matches RE_NOTES:1055 and display_map:368.
void __attribute__((fastcall)) D3DApp_ApplyWindowStyle(WindowSizeConfig *pCfg)
{
    RECT rc;
    if (g_hWnd == NULL) {                           // 0x00426000-0a
        return;
    }
    DWORD dwStyle;
    if (g_FullscreenFlag != 0) {                    // 0x00426010-1f
        dwStyle = WS_POPUP | WS_VISIBLE;            // 0x90000000
    } else {
        dwStyle = (g_DWord_544ea8 != 0 ? WS_POPUP : 0) | WS_VISIBLE; // 0x00426021-31
    }
    SetRect(&rc, 0, 0, pCfg->width, pCfg->height);  // IAT [0x00600730] @0x00426048
    AdjustWindowRectEx(&rc, dwStyle, FALSE, 0);     // IAT [0x00600788] @0x00426058
    g_IAT_SetWindowLongA(g_hWnd, GWL_STYLE, (LONG)dwStyle); // IAT [0x006006c0] @0x00426068
    g_IAT_SetWindowPos(g_hWnd, HWND_TOPMOST, 0, 0,  // IAT [0x006006b0] @0x00426091
        rc.right - rc.left, rc.bottom - rc.top, SWP_NOZORDER);
}
RE_REPLACE_SIG(0x00426000, D3DApp_ApplyWindowStyle, "d3dapp.cpp", "a190495700");

// 0x004267f0: __cdecl(void), plain RET @0x00426887 (the checker "RET 0x4"
// in the V090 row is range bleed past the body - verified this session).
// ASM-CHECKED IN FULL: when [0x005fe230] (g_pBackBuffer_5fe230) != NULL,
// three 8-attempt retry loops (MOV ESI,8 reloaded per loop): colour-fill
// Blt vtable +0x14 with rect 0x005b9e60 (g_pScreenRect_5b9e60), flags
// 0x1000400, DDBLTFX on stack (dwSize 0x64 @ESP+4, dwFillColor 0 @ESP+0x54
// - no other fields initialised, kept); D3D_Present (0x00425530, ECX=1
// per attempt @0x00426844) until nonzero; colour-fill Blt again (surface
// global re-read on every retry except the first Blt of loop 1, which uses
// the entry load - same value, nobody writes it in between). NOT
// self-testable (DDraw COM + cursor manager via D3D_Present).
void __cdecl Stratosphere_ClearScreenBuffers(void)
{
    if (g_pBackBuffer_5fe230 != NULL) {              // 0x004267f0-0a
        DDBLTFX bltfx;
        bltfx.dwSize = 0x64;                        // 0x00426801
        bltfx.dwFillColor = 0;                      // 0x00426809

        int retries = 8;                            // 0x00426811
        for (;;) {
            void *surf = (void *)g_pBackBuffer_5fe230;
            Surf_Blt_t pfnBlt = ((Surf_Blt_t *)(*(void ***)surf))[5]; // CALL [ECX+0x14] @0x00426833
            if (pfnBlt(surf, g_pScreenRect_5b9e60, NULL, NULL,
                DDBLT_COLORFILL | DDBLT_WAIT, &bltfx) == DD_OK) {
                break;                              // 0x00426838
            }
            if (--retries <= 0) break;              // DEC/TEST/JG @0x0042683a-3d
        }

        retries = 8;                                // 0x0042683f
        while (D3D_Present(1) == 0) {               // MOV ECX,1 / CALL 0x00425530 @0x00426844-49
            if (--retries <= 0) break;              // 0x00426852-55
        }

        retries = 8;                                // 0x00426857
        for (;;) {
            void *surf = (void *)g_pBackBuffer_5fe230;
            Surf_Blt_t pfnBlt = ((Surf_Blt_t *)(*(void ***)surf))[5]; // @0x00426877
            if (pfnBlt(surf, g_pScreenRect_5b9e60, NULL, NULL,
                DDBLT_COLORFILL | DDBLT_WAIT, &bltfx) == DD_OK) {
                return;                             // 0x0042687c -> POP ESI; ADD ESP,0x64; RET
            }
            if (--retries <= 0) break;              // 0x0042687e-81
        }
    }
}
RE_REPLACE_SIG(0x004267f0, Stratosphere_ClearScreenBuffers, "d3dapp.cpp", "a130e25f00");

// ---- M142l-6 gap LAB cluster 0x00426890/0x004268b0/0x00426910 (asm lines
// 51321-51352 of decomp/strat_all.asm read IN FULL this session). Registered as a
// (handler, recorder) callback pair by the 0x004260a0 frame handler at 00426454/59
// (PUSH 0x4268b0; PUSH 0x426890 - inside that body, rebuilt below with this batch). ----
typedef void (__attribute__((fastcall)) *ModalCallback_dc)(uint32_t code); // = dialogs.cpp:39 ModalCallback
void __attribute__((fastcall)) ShowOkModalDialog(const char *msg, int fontIdx, ModalCallback_dc callback); // 0x004fd390, rebuilt+hooked in dialogs.cpp:460 (signature verified there)

// 0x00426890: disconnected-player recorder (asm 51321-51327). fastcall: the id is in
// EDX (the pushed slot is only popped - RET 0x4, ECX and the stack slot never read);
// g_DisconnectedPlayerIds (int32_t[32], explore.cpp:68) [g_nDisconnectedPlayerCount] =
// id, count++, return 1.
int32_t __attribute__((fastcall)) D3DApp_AddDisconnectedPlayerId(uint32_t ecxArg, uint32_t playerId, uint32_t stackArg) {
    (void)ecxArg; (void)stackArg;                     // 00426890 reads no ECX / no [ESP+4]
    ((int32_t *)(uintptr_t)0x005b7a68u)[g_nDisconnectedPlayerCount] = (int32_t)playerId; // MOV [EAX*4+0x5b7a68],EDX @00426895 (DisconnectedIdsArray = int32_t[32], explore.cpp:68; the globals.h macro needs that typedef, not visible here)
    g_nDisconnectedPlayerCount = g_nDisconnectedPlayerCount + 1;              // INC [0x005bdd84] @0042689c-9d
    return 1;                                                                  // 004268a2 / RET 4
}
RE_REPLACE_SIG(0x00426890, D3DApp_AddDisconnectedPlayerId, "d3dapp.cpp", "a184dd5b00");

static void __attribute__((fastcall)) D3DApp_ConnectionLostModalDone(uint32_t code) {
    (void)code;                                          // 00426910: plain RET, no arg use
    if (g_DWord_544ea8 != 0)                             // MOV/TEST @00426910-17
        g_frameHandler_5b89b0 = RE_FUNC(void *, 0x004266c0); // MOV [0x5b89b0],0x4266c0 @00426919
    else
        DestroyWindow(g_D3DAppHwnd);                     // PUSH [0x5fd480]; CALL [0x006006cc] @00426924-2a; IAT named at d3dapp.cpp:636
}
// 0x00426910: the ShowOkModalDialog callback of 0x004268b0 (asm 51353-51364): same
// g_DWord_544ea8 gate -> frame handler 0x004266c0, else DestroyWindow(g_D3DAppHwnd).
RE_REPLACE_SIG(0x00426910, D3DApp_ConnectionLostModalDone, "d3dapp.cpp", "a1a84e5400");

// 0x004268b0 (asm 51328-51352): the "Connection lost." path. gate1
// g_missionStateFlag1_574b1c == 0 -> ShowOkModalDialog("Connection lost." @0x0054554c
// (Ghidra read_memory this session), fontIdx 0, callback 0x00426910) then flag=1
// (004268c0 MOV ECX,0x54554c / XOR EDX / PUSH 0x426910 / CALL 0x004fd390).
// gate1 != 0 -> g_DWord_544ea8 != 0: frame handler = 0x004266c0 (004268e3) and
// flag=1; else DestroyWindow(g_D3DAppHwnd) (004268f3-f9) and flag=1. Always returns 1.
int32_t D3DApp_HandleConnectionLost(void) {
    if (g_missionStateFlag1_574b1c == 0) {              // 004268b0-87 JNZ skips the dialog
        ShowOkModalDialog((const char *)(uintptr_t)0x0054554cu, 0,
                          (ModalCallback_dc)&D3DApp_ConnectionLostModalDone); // 004268c5 CALL 0x004fd390
        g_missionStateFlag1_574b1c = 1;                 // 004268cf
        return 1;                                       // 004268ca
    }
    if (g_DWord_544ea8 != 0) {                          // 004268d5-8dc
        g_frameHandler_5b89b0 = RE_FUNC(void *, 0x004266c0); // 004268e3
        g_missionStateFlag1_574b1c = 1;                 // 004268ed
        return 1;                                       // 004268de
    }
    DestroyWindow(g_D3DAppHwnd);                        // 004268f3-8f9 CALL [0x006006cc]
    g_missionStateFlag1_574b1c = 1;                     // 00426904
    return 1;                                           // 004268ff
}
RE_REPLACE_SIG(0x004268b0, D3DApp_HandleConnectionLost, "d3dapp.cpp", "a11c4b5700");

// 0x00426940: __cdecl(CVirtualFile *pFile, const char *fmt, ...), plain RET.
// LEA ECX,[ESP+0x10] (va_list address) / PUSH ECX / PUSH EDX(fmt) / MOV
// ECX,ESI(pFile) / CALL [EAX+0x14] (vtable slot 5 = formatted write, thiscall
// RET 8) @0x00426940-54; then MOV EDI,EAX, ECX=ESI, EDX=EDI, CALL
// 0x004de2c0 (VFS_NotifyWrite, fastcall RET 0) and return EAX=EDI
// (0x00426957-66). Self-tested (mock vtable slot 5).
int __cdecl VFile_PrintfFormatted(CVirtualFile *pFile, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    typedef int (__attribute__((thiscall)) *VFile_Vprintf_t)(CVirtualFile *, const char *, va_list);
    VFile_Vprintf_t pfnVprintf = (VFile_Vprintf_t)((uintptr_t *)pFile->vtable)[5]; // +0x14
    int res = pfnVprintf(pFile, fmt, args);
    va_end(args);
    VFS_NotifyWrite(pFile, res);                    // 0x0042695b
    return res;
}
RE_REPLACE_SIG(0x00426940, VFile_PrintfFormatted, "d3dapp.cpp", "8b54240856");

// Macros the later 0x00428xxx block also defines; SAME token sequences, benign
// redefinition there (precedent :12273-12277) - the 0x00426ab0 body below needs
// them first:
#include "loading_bar.h"   // CLoadingProgressBar (re-included harmlessly at :14568)
#define CLoadingProgressBar_Destructor \
    RE_FUNC(void (__attribute__((thiscall)) *)(CLoadingProgressBar *self), 0x0051c090)
#define Res_LayoutSelect \
    RE_FUNC(void (__attribute__((fastcall)) *)(int32_t), 0x00477b80) // resolution.cpp:119 hooked; ECX = width, plain RET
#define Explore_InitCutsceneWorld \
    RE_FUNC(int (__cdecl *)(void), 0x004ac990) // explore.cpp:5072; 6-byte thunk b9 01000000 / JMP 0x004aa6d0; the CALL below @0x00426db9 is its single caller (explore.cpp:4226)
#define CGameStatsScreen_Constructor \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *), 0x005194d0) // RET 0, EAX = object (dialogs.cpp:803 same tokens)
#define CGameStatsScreen_Destructor \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00519560) // RET 0; SAME tokens as the I103-preamble define below (benign)
#define Explore_InitGameWorld \
    RE_FUNC(int (__cdecl *)(void), 0x004aa6c0) // thunk 33 c9 (mode 0) / JMP 0x004aa6d0, explore.cpp:5064
#define Explore_FatalErrorExit \
    RE_FUNC(void (__attribute__((fastcall)) *)(const char *), 0x004ad770) // ECX = message, explore.cpp:3421; the original CONTINUES after this call
#define Explore_SyncNetworkEntitiesToPlayer \
    RE_FUNC(void (__attribute__((fastcall)) *)(int32_t), 0x004a7600) // ECX = playerSlot, explore.cpp:2660
#ifndef WindGrid_RebuildFromWindObjects
#define WindGrid_RebuildFromWindObjects RE_FUNC(void (__cdecl *)(void), 0x0045c4e0) // world.cpp:2475 (same tokens as the :11747 define, which sits inside the STRAT_STANDALONE block)
#endif
// Same tokens as the :11760/:11763 defines - those sit INSIDE the
// #ifdef STRAT_STANDALONE block (11668..12258), so the proxy build needs
// its own copy here:
#ifndef Sound_Play
#define Sound_Play RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *, int), 0x005208a0) // msound.cpp:216
#endif
#ifndef Sound_Pause
#define Sound_Pause RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *), 0x00520930) // menu.cpp:2038
#endif

// ---------------------------------------------------------------------------
// 0x00426ab0 (929 B, gap-LAB - extra_entries.tsv row 00426ab0): the display-
// mode re-apply frame step, installed into g_frameHandler_5b89b0 at 0050ac5b
// (src :12397). __cdecl(void), plain RET at 0x00426e50 (no args).
// ASM read IN FULL THIS session (decomp/strat_all.asm 51480-51740):
// saves the pending 0x5ef17c/0x5ef184 pair (the E-0x2c slot is written by
// MOV [ESP+0x4],EAX at 00426ab9 AFTER PUSH EBX - ESP = E-0x30 there, not
// E-0x28), zeroes g_EmbedDegrade1, seeds the pair for mode 0, applies the
// options, re-runs the DirectDrawEnumerateA Hw/Sys pair when neither flag is
// set, builds the 0x18-byte D3DAppCreateParams in the frame block E-0x18..
// E-0x04 (mode switch 00426b37-56 = the same SETNZ/DEC/AND idiom as
// Stratosphere_BuildDisplayConfig :12418), and the skip-switch at 00426b91-bd8
// (see the if below). Full path: cursor destroy, black-backdrop show, buffer
// clear, D3D destroy, window restyle + SetRect/AdjustWindowRectEx/SetWindowPos
// (style chain identical to D3DApp_ApplyWindowStyle :13031), DDrawCreate +
// InitD3DAndClipper on the same &req (the original passes LEA ECX,[ESP+0x24] =
// &E-0x18 to BOTH: their int* / D3DAppCreateParams* params are the same block),
// "D3D Init failed." box + App_Shutdown on failure, backdrop hide (reached
// from both success and an App_Shutdown that returns - the original falls
// through at 00426cca), g_bSoftwareBlit by mode. Shared tail (00426cf0, the
// skip path joins here): screen size words from g_D3DAppModeTable[idx]
// (WORD loads at idx*16 +0/+4), software-cursor reload, layout select, the
// software-renderer global trio, fog globals + SetFogParametersIfChanged(0,
// -1.0f, -1.0f), Explore_InitCutsceneWorld, restore the saved pair,
// CCameraController+0x38 = 1 (mode38, camera.cpp:649), Sound_Play(g_hMusic
// Stream, -1) / Sound_Pause(0x5bc1f0) when the music volume index is 0,
// FM_ClearMouse, game mode 2, frame handler -> 0x00426580
// (Menu_FrameStep_00426580), mission-state flags cleared, the loading
// progress bar destroyed + freed, [0x00574be4] cleared. No FPU instructions
// in the body (float constants are pushed as bit patterns) - no x87expr replay.
void __cdecl D3DApp_DisplayModeReapplyFrameStep(void)
{
    // 00426ab3/00426ac5: pending-mode pair saved (restored at 00426dc7/00426dcd).
    int32_t saved_5ef17c = RE_GLOBAL(int32_t, 0x005ef17c);  // E-0x2c slot (00426ab9)
    int32_t saved_5ef184 = RE_GLOBAL(int32_t, 0x005ef184);  // EBP slot
    g_EmbedDegrade1 = 0;                                    // 00426acf
    if (g_DisplayModeSetting_5ef188 == 0) {                 // 00426acc/00426ad5 JNZ 00426aee
        RE_GLOBAL(int32_t, 0x005ef184) = 2;                 // 00426adc
        RE_GLOBAL(int32_t, 0x005ef17c) = 1;                 // 00426ae6
    }
    GameOptions_ApplyToEngineGlobals(g_OptionsLive_5ef048); // 00426af3-8 CALL 0x004f43a0, ECX = 0x5ef048
    if (g_RenderFlag78 == 0 && g_ddEnumDone_574b84 == 0) {  // 00426afd / 00426b05
        g_ddEnumFlag_5fe3a4 = 0;                            // 00426b13 (before the call)
        DDraw_DirectDrawEnumerateA(CB_DDENUMCAPSHW_00424870, NULL); // 00426b0d-19 (CALL 0x00527e66)
        if (g_ddEnumFlag_5fe3a4 == 0) {                     // 00426b1e
            DDraw_DirectDrawEnumerateA(CB_DDENUMCAPSSYS_00424760, NULL); // 00426b26-2c
        }
        g_ddEnumDone_574b84 = 1;                            // 00426b31
    }

    // 00426b37-00426b8d: the 0x18-byte request block at E-0x18 (the same
    // D3DAppCreateParams layout as :9547): mode switch, then the four cell
    // stores at [ESP+0x28..0x38] (ESP = E-0x3c) fill +0x04..+0x14.
    D3DAppCreateParams req;
    if (g_DisplayModeSetting_5ef188 == 1) {                 // 00426b3c CMP EAX,EDI / 00426b3e
        req.mode_type = 2;                                  // 00426b40
    } else {
        req.mode_type = (g_DisplayModeSetting_5ef188 == 2) ? 3 : 0; // SETNZ/DEC/AND 00426b4a-56
    }
    req.width          = g_ViewportWidth_5749a8;            // E-0x14 00426b60/00426b81
    req.height         = g_ViewportHeight;                  // E-0x10 00426b65/00426b85
    req.bpp            = g_TextureDepthBits;                // E-0x0c 00426b6b/00426b89
    req.use_saved_mode = g_FullscreenFlag;                  // E-0x08 00426b5a/00426b77
    req.allow_hw       = g_Accel3DEnabled;                  // E-0x04 00426b7b/00426b8d

    // 00426b71-00426bd8 skip-switch: the gate at 00426b9b is evaluated when
    // g_ddEnumFlag_5fe3a4 == 0 (00426b91 JZ) OR g_RenderFlag78 != 0 (the
    // 00426b99 JZ to 00426bde is NOT taken); it diverts to the shared tail at
    // 00426cf0 when w/h/bpp equal g_CurrentMode_5fe354, exactly one of
    // g_pDDPalette_574984 / g_bWindowedMode_574b44 is zero (00426bb3-00426bcc),
    // g_UseLowResRenderTarget == 0 (00426bce) and g_Accel3DEnabled == 0
    // (00426bd6/00426bd8 JZ 00426cf0 - THIS session's read; the RE_NOTES
    // session-573 map's "574b74 != 0" is corrected here).
    bool reapply = true;
    if ((g_ddEnumFlag_5fe3a4 == 0 || g_RenderFlag78 != 0) &&
        req.width == g_CurrentMode_5fe354.width &&
        req.height == g_CurrentMode_5fe354.height &&
        req.bpp == g_CurrentMode_5fe354.bpp &&
        ((g_pDDPalette_574984 == nullptr) != (g_bWindowedMode_574b44 == 0)) &&
        g_UseLowResRenderTarget == 0 && g_Accel3DEnabled == 0) {
        reapply = false;
    }
    if (reapply) {
        SoftwareCursor_Destroy();                           // 00426bde CALL 0x00428320
        g_D3DAppAllowSW_5fe394 = g_RenderFlag78;            // 00426be3-beF (EDX then store)
        BlackBackdropWindow_ShowFullscreen(
            g_pD3DApp_5b89c0, g_FullscreenFlag);            // 00426bf5-fb CALL 0x00428880
        D3DApp_ClearBuffers();                              // 00426c00 CALL 0x00421950
        D3DApp_Destroy();                                   // 00426c05 CALL 0x00422ca0
        if (g_hWnd != NULL) {                               // 00426c0a JZ 00426c97
            DWORD style;
            if (g_FullscreenFlag != 0) {                    // 00426c16/00426c1c
                style = WS_POPUP | WS_VISIBLE;              // 00426c1e
            } else {
                style = (g_DWord_544ea8 != 0 ? WS_POPUP : 0) | WS_VISIBLE; // 00426c25-35 NEG/SBB/AND/ADD
            }
            RECT rc;
            SetRect(&rc, 0, 0, req.width, req.height);      // IAT [0x00600730] @00426c4c (rect at E-0x28)
            AdjustWindowRectEx(&rc, style, FALSE, 0);       // IAT [0x00600788] @00426c5a
            g_IAT_SetWindowLongA(g_hWnd, GWL_STYLE, (LONG)style); // IAT [0x006006c0] @00426c6a (PUSH -0x10)
            g_IAT_SetWindowPos(g_hWnd, HWND_TOPMOST, 0, 0,  // IAT [0x006006b0] @00426c91
                rc.right - rc.left, rc.bottom - rc.top, SWP_NOZORDER); // SUBs @00426c7e/00426c87; uFlags = PUSH 0x4 @00426c84 (SWP_SHOWWINDOW would be 0x40)
        }
        D3DApp_DDrawCreate((int *)&req);                    // 00426c97-9b LEA ECX,[E-0x18]; CALL 0x004205f0
        if (Stratosphere_InitD3DAndClipper(&req) == 0) {    // 00426ca0-a4 same cell; TEST/JNZ 00426cca
            BlackBackdropWindow_Hide(g_pD3DApp_5b89c0);     // 00426cb3 CALL 0x004288e0
            Stratosphere_FatalErrorBox(kStr_5452f0);        // 00426cbd "D3D Init failed." (W11 (a) box)
            App_Shutdown();                                 // 00426cc5; the original falls through if it returns
        }
        BlackBackdropWindow_Hide(g_pD3DApp_5b89c0);         // 00426cd0 (both paths reach 00426cca)
        const int32_t m = g_DisplayModeSetting_5ef188;      // 00426cd5-00426ce9
        g_bSoftwareBlit_5b7fe4 = (uint8_t)((m == 1 || m == 2) ? 1 : 0);
    }

    // 00426cf0: shared tail (the skip path enters here directly).
    const int idx = g_D3DAppCurModeIndex;                   // 00426cf0 EAX,[0x5fe250]; SHL 4
    g_wPixelBpp_5bb3fc = 0x10;                              // 00426cfb MOV word 0x10
    g_nScreenWidth_5b75e0  = (int16_t)g_D3DAppModeTable[idx].width;  // 00426d04 WORD at idx*16
    g_nScreenHeight_5b7834 = (int16_t)g_D3DAppModeTable[idx].height; // 00426d0b WORD at idx*16+4
    SoftwareCursor_InitAndLoadCursors(0, 1, 1);             // 00426d12-21 ECX=0, EDX=1, PUSH 1
    if (g_pSoftwareCursorManager != NULL) {                 // 00426d2c
        CSoftwareCursorManager_SetActiveCursorSprite(
            g_pSoftwareCursorManager, g_pCursorSpriteStyle3_5b7cf4); // 00426d37 CALL 0x004e2530 RET 4
    }
    Res_LayoutSelect(g_ViewportWidth_5749a8);               // 00426d3c-42 ECX=[0x5749a8]
    if (g_IsSoftwareRenderer_5fdc74 != 0) {                 // 00426d47
        g_ClipEnabled_574afc = 1;                           // 00426d4f
        g_DebugDraw = 0;                                    // 00426d55
        g_bWindowedMode_574b44 = 1;                         // 00426d5b
    } else {
        g_ClipEnabled_574afc = 0;                           // 00426d63
        g_DebugDraw = 1;                                    // 00426d69
        g_bWindowedMode_574b44 = 0;                         // 00426d6f
    }
    const int32_t fogHead = RE_GLOBAL(int32_t, 0x005be600); // 00426d89 EAX = first dword of the fog object
    g_FogMode_00566d18 = 2;                                 // 00426d7f
    g_nGameType_5b9a1c = 2;                                 // 00426d84
    g_nBlitPage_5bc4d4 = 0;                                 // 00426d99
    g_WorldId_544e94 = 0xc;                                 // 00426d9f
    g_MissionNumber_574b30 = 0;                             // 00426da9
    g_fogModeDefault = fogHead;                             // 00426daf
    CFogTableManager_SetFogParametersIfChanged(g_FogTableManager_5be600, 0, -1.0f, -1.0f); // 00426db4 (pushes 00426d7a/00426d8e bit pattern 0xbf800000, ECX=0x5be600)
    Explore_InitCutsceneWorld();                            // 00426db9 CALL 0x004ac990
    RE_GLOBAL(int32_t, 0x005ef184) = saved_5ef184;          // 00426dc7
    RE_GLOBAL(int32_t, 0x005ef17c) = saved_5ef17c;          // 00426dcd (ECX = [ESP+0x10] at 00426dbe = E-0x2c)
    *(int32_t *)((char *)g_pCameraController_5bde80 + 0x38) = 1; // 00426dd3 [EAX+0x38]=EDI (mode38, camera.cpp:649)
    Sound_Play(g_SoundMgr_5b78c8, g_hMusicStream, -1);      // 00426dd6-e5 PUSH EDX=[0x5b85d4], PUSH -1
    if (g_MusicVolumeIdx_5ef06c == 0) {                     // 00426dea JNZ 00426e02
        Sound_Pause(g_SoundMgr_5b78c8, (void *)(uintptr_t)0x005bc1f0); // 00426df2-fd
    }
    FM_ClearMouse();                                        // 00426e02-07 (ECX=0x5b9cdc loaded, cdecl macro ignores it)
    g_GameMode_5ba2dc = 2;                                  // 00426e12
    g_frameHandler_5b89b0 = RE_FUNC(void *, 0x00426580);    // 00426e1b MOV [0x5b89b0],0x426580
    g_missionStateFlag1_574b1c = 0;                         // 00426e25
    g_missionStateFlag2_574b20 = 0;                         // 00426e2b
    if (g_pLoadingProgressBar != NULL) {                    // 00426e31 (ESI = [0x574be4] at 00426e0c)
        CLoadingProgressBar_Destructor((CLoadingProgressBar *)g_pLoadingProgressBar); // 00426e35
        crt_free(g_pLoadingProgressBar);                    // 00426e3b CALL 0x00523220 / ADD ESP,4
    }
    g_pLoadingProgressBar = NULL;                           // 00426e45
}
RE_REPLACE_SIG(0x00426ab0, D3DApp_DisplayModeReapplyFrameStep, "d3dapp.cpp", "83ec2ca17c");

// ---------------------------------------------------------------------------
// 0x004260a0 (1248 B, gap-LAB - extra_entries.tsv row 004260a0): the start-
// game frame step installed into g_frameHandler_5b89b0 at 0050a4ce (src
// :12146); headless_sim calls it directly (headless_sim.cpp:2427).
// __cdecl(void), plain RET at 0x0042657f. ASM read IN FULL THIS session
// (decomp/strat_all.asm 50711-51073; Q0025_answer.txt = hypothesis only, not
// used as evidence). Shares the 0x00426ab0 shape: req block at E-0x18
// (frame SUB ESP,0x28 + PUSH EBX/EBP/ESI -> ESP = E-0x34, cells
// [ESP+0x1c..0x30] = E-0x18..E-0x04), the same DDenum pair and the same
// skip-switch (tail at 0x00426302 taken when w/h/bpp equal g_CurrentMode,
// exactly one of palette/windowed zero, g_UseLowResRenderTarget == 0 and
// g_Accel3DEnabled == 0, entered when g_ddEnumFlag_5fe3a4 == 0 (004261a0 JZ)
// or g_RenderFlag78 != 0). Differences: it swaps the 0x74-byte
// CGameStatsScreen at g_GameStats_5bc4a8 when [0x544ea8] == 0 (004260c3-ff),
// runs the surface GetPixelFormat check instead of the fixed bpp=16 word
// (slot 0x54/4, (surf, &g_PrimaryPixelFormat) stdcall RET 8 - identical shape
// to :12118, both failures call Explore_FatalErrorExit and CONTINUE per the
// asm), sets g_nDrawPage_5b7bd4, calls Explore_InitGameWorld (not the
// cutscene one), installs the (leave 0x00426890, server-down 0x004268b0)
// pair on the net session (00426454-60, CNetWorldSyncManager_SetCallbacks
// :4660 RET 0x10 - thiscall ECX = [0x574644], pushes right-to-left
// (down, leave, join, ctx)), re-seeds the CGameClock when the session is
// alive, and ends with game mode 8 (0x0042654e MOV byte,0x8) not 2.
void __cdecl D3DApp_StartGameFrameStep(void)
{
    g_EmbedDegrade1 = 0;                                    // 004260af
    if (g_DWord_544ea8 != 0) {                              // 004260ac/004260b5 JZ 004260c3
        GameOptions_ApplyToEngineGlobals(g_OptionsLive_5ef048); // 004260b7-004260bc
    } else {
        // 004260c3-004260ff: swap the CGameStatsScreen (0x74 B) at
        // g_GameStats_5bc4a8: destruct + free the old one, then
        // Mem_Alloc(0x74); the ctor result is stored even if NULL.
        if (g_GameStats_5bc4a8 != NULL) {                   // 004260c9
            CGameStatsScreen_Destructor(g_GameStats_5bc4a8);// 004260cf CALL 0x00519560
            crt_free(g_GameStats_5bc4a8);                   // 004260d5 CALL 0x00523220 / ADD ESP,4
            g_GameStats_5bc4a8 = NULL;                      // 004260dd
        }
        void *pNew = crt_operator_new(0x74);                // 004260e3-004260ea
        if (pNew != NULL) {                                 // 004260ed
            g_GameStats_5bc4a8 = CGameStatsScreen_Constructor(pNew); // 004260f3/004260f8
        } else {
            g_GameStats_5bc4a8 = NULL;                      // 004260ff
        }
    }
    if (g_RenderFlag78 == 0 && g_ddEnumDone_574b84 == 0) {  // 00426105 / 0042610d
        g_ddEnumFlag_5fe3a4 = 0;                            // 0042611b
        DDraw_DirectDrawEnumerateA(CB_DDENUMCAPSHW_00424870, NULL); // 00426115-21
        if (g_ddEnumFlag_5fe3a4 == 0) {                     // 00426126
            DDraw_DirectDrawEnumerateA(CB_DDENUMCAPSSYS_00424760, NULL); // 0042612e-34
        }
        g_ddEnumDone_574b84 = 1;                            // 00426139
    }

    D3DAppCreateParams req;                                 // E-0x18 block, same as 0x00426ab0
    if (g_DisplayModeSetting_5ef188 == 1) {                 // 00426148 / 0042614b
        req.mode_type = 2;                                  // 0042614d
    } else {
        req.mode_type = (g_DisplayModeSetting_5ef188 == 2) ? 3 : 0; // SETNZ/DEC/AND 00426157-63
    }
    req.width          = g_ViewportWidth_5749a8;            // E-0x14 00426173/00426190
    req.height         = g_ViewportHeight;                  // E-0x10 00426178/00426194
    req.bpp            = g_TextureDepthBits;                // E-0x0c 0042617e/00426198
    req.use_saved_mode = g_FullscreenFlag;                  // E-0x08 00426167/00426184
    req.allow_hw       = g_Accel3DEnabled;                  // E-0x04 00426188/0042619c

    bool reapply = true;                                    // 004261a0-004261e7 skip-switch
    if ((g_ddEnumFlag_5fe3a4 == 0 || g_RenderFlag78 != 0) &&
        req.width == g_CurrentMode_5fe354.width &&
        req.height == g_CurrentMode_5fe354.height &&
        req.bpp == g_CurrentMode_5fe354.bpp &&
        ((g_pDDPalette_574984 == nullptr) != (g_bWindowedMode_574b44 == 0)) &&
        g_UseLowResRenderTarget == 0 && g_Accel3DEnabled == 0) {
        reapply = false;
    }
    if (reapply) {
        SoftwareCursor_Destroy();                           // 004261ed CALL 0x00428320
        g_D3DAppAllowSW_5fe394 = g_RenderFlag78;            // 004261f2-004261fe
        BlackBackdropWindow_ShowFullscreen(
            g_pD3DApp_5b89c0, g_FullscreenFlag);            // 00426204-0042620a CALL 0x00428880
        D3DApp_ClearBuffers();                              // 0042620f CALL 0x00421950
        D3DApp_Destroy();                                   // 00426214 CALL 0x00422ca0
        if (g_hWnd != NULL) {                               // 00426219 JZ 004262a8
            DWORD style;
            if (g_FullscreenFlag != 0) {                    // 00426225 / 0042622b
                style = WS_POPUP | WS_VISIBLE;              // 0042622d
            } else {
                style = (g_DWord_544ea8 != 0 ? WS_POPUP : 0) | WS_VISIBLE; // 00426234-44
            }
            RECT rc;
            SetRect(&rc, 0, 0, req.width, req.height);      // IAT [0x00600730] @0042625b (rc at E-0x28)
            AdjustWindowRectEx(&rc, style, FALSE, 0);       // IAT [0x00600788] @00426269
            g_IAT_SetWindowLongA(g_hWnd, GWL_STYLE, (LONG)style); // IAT [0x006006c0] @00426279
            g_IAT_SetWindowPos(g_hWnd, HWND_TOPMOST, 0, 0,  // IAT [0x006006b0] @004262a2
                rc.right - rc.left, rc.bottom - rc.top, SWP_NOZORDER); // SUBs 0042628f/00426293;
                                      // uFlags = 0x4 (PUSH 0x4 @00426291, the first/rightmost
                                      // push), not SWP_SHOWWINDOW (0x40) - audit A998e applied.
                                      // HWND_TOPMOST is the PUSH -0x1 at 0042629f.
        }
        D3DApp_DDrawCreate((int *)&req);                    // 004262a8-ac LEA ECX,[E-0x18]
        if (Stratosphere_InitD3DAndClipper(&req) == 0) {    // 004262b1-004262bc TEST/JNZ 004262db
            BlackBackdropWindow_Hide(g_pD3DApp_5b89c0);     // 004262be-004262c4
            Stratosphere_FatalErrorBox(kStr_5452f0);        // 004262c9-004262d3 "D3D Init failed."
            App_Shutdown();                                 // 004262d6 (falls through if it returns)
        }
        BlackBackdropWindow_Hide(g_pD3DApp_5b89c0);         // 004262db-004262e1
        const int32_t m = g_DisplayModeSetting_5ef188;      // 004262e6-004262fb
        g_bSoftwareBlit_5b7fe4 = (uint8_t)((m == 1 || m == 2) ? 1 : 0);
    }

    // 00426302 shared tail (skip path enters here): like 0x00426ab0 EXCEPT no
    // fixed bpp=0x10 word store (the pixel format is read from the surface).
    const int idx = g_D3DAppCurModeIndex;                   // 00426302 EAX,[0x5fe250]; SHL 4
    g_nScreenWidth_5b75e0  = (int16_t)g_D3DAppModeTable[idx].width;  // 0042630e WORD
    g_nScreenHeight_5b7834 = (int16_t)g_D3DAppModeTable[idx].height; // 00426315 WORD
    SoftwareCursor_InitAndLoadCursors(0, 1, 1);             // 0042631c-0042632e ECX=0 EDX=1 PUSH 1
    if (g_pSoftwareCursorManager != NULL) {                 // 00426339
        CSoftwareCursorManager_SetActiveCursorSprite(
            g_pSoftwareCursorManager, g_pCursorSpriteStyle3_5b7cf4); // 00426344 CALL 0x004e2530
    }
    Res_LayoutSelect(g_ViewportWidth_5749a8);               // 00426349-4f CALL 0x00477b80
    if (g_IsSoftwareRenderer_5fdc74 != 0) {                 // 00426354
        g_ClipEnabled_574afc = 1;                           // 0042635c
        g_DebugDraw = 0;                                    // 00426366
        g_bWindowedMode_574b44 = 1;                         // 0042636c
    } else {
        g_ClipEnabled_574afc = 0;                           // 00426378
        g_DebugDraw = 1;                                    // 0042637e
        g_bWindowedMode_574b44 = 0;                         // 00426388
    }
    g_PrimaryPixelFormat.dwSize = 0x20;                     // 00426393
    {
        IDirectDrawSurface3 *surf = g_pBackBuffer_5fe230;   // 0042638e
        // 004263a5 CALL [ECX+0x54]: vtable slot 0x54/4 with (surf,
        // &g_PrimaryPixelFormat) pushed right-to-left, callee pops (RET 8) -
        // the exact shape of :12118 (GetPixelFormat).
        typedef int (__attribute__((stdcall)) *DDSurf_GetPixelFormatFn)(void *, void *);
        int hr = ((DDSurf_GetPixelFormatFn)((*(void ***)surf)[0x54 / 4]))(
                surf, &g_PrimaryPixelFormat);
        if (hr != 0)                                        // 004263a8 TEST / 004263aa JZ 004263b6
            Explore_FatalErrorExit(kStr_5454c8);            // 004263ac-004263b1, then CONTINUES
    }
    const int32_t bitCount = g_PrimaryPixelFormat.dwRGBBitCount; // [0x005bc4bc] 004263b6
    if (bitCount == 8) {                                    // 004263bb
        g_wPixelBpp_5bb3fc = (int16_t)bitCount;             // 004263c0 MOV word AX
    } else if (bitCount == 0x10) {                          // 004263c8
        g_wPixelBpp_5bb3fc = (int16_t)bitCount;             // 004263cd
    } else {
        Explore_FatalErrorExit(kStr_5454a0);                // 004263d5-004263da then CONTINUES
    }
    if (g_unk_5fe240 != 0) {                                // 004263df
        g_nDrawPage_5b7bd4 = 2;                             // 004263ec
        if (g_unk_5fe364 == 0)                              // 004263f3
            g_nDrawPage_5b7bd4 = 1;                         // 004263f7
    } else {
        g_nDrawPage_5b7bd4 = 1;                             // 004263f7
    }
    g_nBlitPage_5bc4d4 = 0;                                 // 004263fe
    Explore_InitGameWorld();                                // 00426404 CALL 0x004aa6c0 (mode-0 thunk)
    Sound_Play(g_SoundMgr_5b78c8, g_hMusicStream, -1);      // 00426409-00426418
    if (g_MusicVolumeIdx_5ef06c == 0) {                     // 0042641d JNZ 00426435
        Sound_Pause(g_SoundMgr_5b78c8, (void *)(uintptr_t)0x005bc1f0); // 00426425-30
    }
    FM_ClearMouse();                                        // 00426435-3a (ECX=0x5b9cdc loaded, cdecl macro)
    WindGrid_RebuildFromWindObjects();                      // 0042643f CALL 0x0045c4e0
    g_Byte_574a64 = 0;                                      // 0042644a
    if (g_NetSession_574644 != NULL) {                      // 00426444-52
        CNetWorldSyncManager_SetCallbacks(
            (CNetSessionFacade *)(uintptr_t)g_NetSession_574644, NULL, NULL, // 00426444 ECX = [0x574644]
            (NetOnLeaveCallbackFn)(uintptr_t)&D3DApp_AddDisconnectedPlayerId,    // 00426890 recorder
            (NetOnServerDownCallbackFn)(uintptr_t)&D3DApp_HandleConnectionLost); // 004268b0 handler
    }
    g_nDisconnectedPlayerCount = 0;                         // 0042646d
    g_missionStateFlag1_574b1c = 0;                         // 00426473
    g_missionStateFlag2_574b20 = 0;                         // 00426479
    if (g_NetSession_574644 != NULL) {                      // 00426465 reload / 0042646b CMP / 0042647f JZ 00426548
        // CGameClock re-seed. All four "now" reads: g_ClockPauseCount_5bd960
        // ? g_ClockPausedAt_5bd964 : imp_timeGetTime() - g_ClockBaseTick_5bd968
        // (00426485-9d, 004264c5-d8, 004264e6-00, 0042651e-3b; ESI = [0x6007b0]).
        uint32_t now1 = (g_ClockPauseCount_5bd960 != 0) ? g_ClockPausedAt_5bd964
            : (imp_timeGetTime() - g_ClockBaseTick_5bd968);
        uint32_t adj6 = (uint32_t)(g_ClockAdjust_5bd958 * 3) << 1; // LEA +004264a9 / SHL 004264ac
        uint32_t base = g_ClockBaseTick_5bd968 + (now1 - adj6);    // 004264ae-004264bf
        g_ClockBaseTick_5bd968 = base;
        uint32_t now2 = (g_ClockPauseCount_5bd960 != 0) ? g_ClockPausedAt_5bd964
            : (imp_timeGetTime() - g_ClockBaseTick_5bd968);
        g_TickCounter = (int32_t)(now2 >> 5);               // 004264de-004264e1 SHR 5
        uint32_t now3 = (g_ClockPauseCount_5bd960 != 0) ? g_ClockPausedAt_5bd964
            : (imp_timeGetTime() - g_ClockBaseTick_5bd968);
        const uint32_t gameMs = now3 - adj6;                // 00426506-0042650f (adj6 re-computed 00426506-0d)
        g_GameMs = (int32_t)gameMs;                         // 00426515
        // FILD qword [E-0x28] (EAX, high dword 0 from 00426509) -> exact;
        // FMUL dword [0x0053bc54] (0.001f, Ghidra read_memory 0x0053bc54
        // = 6f 12 83 3a THIS session); FSTP dword [0x005bd944] - one final
        // rounding. x87expr.py 0042652a: `g_005bd944:float = (int(slot[E-
        // 0x28]:double) * g_0053bc54:float);`
        const uint64_t ms64 = gameMs;                       // zero-extended qword slot
        g_ClockSeconds_5bd944 = (float)((long double)ms64
            * (long double)RE_GLOBAL(float, 0x0053bc54));
        uint32_t now4 = (g_ClockPauseCount_5bd960 != 0) ? g_ClockPausedAt_5bd964
            : (imp_timeGetTime() - g_ClockBaseTick_5bd968);
        Explore_SyncNetworkEntitiesToPlayer((int32_t)now4); // 00426541-43 ECX = EAX
    }
    g_GameMode_5ba2dc = 8;                                  // 0042654e (8, not 2 like 0x00426ab0)
    g_frameHandler_5b89b0 = RE_FUNC(void *, 0x00426580);    // 00426557 MOV [0x5b89b0],0x426580
    if (g_pLoadingProgressBar != NULL) {                    // 00426555 (ESI = [0x574be4] at 00426548)
        CLoadingProgressBar_Destructor((CLoadingProgressBar *)g_pLoadingProgressBar); // 00426565
        crt_free(g_pLoadingProgressBar);                    // 0042656b CALL 0x00523220 / ADD ESP,4
    }
    g_pLoadingProgressBar = NULL;                           // 00426574
}
RE_REPLACE_SIG(0x004260a0, D3DApp_StartGameFrameStep, "d3dapp.cpp", "a1a84e5400");

// ============================================================ I103 chunk 2 (P090f)
// Stratosphere_TeardownGameSubsystems 0x00427080 and the five scalar deleting
// dtors 0x004273f0/410/430/450/470. ASM-CHECKED IN FULL this session
// (decomp/strat_all.asm dump 0x00427080..0x0042748b).
// Shared macro/typedef names the file does not have yet:
typedef BOOL (__attribute__((stdcall)) *ClipCursorFn)(const RECT *);   // explore.cpp:4418
typedef int (__attribute__((stdcall)) *User_DestroyWindow)(void *);    // observer.cpp:212
#define g_pfnClipCursor               ClipCursor // CALL [0x600780] @0x00427198
#define g_imp_DestroyWindow           DestroyWindow // CALL [0x6006cc] @0x004273d0


#define CTextInputBuffer_dtor         RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004e3f10) // rebuilt input.cpp:205 RET 0
#define CursorGallery_Destruct        RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004e6e60) // @0x00427327
#define MenuEngine_Destruct           RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004e9f10) // @0x004272e7
#define DestroyAllMenuPagesAndWidgets RE_FUNC(void (__cdecl *)(void), 0x004f20d0)                     // rebuilt menu_widgets.cpp:1787, CALL @0x0042718a
#define FreeStringTableResource       RE_FUNC(void (__attribute__((fastcall)) *)(void *), 0x004f2370) // rebuilt menu_widgets.cpp:1789; ECX, RET 0, NO NULL guard (deref faults on ECX=0 - kept)
#define OptionsMenuState_Destructor   RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004f40c0) // @0x004272c7
#define CDaveArchive_CloseGlobalFile  RE_FUNC(void (__cdecl *)(void), 0x004fd500)                     // rebuilt font.cpp:50, CALL @0x004273c5
#define CDaveArchive_FreeAllLoadedChunks RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004fe570) // RET 0 (screens.cpp:392); 17 MOV ECX,imm sites @0x004271ca-6f
#define CDirtyRectTracker_Destruct    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004fec50) // RET 0 (tacmap.cpp:183)
#define CFontManager_Destruct         RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004ff100) // rebuilt font.cpp:1091, CALL @0x004273f3
#define RemoveDirectoryRecursive      RE_FUNC(void (__attribute__((fastcall)) *)(const char *), 0x00501ec0) // ECX=path (explore.cpp:4557); CALL @0x00427185, no stack arg
#define CMainMenuBackground_Destruct  RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00508f60) // @0x00427307
#define CMainMenuButton_Destruct      RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00509650) // @0x0042728b
#define CTacticalMapScreen_Destruct   RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x0050c3b0) // @0x00427413
#define CGameStatsScreen_Destructor   RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00519560) // RET 0 @0x004270e3

void *__attribute__((thiscall)) CFontManager_ScalarDeletingDtor(void *this_ptr, uint8_t flags);
void *__attribute__((thiscall)) CTacticalMapScreen_ScalarDeletingDtor(void *this_ptr, uint8_t flags);
void *__attribute__((thiscall)) CBaseObject_ScalarDeletingDtor(void *this_ptr, uint8_t flags);
void *__attribute__((thiscall)) CTextInputBuffer_ScalarDeletingDtor(void *this_ptr, uint8_t flags);
void *__attribute__((thiscall)) CDirtyRectTracker_ScalarDeletingDtor(void *this_ptr, uint8_t flags);

// 0x00427410: thiscall(ECX=self, flags byte pushed as 4), RET 4, returns self.
// ASM 0x00427410-2b: PUSH ESI; MOV ESI,ECX; CALL 0x0050c3b0 (CTacticalMapScreen_
// Destruct, ALWAYS called); TEST byte [ESP+8],1; free-branch PUSH ESI / CALL
// 0x00523220 / ADD ESP,4; MOV EAX,ESI; POP ESI; RET 4. Digest:1287 corrects the
// AI index name CUISubSystem_ScalarDeletingDtor -> the destructed class is
// CTacticalMapScreen (global 0x005bc1f8, torn down here at 0x00427347).
void *__attribute__((thiscall)) CTacticalMapScreen_ScalarDeletingDtor(void *this_ptr, uint8_t flags) {
    CTacticalMapScreen_Destruct(this_ptr);          // 0x00427413
    if ((flags & 1) != 0) {                         // TEST byte [ESP+8],1 @0x00427418
        Mem_Free(this_ptr);                         // 0x00427420
    }
    return this_ptr;                                // MOV EAX,ESI @0x00427428
}
RE_REPLACE_SIG(0x00427410, CTacticalMapScreen_ScalarDeletingDtor, "d3dapp.cpp", "568bf1e898");

// 0x004273f0: same shape (asm 0x004273f0-0b); CALL 0x004ff100 = CFontManager_Destruct
// (rebuilt font.cpp:1091), global torn down here at 0x0042735e is 0x005b7e50.
void *__attribute__((thiscall)) CFontManager_ScalarDeletingDtor(void *this_ptr, uint8_t flags) {
    CFontManager_Destruct(this_ptr);                // 0x004273f3
    if ((flags & 1) != 0) {                         // 0x004273f8
        Mem_Free(this_ptr);                         // 0x00427400
    }
    return this_ptr;                                // 0x00427408
}
RE_REPLACE_SIG(0x004273f0, CFontManager_ScalarDeletingDtor, "d3dapp.cpp", "568bf1e808");

// 0x00427430: same shape (asm 0x00427430-4b); CALL 0x00403f60 = NullSub (bare RET,
// ECX self). Used for the two CBaseObject singletons 0x005b7e44 (0x00427375) and
// 0x005b78d8 (0x0042738c). Self-tested (flags bit 0 cleared).
void *__attribute__((thiscall)) CBaseObject_ScalarDeletingDtor(void *this_ptr, uint8_t flags) {
    NullSub_00403f60(this_ptr);                     // 0x00427433
    if ((flags & 1) != 0) {                         // 0x00427438
        Mem_Free(this_ptr);                         // 0x00427440
    }
    return this_ptr;                                // 0x00427448
}
RE_REPLACE_SIG(0x00427430, CBaseObject_ScalarDeletingDtor, "d3dapp.cpp", "568bf1e828");

// 0x00427450: same shape (asm 0x00427450-6b); CALL 0x004e3f10 = CTextInputBuffer_dtor
// (rebuilt input.cpp:205), global 0x005b9cd4 torn down at 0x004273a3.
// Digest:1288 corrects the AI index name CTextureCache_ScalarDeletingDtor.
void *__attribute__((thiscall)) CTextInputBuffer_ScalarDeletingDtor(void *this_ptr, uint8_t flags) {
    CTextInputBuffer_dtor(this_ptr);                // 0x00427453
    if ((flags & 1) != 0) {                         // 0x00427458
        Mem_Free(this_ptr);                         // 0x00427460
    }
    return this_ptr;                                // 0x00427468
}
RE_REPLACE_SIG(0x00427450, CTextInputBuffer_ScalarDeletingDtor, "d3dapp.cpp", "568bf1e8b8");

// 0x00427470: same shape (asm 0x00427470-8b); CALL 0x004fec50 = CDirtyRectTracker_
// Destruct, global 0x005bbd5c torn down at 0x004273ba. Digest:1289 corrects the
// AI index name CParticleSubSystem_ScalarDeletingDtor.
void *__attribute__((thiscall)) CDirtyRectTracker_ScalarDeletingDtor(void *this_ptr, uint8_t flags) {
    CDirtyRectTracker_Destruct(this_ptr);           // 0x00427473
    if ((flags & 1) != 0) {                         // 0x00427478
        Mem_Free(this_ptr);                         // 0x00427480
    }
    return this_ptr;                                // 0x00427488
}
RE_REPLACE_SIG(0x00427470, CDirtyRectTracker_ScalarDeletingDtor, "d3dapp.cpp", "568bf1e8d8");

// 0x00427080: __cdecl(void), RET 0 (ADD ESP,0x64 / RET @0x004273e0-3e3). ASM-CHECKED
// IN FULL (868 B) this session:
//  0x00427080-0cf: one DDBLTFX (dwSize 0x64 @0x00427099, dwFillColor 0 @0x004270a1),
//   Blt back buffer [0x005fe230] vtable +0x14 (CALL [ECX+0x14] @0x004270ae) with
//   destRect 0x005b9e60, NULL src, flags 0x1000400, result IGNORED (no retry loop
//   here, unlike 0x004267f0); FlipOrBlitPrimarySurface (0x0050af80 @0x004270b1);
//   same struct + same Blt again with the surface global RE-READ (0x004270b6).
//  0x004270d2-0f6: stats screen double-check guard, CGameStatsScreen_Destructor +
//   Mem_Free, store 0 inside the outer guard only.
//  0x004270f7-17a: [0x005b78c8] guard; Stop/Destroy stream pairs at PUSH imm
//   0x005bc1f0 (1), 0x005bb408 (2), 0x005b7a60 (3) with ECX re-read before EVERY
//   call; then second read ESI, inner guard, SoundShutdown (0x0051ed50) + Mem_Free,
//   store 0 inside outer guard.
//  0x0042717b-19d: CALL 0x00428320; MOV ECX,0x545564 ("CFD", kStrCfd_545564) + CALL
//   0x00501ec0 (fastcall, no stack arg, no ADD ESP); CALL 0x004f20d0;
//   CMP [0x00544ec0],0 / PUSH 0 / CALL [0x00600780] (ClipCursor(NULL), callee pops).
//  0x0042719e-1c9: four FreeStringTableResource (0x004f2370) calls, ECX = [0x005b7cf0],
//   [0x005bb550], [0x005b7e3c], [0x005ba2e8], NO NULL guard (original deref quirk).
//  0x004271ca-273: 17 CDaveArchive_FreeAllLoadedChunks (0x004fe570) with ECX =
//   immediates 0x005b9b80, 5b9a40, 5b7a90, 5b8870, 5ba198, 5bc208, 5b8728, 5bb2b8,
//   5b7cf8, 5bbf70, 5bc0b0, 5bb410, 5b76f0, 5b85e0, 5b8040, 5b8180, 5bc350 (order kept).
//  0x00427274-2ba: button loop: EAX=[0x005b7fec]; for EBX = 0,4,8,0xc (ADD EBX,4 /
//   CMP EBX,0x10 / JL): ESI=[EAX+EBX], EDI=&slot; if ESI: dtor 0x00509650, free,
//   MOV [EDI]=0, EAX RE-READ [0x005b7fec] @0x00427298; after loop CMP EAX,0 / free
//   array / store 0.
//  0x004272bb-3c4: OptionsMenuState (0x004f40c0), MenuEngine (0x004e9f10),
//   MainMenuBackground (0x00508f60), CursorGallery (0x004e6e60) each dtor+free+store0;
//   then scalar dtors called PUSH 1 / ECX=global: 0x00427410@347 (5bc1f8),
//   0x004273f0@35e (5b7e50), 0x00427430@375 (5b7e44), 0x00427430@38c (5b78d8),
//   0x00427450@3a3 (5b9cd4), 0x00427470@3ba (5bbd5c), store 0 each.
//  0x004273c5-3d6: CALL 0x004fd500; PUSH [0x005b89c0] / CALL [0x006006cc]
//   (DestroyWindow); MOV [0x005bb2b0],0.
void __cdecl Stratosphere_TeardownGameSubsystems(void) {
    DDBLTFX bltfx;
    bltfx.dwSize = 0x64;                            // 0x00427099
    bltfx.dwFillColor = 0;                          // 0x004270a1

    void *surf = (void *)g_pBackBuffer_5fe230;       // MOV EAX,[0x005fe230] @0x00427083
    Surf_Blt_t pfnBlt = ((Surf_Blt_t *)(*(void ***)surf))[5]; // CALL [ECX+0x14] @0x004270ae
    pfnBlt(surf, g_pScreenRect_5b9e60, NULL, NULL,
           DDBLT_COLORFILL | DDBLT_WAIT, &bltfx);   // result ignored (0x004270b1 next CALL)

    FlipOrBlitPrimarySurface();                     // 0x004270b1

    surf = (void *)g_pBackBuffer_5fe230;             // re-read @0x004270b6
    pfnBlt = ((Surf_Blt_t *)(*(void ***)surf))[5];  // 0x004270cf
    pfnBlt(surf, g_pScreenRect_5b9e60, NULL, NULL, DDBLT_COLORFILL | DDBLT_WAIT, &bltfx);

    if (g_GameStats_5bc4a8 != NULL) {               // 0x004270d2
        void *pStats = g_GameStats_5bc4a8;          // second CMP 0 kept (@0x004270dd)
        if (pStats != NULL) {
            CGameStatsScreen_Destructor(pStats);    // 0x004270e3
            Mem_Free(pStats);                       // 0x004270e9
        }
        g_GameStats_5bc4a8 = NULL;                  // 0x004270f1
    }

    if (g_SoundMgr_5b78c8 != NULL) {                   // 0x004270f7
        Sound_Stop(g_SoundMgr_5b78c8, g_hMenuMusic_5bc1f0);        // ECX re-read @0x0042710b
        Sound_DestroyStream(g_SoundMgr_5b78c8, g_hMenuMusic_5bc1f0);
        Sound_Stop(g_SoundMgr_5b78c8, g_hGameMusicA_5bb408);
        Sound_DestroyStream(g_SoundMgr_5b78c8, g_hGameMusicA_5bb408);
        Sound_Stop(g_SoundMgr_5b78c8, g_hGameMusicB_5b7a60);
        Sound_DestroyStream(g_SoundMgr_5b78c8, g_hGameMusicB_5b7a60);

        void *pSnd = g_SoundMgr_5b78c8;                // MOV ESI,[0x005b78c8] @0x0042715b
        if (pSnd != NULL) {
            SoundShutdown(pSnd);                    // 0x00427167
            Mem_Free(pSnd);                         // 0x0042716d
        }
        g_SoundMgr_5b78c8 = NULL;                      // 0x00427175
    }

    SoftwareCursor_Destroy();                                 // 0x0042717b
    RemoveDirectoryRecursive(kStrCfd_545564);       // MOV ECX,0x00545564 @0x00427180
    DestroyAllMenuPagesAndWidgets();                // 0x0042718a

    if (g_bClipCursorEnabled != 0) {                // 0x0042718f
        g_pfnClipCursor(NULL);                      // PUSH 0 / CALL [0x00600780] @0x00427198
    }

    FreeStringTableResource(g_ScrubStringTable0);   // ECX=[0x005b7cf0] @0x0042719e
    FreeStringTableResource(g_stringTable1_5bb550); // [0x005bb550] @0x004271a9
    FreeStringTableResource(g_missionTextTable_5b7e3c);   // [0x005b7e3c] @0x004271b4
    FreeStringTableResource(g_pMenuTooltipStrings_5ba2e8); // [0x005ba2e8] @0x004271bf

    CDaveArchive_FreeAllLoadedChunks(g_daveArchive_5b9b80); // 0x004271ca-0x0042726f, order kept
    CDaveArchive_FreeAllLoadedChunks(g_daveArchive_5b9a40);
    CDaveArchive_FreeAllLoadedChunks(g_p_5b7a90);
    CDaveArchive_FreeAllLoadedChunks((void *)(uintptr_t)g_pMenuArchive_5b8870);
    CDaveArchive_FreeAllLoadedChunks((void *)(uintptr_t)ARCHIVE_5ba198);
    CDaveArchive_FreeAllLoadedChunks(g_chronicleArchive);
    CDaveArchive_FreeAllLoadedChunks((void *)(uintptr_t)g_pMenuBgArchive_5b8728);
    CDaveArchive_FreeAllLoadedChunks(g_daveArchive);
    CDaveArchive_FreeAllLoadedChunks(kSetupScreenArchive);
    CDaveArchive_FreeAllLoadedChunks(g_unitArt1Archive);
    CDaveArchive_FreeAllLoadedChunks(g_unitArt2Archive);
    CDaveArchive_FreeAllLoadedChunks(g_libraryArchive);
    CDaveArchive_FreeAllLoadedChunks(kStatsScreenArchive);
    CDaveArchive_FreeAllLoadedChunks((void *)(uintptr_t)g_pMenuButtonArchive_5b85e0);
    CDaveArchive_FreeAllLoadedChunks(g_yardArchive);
    CDaveArchive_FreeAllLoadedChunks(g_yardMetersArchive);
    CDaveArchive_FreeAllLoadedChunks(g_chronicleImageArchive);

    void **ppButtons = (void **)g_pMainMenuButtons_5b7fec;         // 0x00427274
    if (ppButtons != NULL) {
        for (int i = 0; i < 4; ++i) {               // ADD EBX,4 / CMP EBX,0x10 / JL
            void *pBtn = ppButtons[i];              // ESI=[EAX+EBX] @0x0042727f
            if (pBtn != NULL) {
                CMainMenuButton_Destruct(pBtn);     // 0x0042728b
                Mem_Free(pBtn);                     // 0x00427291
                ppButtons[i] = NULL;                // MOV [EDI] @0x00427296
                ppButtons = (void **)g_pMainMenuButtons_5b7fec;    // EAX re-read @0x00427298
            }
        }
        if (ppButtons != NULL) {                    // CMP EAX,0 @0x004272a8
            Mem_Free(ppButtons);                    // 0x004272ad
            g_pMainMenuButtons_5b7fec = NULL;             // 0x004272b5
        }
    }

    void *pOpt = g_pScreen5bbe64;               // 0x004272bb
    if (pOpt != NULL) {
        OptionsMenuState_Destructor(pOpt);          // 0x004272c7
        Mem_Free(pOpt);                             // 0x004272cd
        g_pScreen5bbe64 = NULL;                 // 0x004272d5
    }

    void *pMenuEng = g_pMenuEngine_5bda78;                 // 0x004272db
    if (pMenuEng != NULL) {
        MenuEngine_Destruct(pMenuEng);              // 0x004272e7
        Mem_Free(pMenuEng);                         // 0x004272ed
        g_pMenuEngine_5bda78 = NULL;                       // 0x004272f5
    }

    void *pBg = g_pMenuBg_5bc4ac;                // 0x004272fb
    if (pBg != NULL) {
        CMainMenuBackground_Destruct(pBg);          // 0x00427307
        Mem_Free(pBg);                              // 0x0042730d
        g_pMenuBg_5bc4ac = NULL;                 // 0x00427315
    }

    void *pGal = g_pCursorGallery_5b78dc;                  // 0x0042731b
    if (pGal != NULL) {
        CursorGallery_Destruct(pGal);               // 0x00427327
        Mem_Free(pGal);                             // 0x0042732d
        g_pCursorGallery_5b78dc = NULL;                    // 0x00427335
    }

    if (g_pWorldTerrain_5bc1f8 != NULL) {             // 0x0042733b
        CTacticalMapScreen_ScalarDeletingDtor(g_pWorldTerrain_5bc1f8, 1); // 0x00427347
        g_pWorldTerrain_5bc1f8 = NULL;
    }

    if (g_pFontManager_5b7e50 != NULL) {                   // 0x00427352
        CFontManager_ScalarDeletingDtor(g_pFontManager_5b7e50, 1); // 0x0042735e
        g_pFontManager_5b7e50 = NULL;
    }

    if (g_pLobbySavedState_5b7e44 != NULL) {        // 0x00427369
        CBaseObject_ScalarDeletingDtor(g_pLobbySavedState_5b7e44, 1); // 0x00427375
        g_pLobbySavedState_5b7e44 = NULL;
    }

    if (g_pFortYardScreenOld != NULL) {             // 0x00427380
        CBaseObject_ScalarDeletingDtor(g_pFortYardScreenOld, 1); // 0x0042738c
        g_pFortYardScreenOld = NULL;
    }

    if (g_pMouseState_5b9cd4 != NULL) {        // 0x00427397
        CTextInputBuffer_ScalarDeletingDtor(g_pMouseState_5b9cd4, 1); // 0x004273a3
        g_pMouseState_5b9cd4 = NULL;
    }

    if (g_pDirtyTracker_5bbd5c != NULL) {           // 0x004273ae
        CDirtyRectTracker_ScalarDeletingDtor(g_pDirtyTracker_5bbd5c, 1); // 0x004273ba
        g_pDirtyTracker_5bbd5c = NULL;
    }

    CDaveArchive_CloseGlobalFile();                 // 0x004273c5
    g_imp_DestroyWindow(g_pD3DApp_5b89c0);         // PUSH / CALL [0x006006cc] @0x004273d0
    g_GameActive_5bb2b0 = 0;                        // 0x004273d6
}
RE_REPLACE_SIG(0x00427080, Stratosphere_TeardownGameSubsystems, "d3dapp.cpp", "83ec64a130");

// ============================================================================
// I103 chunk 3 (P090g, session 535): vector/matrix math helpers and the
// single-instance mutex + 16-colour check from the WinMain startup path.
// ============================================================================

// ---- data first named in this chunk (Ghidra read_memory 0x0053bc58 len 16
// THIS session: float +0.0 at 0x0053bc58, double +1.0 at 0x0053bc60) ----
// mutex name: PUSH imm16? seen as PUSH 0x005455bc in the body (sig 68 bc 55 54 00)

// 0x00427490: float *(__thiscall ECX = v), RET 0 - the projectile.h:124
// Vec3NormFn convention ("ECX, RET"). Normalises the 3-float vector in place
// and returns it; the FLD [ECX]/FCOM [0x0053bc58] head bytes d9 01 d8 15
// 58 bc 53 00 are in the hook signature. The chained "TEST AH,0x40" (C3 =
// equal OR unordered) on components 0/1/2 skips the normalisation only when
// ALL three components are zero-or-NaN. x87 flag semantics kept exactly with
// inline asm. SELF-TESTED vs the original (0x00427490).
float *__attribute__((thiscall)) Vec3_Normalize(float *v)
{
    uint16_t sw;
    __asm__ __volatile__(
        "flds (%1)\n\t"
        "fcoms (%2)\n\t"
        "fnstsw %%ax\n\t"
        "fstp %%st(0)\n\t"
        : "=a"(sw)
        : "r"(&v[0]), "r"(&g_fConstZero_53bc58)
        : "cc"
    );
    if (sw & 0x4000) {                              // TEST AH,0x40 (C3)
        __asm__ __volatile__(
            "flds (%1)\n\t"
            "fcomps (%2)\n\t"
            "fnstsw %%ax\n\t"
            : "=a"(sw)
            : "r"(&v[1]), "r"(&g_fConstZero_53bc58)
            : "cc"
        );
        if (sw & 0x4000) {
            __asm__ __volatile__(
                "flds (%1)\n\t"
                "fcomps (%2)\n\t"
                "fnstsw %%ax\n\t"
                : "=a"(sw)
                : "r"(&v[2]), "r"(&g_fConstZero_53bc58)
                : "cc"
            );
            if (sw & 0x4000) {
                return v;                           // all three zero-or-NaN
            }
        }
    }

    // 80-bit x87 sum of squares, FSQRT, FDIVR qword [0x0053bc60] (= 1.0,
    // read_memory above), then invLen * component stored to float.
    long double x = (long double)v[0];
    long double y = (long double)v[1];
    long double z = (long double)v[2];
    long double sumSq = (x * x + y * y) + z * z;
    long double invLen;
    __asm__ __volatile__("fsqrt" : "=t"(invLen) : "0"(sumSq));
    invLen = (long double)g_dConstOne_53bc60 / invLen;

    v[0] = (float)(invLen * x);
    v[1] = (float)(invLen * y);
    v[2] = (float)(invLen * z);
    return v;
}
RE_REPLACE_SIG(0x00427490, Vec3_Normalize, "d3dapp.cpp", "d901d81558");

// 0x00427520: float *(__fastcall ECX = out, EDX = a, stack = b), RET 4 - the
// projectile.h:125 Vec3CrossFn convention (ECX,EDX,stack RET 4). *out = a x b,
// each component a single float rounding of an 80-bit difference of products.
// Head bytes 56 8B 74 24 08 (PUSH ESI; MOV ESI,[ESP+8]) in the hook signature.
// SELF-TESTED vs the original (0x00427520).
float *__attribute__((fastcall)) Vec3_CrossProduct(float *out, const float *a, const float *b)
{
    out[0] = (float)((long double)b[2] * (long double)a[1] - (long double)b[1] * (long double)a[2]);
    out[1] = (float)((long double)b[0] * (long double)a[2] - (long double)a[0] * (long double)b[2]);
    out[2] = (float)((long double)a[0] * (long double)b[1] - (long double)b[0] * (long double)a[1]);
    return out;
}
RE_REPLACE_SIG(0x00427520, Vec3_CrossProduct, "d3dapp.cpp", "568b742408");

// 0x00427560: void (__fastcall ECX = out, EDX = a, stack = b), RET 4 - the
// convention recorded at camera.cpp:446 (no ADD ESP at the call sites) and the
// component.cpp/explore_render.cpp/scriptvm.cpp Mat4_Multiply RE_FUNC macros.
// SUB ESP,0xC4 head bytes 81 ec c4 00 00 in the hook signature: both 4x4
// row-major matrices are copied to the stack first (so out may alias a or b),
// then 4x4 multiply with 80-bit accumulation per element, result copied to
// out. SELF-TESTED vs the original (0x00427560), aliasing cases included.
void __attribute__((fastcall)) Mat4_Multiply(float *out, const float *a, const float *b)
{
    float copyA[16];
    float copyB[16];
    float res[16];

    for (int i = 0; i < 16; ++i) {
        copyA[i] = a[i];
    }
    for (int i = 0; i < 16; ++i) {
        copyB[i] = b[i];
    }
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            long double acc = 0.0L;
            for (int k = 0; k < 4; ++k) {
                acc = (long double)copyB[k * 4 + col] * (long double)copyA[row * 4 + k] + acc;
            }
            res[row * 4 + col] = (float)acc;
        }
    }
    for (int i = 0; i < 16; ++i) {
        out[i] = res[i];
    }
}
RE_REPLACE_SIG(0x00427560, Mat4_Multiply, "d3dapp.cpp", "81ecc40000");

// 0x004277a0: __cdecl(void), RET 0. Creates the named mutex (PUSH
// 0x005455bc head bytes 68 bc 55 54 00 in the hook signature), stores the
// handle at 0x00574bd8 and returns 1 unless it already existed.
// NOT self-testable (kernel object); checked against the asm this session.
int __cdecl SingleInstanceMutex_Acquire(void)
{
    g_hSingleInstanceMutex_574bd8 = CreateMutexA(NULL, FALSE, kStr_MutexName_5455bc);
    const int already = (GetLastError() == ERROR_ALREADY_EXISTS);
    // PT12 test aid (not 1998 behaviour, off by default): STRAT_RE_MULTI_INSTANCE=1 lets a
    // second test copy run next to the first, for a 2-player TCP/IP game on one PC
    // (build\game2, PT_GAMEDIR in tools/test). The mutex is still created, so the first copy
    // is unchanged.
    if (already && GetEnvironmentVariableA("STRAT_RE_MULTI_INSTANCE", NULL, 0) != 0) {
        re_log("single instance: mutex exists, STRAT_RE_MULTI_INSTANCE set -> second copy runs");
        return 1;
    }
    return already ? 0 : 1;
}
RE_REPLACE_SIG(0x004277a0, SingleInstanceMutex_Acquire, "d3dapp.cpp", "68bc555400");

// 0x004277d0: __cdecl(void), RET 0. Closes and clears the mutex handle at
// 0x00574bd8 (MOV EAX,[0x00574bd8] head bytes a1 d8 4b 57 00 in the hook
// signature). NOT self-testable (kernel handle); checked against the asm this
// session.
void __cdecl SingleInstanceMutex_Release(void)
{
    if (g_hSingleInstanceMutex_574bd8 != NULL) {
        CloseHandle(g_hSingleInstanceMutex_574bd8);
        g_hSingleInstanceMutex_574bd8 = NULL;
    }
}
RE_REPLACE_SIG(0x004277d0, SingleInstanceMutex_Release, "d3dapp.cpp", "a1d84b5700");

// 0x004277f0: __cdecl(void), RET 0. Desktop DC pixel depth check (PUSH EDI;
// PUSH 0; CALL [IAT] head bytes 57 6a 00 ff 15 in the hook signature):
// returns 1 when GetDeviceCaps(PLANES) * GetDeviceCaps(BITSPIXEL) equals the
// 16-colour mode value, 0 when the DC is NULL or the depth differs.
// NOT self-testable (GDI); checked against the asm this session.
int __cdecl Display_Is16ColorMode(void)
{
    HDC hdc = GetDC(NULL);
    if (hdc == NULL) {
        return 0;
    }
    int bits = GetDeviceCaps(hdc, BITSPIXEL);
    int planes = GetDeviceCaps(hdc, PLANES);
    ReleaseDC(NULL, hdc);
    return (planes * bits == 4) ? 1 : 0;
}
RE_REPLACE_SIG(0x004277f0, Display_Is16ColorMode, "d3dapp.cpp", "576a00ff15");

// ============================================================================
// I103 chunk 3 (P090h, session 535): 0x00427950 software-cursor init/reload.
// ASM-CHECKED IN FULL this session (959 B dump): gate 0x00427953-85
// ([0x0054557c]==0 || (bForceSoftware==0 && [0x005fdc74]!=0) ||
// [0x005fe364]==0) -> no-create; the existing-manager reload path returns 1
// after re-loading the four sprite files; tail RET 0x4 @0x00427d05 after
// ADD ESP,0x8 (the four entry pushes), i.e. fastcall ECX/EDX + 1 stack arg,
// matching the SoftwareCursor_InitAndLoadCursors macro at :3335; every path ends MOV EAX,1.
// ============================================================================

// ---- strings first named in this chunk (Ghidra read_memory 0x005455bc len
// 64 THIS session: "WAIT"@+0x1c, "CANCEL"@+0x24, "FINGER"@+0x2c, "LOW"@+0x34,
// "SHELLCURSOR"@+0x38 relative to 0x005455bc) ----

// ---- globals first named in this chunk (globals.h names kept where present) ----
// The four animated-cursor sprite slots; THIS function fills them from the
// strings above (SHELLCURSOR/FINGER/CANCEL/WAIT; store sites 0x004279c2/c87,
// 0x00427cb0, 0x00427ccf, 0x00427cf4). globals.h :894/:1004/:964/:925 carry
// older guessed names (Default/Style1/2/3) for the same VAs.

// ---- callees not rebuilt yet (call-site conventions verified against the
// 0x00427950 asm THIS session: one pushed arg + no ADD ESP at the site =>
// the callee RETs 4; zero pushed args and no cleanup => plain RET) ----
#define SoftwareCursor_ReleaseStandardHandles  RE_FUNC(void (__cdecl *)(void), 0x00428510)   // @0x00427994/0x00427a05
#define CSoftwareCursorManager_ClampPosition  RE_FUNC(void (__attribute__((thiscall)) *)(CSoftwareCursorManager *), 0x004281e0)
#define CSoftwareCursorManager_PixelToFixed  RE_FUNC(int (__attribute__((thiscall)) *)(CSoftwareCursorManager *, int), 0x00428240) // 1 pushed arg, no ADD ESP => RET 4
#define CSoftwareCursorManager_SyncSharedPosition  RE_FUNC(void (__attribute__((thiscall)) *)(CSoftwareCursorManager *), 0x00428260)
// cursor.h names SetHidden (0x00427d10), SaveUnderAndDraw (0x00427e10) and
// DDrawUtil_GetSurfaceRect (0x00422100); Ctor/Dtor/InitializeDirectInputAndThread/
// SetCursorFilenameSuffix/LoadAnimatedCursor/DestroyCursorSprite/SetActiveCursorSprite/
// SetClipWindow are real (cursor.cpp) - all in scope via cursor.h (:10716).

// 0x00427950: int (__fastcall ECX = bForceSoftware, EDX = bDrawOnBackBuffer,
// stack = bLoadShellCursors), RET 4. NOT self-testable (kernel/heap/DDraw:
// SetCursor, Enter/LeaveCriticalSection, Mem_Alloc/Mem_Free, 0x004e1c20
// DirectInput+thread, vtable GetCaps). Checked against the asm THIS session;
// field offsets below are the loads/stores seen there (cursor.h layout names).
#undef SoftwareCursor_InitAndLoadCursors  // M132b: thunk macro ends; rebuilt body (RE_REPLACE_SIG :13310) follows
int __attribute__((fastcall)) SoftwareCursor_InitAndLoadCursors(
    int bForceSoftware, int bDrawOnBackBuffer, int bLoadShellCursors)
{
    bool bShouldCreate;

    // 0x00427953-0x00427985: three-way gate
    if (g_CmdSwitchFlag_54557c == 0 ||
        (bForceSoftware == 0 && g_IsSoftwareRenderer_5fdc74 != 0) ||
        g_unk_5fe364 == 0) {
        bShouldCreate = false;                        // 0x00427d08 XOR EDI,EDI
    } else {
        bShouldCreate = true;                         // 0x0042798b MOV EDI,1
        if (g_pSoftwareCursorManager != NULL) {       // 0x00427986-92
            // Manager already live: just re-load the sprite files and return
            // (0x00427994-0x004279c9 -> 0x00427c8e-0x00427cf4 -> tail EAX=1;
            // hotspots are EBP=0 for FINGER at 0x004279c7-9c8).
            SoftwareCursor_ReleaseStandardHandles();
            if (bLoadShellCursors != 0) {
                g_pCursorSpriteDefault_5b78d4 = CSoftwareCursorManager_LoadAnimatedCursor(
                    g_pSoftwareCursorManager, kStr_SHELLCURSOR_5455f4, 0xff00, 1, 1000, -1, -1);
                g_pCursorSpriteStyle1_5bbe60 = CSoftwareCursorManager_LoadAnimatedCursor(
                    g_pSoftwareCursorManager, kStr_FINGER_5455e8, 0xff00, 1, 1000, 0, 0);
                g_pCursorSpriteStyle2_5b89c4 = CSoftwareCursorManager_LoadAnimatedCursor(
                    g_pSoftwareCursorManager, kStr_CANCEL_5455e0, 0xff00, 1, 1000, -1, -1);
            }
            g_pCursorSpriteStyle3_5b7cf4 = CSoftwareCursorManager_LoadAnimatedCursor(
                g_pSoftwareCursorManager, kStr_WaitCursor_5455d8, 0xff00, 9, 250, -1, -1);
            return 1;
        }
    }

    // 0x004279ce: hide the hardware cursor, then quiet an existing manager
    SetCursor(NULL);                                  // PUSH 0; CALL [0x006006dc]
    if (g_pSoftwareCursorManager != NULL) {           // 0x004279d5-dd
        CSoftwareCursorManager_SetHidden(g_pSoftwareCursorManager, 1);   // 0x004279df
        g_pSoftwareCursorManager->bSaveUnder1Valid = 0;      // [EAX+0x94] 0x004279eb
        g_pSoftwareCursorManager->bSaveUnderBothBuffers = 0; // [EAX+0x54] 0x004279f7
        CSoftwareCursorManager_SetActiveCursorSprite(g_pSoftwareCursorManager, NULL); // 0x00427a00
    }

    SoftwareCursor_ReleaseStandardHandles();                                   // 0x00427a05
    CSoftwareCursorManager *pOld = g_pSoftwareCursorManager;   // 0x00427a0a
    if (pOld != NULL) {
        CSoftwareCursorManager_Dtor(pOld);            // 0x00427a16 thiscall ECX=pOld
        Mem_Free(pOld);                               // PUSH ESI; CALL 0x00523220
        g_pSoftwareCursorManager = NULL;              // 0x00427a24
    }

    if (!bShouldCreate) {                             // 0x00427a2a-2c
        return 1;
    }

    // 0x00427a32-0x00427a6b: alloc 0x178 + Ctor; the global is stored BEFORE
    // InitializeDirectInputAndThread (0x00427a66 MOV [0x00574be0],EAX) - kept.
    void *mem = Mem_Alloc(sizeof(CSoftwareCursorManager));     // PUSH 0x178; CALL 0x00523420
    CSoftwareCursorManager *pNew = (mem != NULL)
        ? CSoftwareCursorManager_Ctor((CSoftwareCursorManager *)mem) : NULL; // 0x00427a45 / 0x00427a4c
    g_pSoftwareCursorManager = pNew;
    CSoftwareCursorManager_InitializeDirectInputAndThread(
        pNew, g_AppHInstance_5749c0, g_hWnd,
        (IDirectDraw2 *)g_pSfcFactory_5fe224, NULL);  // 5th arg PUSH EBP=0 (0x00427a5a)

    // 0x00427a70-0x00427a9f: mouse callback, shared-coordinate exports, clip
    g_pSoftwareCursorManager->pfnMouseCallback =
        RE_FUNC(MouseEventCallbackFn, 0x004e0ec0);  // 0x00427a75 literal (FM_Record-
                                                      // MouseEvent VA; hook routes it)
    g_pSoftwareCursorManager->pExportPixelX = (LONG *)&g_CursorX_5b7874; // 0x00427a84 +0x80
    g_pSoftwareCursorManager->pExportPixelY = (LONG *)&g_CursorY_5b7878; // 0x00427a8e +0x84
    if (g_bCutscenesEnabled_5b78cc == 0) {                 // MOV AL,TEST,JNZ 0x00427a98-9f
        CSoftwareCursorManager_SetClipWindow(g_pSoftwareCursorManager, g_hWnd); // 0x00427aae
    }

    // 0x00427ab3-0x00427b02: front buffer + surface rect under the lock
    CSoftwareCursorManager *pMgr = g_pSoftwareCursorManager;       // 0x00427ab3 MOV ESI
    IDirectDrawSurface2 *pFront = (IDirectDrawSurface2 *)g_pPrimarySurface_5fe22c; // EDI
    EnterCriticalSection(&pMgr->csLock);              // LEA EBX,[ESI+0x140]; [0x0060058c]
    pMgr->pPrimarySurface = pFront;                   // 0x00427ace stored before the test
    if (pFront == NULL) {
        SetRect(&pMgr->rcSurface, 0, 0, 0, 0);        // IAT [0x00600730] 0x00427adb
    } else {
        DDrawUtil_GetSurfaceRect(pFront, &pMgr->rcSurface);        // 0x00422100, result ignored
    }
    CSoftwareCursorManager_SetClipWindow(pMgr, pMgr->hWndClip);    // 0x00427aed-af
    LeaveCriticalSection(&pMgr->csLock);              // [0x00600618] 0x00427afc
    pMgr->bSaveUnder1Valid = 0;                       // [ESI+0x94] 0x00427b02

    // 0x00427b08-0x00427b2f: back buffer + DDSCAPS video-memory bit
    IDirectDrawSurface3 *pBack = g_pBackBuffer_5fe230;
    pMgr = g_pSoftwareCursorManager;                  // ESI reload 0x00427b0d
    pMgr->pBackBuffer = (IDirectDrawSurface2 *)pBack; // 0x00427b15 [ESI+0xc]
    if (pBack != NULL) {
        DDSCAPS caps;                                 // LEA ECX,[ESP+0x10] (uninit)
        typedef HRESULT (__stdcall *DDSurf_GetCapsFn)(IDirectDrawSurface3 *, DDSCAPS *);
        ((DDSurf_GetCapsFn *)(*(void ***)pBack))[0x38 / 4](pBack, &caps); // CALL [vtable+0x38]
        pMgr->unk_20 = (caps.dwCaps >> 11) & 1;       // SHR 0xB / AND 1 -> [ESI+0x20]
    }

    // 0x00427b32-0x00427b4c: the three save-under/draw flags (global reloads kept)
    pMgr->bSaveUnder1Valid = 0;                       // 0x00427b36
    g_pSoftwareCursorManager->bSaveUnder1Valid = 0;   // 0x00427b41 (re-read [0x574be0])
    g_pSoftwareCursorManager->bSaveUnderBothBuffers = bDrawOnBackBuffer; // [ESP+0x14]=EDX 0x00427b4c

    // 0x00427b4f-0x00427bb9: centre the cursor in the clip rect, initial draw
    pMgr = g_pSoftwareCursorManager;                  // 0x00427b4f
    int halfH = pMgr->rcClipBounds.bottom / 2;        // 0x00427b55-72 CDQ/SUB/SAR == C /2
    int halfW = pMgr->rcClipBounds.right / 2;         // 0x00427b67-74
    EnterCriticalSection(&pMgr->csLock);
    int shift = pMgr->nCoordShift;                    // [ESI+0x4c] 0x00427b7c
    if (shift < 0) {                                  // 0x00427b81-87 NEG/SAR EDI,CL
        halfW >>= (-shift);
    } else if (shift > 0) {                           // 0x00427b89-8b JLE/SHL EDI,CL
        halfW <<= shift;
    }
    pMgr->nFixedX = halfW;                            // [ESI+0x70] 0x00427b90
    pMgr->nFixedY = CSoftwareCursorManager_PixelToFixed(pMgr, halfH);        // 0x00427b93; [ESI+0x74] 0x00427b9a
    CSoftwareCursorManager_ClampPosition(pMgr);                               // 0x00427b9d
    CSoftwareCursorManager_SyncSharedPosition(pMgr);                               // 0x00427ba4
    CSoftwareCursorManager_SaveUnderAndDraw(pMgr, pMgr->pPrimarySurface, 1, 1); // 0x00427bb3
    LeaveCriticalSection(&pMgr->csLock);              // 0x00427bb9

    // 0x00427bbf-0x00427bf0: "LOW" filename suffix when mode width < 640
    // (index*0x10 + 0x5fe254, width at +0, CMP 0x280, JGE -> NULL suffix)
    if (g_D3DAppModeTable[g_D3DAppCurModeIndex].width < 640) {
        CSoftwareCursorManager_SetCursorFilenameSuffix(g_pSoftwareCursorManager,
                                                       kStr_CursorLowResSuffix_5455f0);
    } else {
        CSoftwareCursorManager_SetCursorFilenameSuffix(g_pSoftwareCursorManager, NULL);
    }

    // 0x00427bf5-0x00427c5b: free existing sprites, SHELL/FINGER/CANCEL/WAIT order
    if (g_pCursorSpriteDefault_5b78d4 != NULL) {
        CSoftwareCursorManager_DestroyCursorSprite(g_pSoftwareCursorManager,
                                                   (CCursorSprite *)g_pCursorSpriteDefault_5b78d4);
        g_pCursorSpriteDefault_5b78d4 = NULL;
    }
    if (g_pCursorSpriteStyle1_5bbe60 != NULL) {
        CSoftwareCursorManager_DestroyCursorSprite(g_pSoftwareCursorManager,
                                                   (CCursorSprite *)g_pCursorSpriteStyle1_5bbe60);
        g_pCursorSpriteStyle1_5bbe60 = NULL;
    }
    if (g_pCursorSpriteStyle2_5b89c4 != NULL) {
        CSoftwareCursorManager_DestroyCursorSprite(g_pSoftwareCursorManager,
                                                   (CCursorSprite *)g_pCursorSpriteStyle2_5b89c4);
        g_pCursorSpriteStyle2_5b89c4 = NULL;
    }
    if (g_pCursorSpriteStyle3_5b7cf4 != NULL) {
        CSoftwareCursorManager_DestroyCursorSprite(g_pSoftwareCursorManager,
                                                   (CCursorSprite *)g_pCursorSpriteStyle3_5b7cf4);
        g_pCursorSpriteStyle3_5b7cf4 = NULL;
    }

    // 0x00427c61-0x00427cf9: load the requested sprites (hotspots: SHELL -1/-1,
    // FINGER ESI=0/0, CANCEL -1/-1; WAIT 9 frames / 250 ms / -1 / -1)
    if (bLoadShellCursors != 0) {
        g_pCursorSpriteDefault_5b78d4 = CSoftwareCursorManager_LoadAnimatedCursor(
            g_pSoftwareCursorManager, kStr_SHELLCURSOR_5455f4, 0xff00, 1, 1000, -1, -1);
        g_pCursorSpriteStyle1_5bbe60 = CSoftwareCursorManager_LoadAnimatedCursor(
            g_pSoftwareCursorManager, kStr_FINGER_5455e8, 0xff00, 1, 1000, 0, 0);
        g_pCursorSpriteStyle2_5b89c4 = CSoftwareCursorManager_LoadAnimatedCursor(
            g_pSoftwareCursorManager, kStr_CANCEL_5455e0, 0xff00, 1, 1000, -1, -1);
    }
    g_pCursorSpriteStyle3_5b7cf4 = CSoftwareCursorManager_LoadAnimatedCursor(
        g_pSoftwareCursorManager, kStr_WaitCursor_5455d8, 0xff00, 9, 250, -1, -1);
    return 1;                                         // 0x00427cfc MOV EAX,1; RET 0x4
}
RE_REPLACE_SIG(0x00427950, SoftwareCursor_InitAndLoadCursors, "d3dapp.cpp", "83ec08a17c");

// ============================================================================
// I103 chunk 4 (P090i, session 536): 0x00427d10 CSoftwareCursorManager_SetHidden
// and 0x00427e10 CSoftwareCursorManager_SaveUnderAndDraw. NOT self-testable
// (Win32 CRITICAL_SECTION, timeGetTime IAT, DirectDraw2/IDirectDrawSurface2 COM
// vtable calls). ASM-CHECKED IN FULL THIS session. The cursor.h RE_FUNC macros
// for these two VAs are #undef'd here so the real definitions can land; other
// TUs keep calling through the macro at the (now hooked) original address.
// ============================================================================

#undef CSoftwareCursorManager_SetHidden
#undef CSoftwareCursorManager_SaveUnderAndDraw

// 0x00427e10: __thiscall(CSoftwareCursorManager *self, IDirectDrawSurface2
// *pTargetSurf, stack arg2, stack arg3), RET 0xc. Arg roles fixed by the
// 0x00427e10 asm below (vblank-wait gate vs restore gate).
void __attribute__((thiscall)) CSoftwareCursorManager_SaveUnderAndDraw(
    CSoftwareCursorManager *self, IDirectDrawSurface2 *pTargetSurf,
    int bWaitForVBlank, int bRestoreSavedUnder);

// 0x00427d10: int (__thiscall CSoftwareCursorManager *self, int bHidden), RET 4.
// 0x00427d1a-1d: unchanged hidden state returns without locking; every path
// returns [EDI+0x58] (0x00427dfd MOV EAX,[EDI+0x58]; POP EDI; ADD ESP,8; RET 4).
int __attribute__((thiscall)) CSoftwareCursorManager_SetHidden(
    CSoftwareCursorManager *self, int bHidden)
{
    if (self->bCursorHidden == bHidden) {   // 0x00427d1a CMP [EDI+0x58],EAX / JZ 0x00427dfd
        return self->bCursorHidden;
    }

    self->bCursorHidden = bHidden;          // 0x00427d24 MOV [EDI+0x58],EAX
    EnterCriticalSection(&self->csLock);    // 0x00427d28 LEA EAX,[EDI+0x140]; CALL [0x0060058c]

    // 0x00427d36-56: pixelX = nFixedX scaled by nCoordShift (SHL when shift<0,
    // SAR when shift>0). NOTE nLastPixelX = -1 is stored BEFORE the position
    // test below (0x00427d45 MOV [EDI+0x78],0xffffffff), so that test compares
    // against -1 exactly as in the asm at 0x00427dc3.
    IDirectDrawSurface2 *pFront = self->pPrimarySurface; // [EDI+0x8] 0x00427d36
    int shift = self->nCoordShift;                       // [EDI+0x4c] 0x00427d39
    int pixelX = self->nFixedX;                          // [EDI+0x70] 0x00427d40
    self->nLastPixelX = -1;
    if (shift < 0) {
        pixelX <<= (-shift);                // 0x00427d4e-50 NEG ECX / SHL EAX,CL
    } else if (shift > 0) {
        pixelX >>= shift;                   // 0x00427d54-56 JLE / SAR EAX,CL
    }

    // 0x00427d58-65: pixelY via 0x00428220; then load pActiveCursor
    int pixelY = CSoftwareCursorManager_FixedToPixel(self, self->nFixedY); // CALL 0x00428220 @0x00427d60
    CCursorSprite *pSprite = self->pActiveCursor;       // [EDI+0x5c] 0x00427d65

    // 0x00427d6e-0x00427dc1: advance the sprite animation while
    // nNumFrames > 1 && now >= dwNextFrameTime (0x00427d8b CMP EAX,ECX / JC =
    // unsigned now < next -> exit; wrap to frame 0 at 0x00427d94-9e).
    bool bFrameChanged = false;
    if (pSprite != NULL) {                  // 0x00427d6c TEST ESI,ESI / JZ 0x00427dc3
        DWORD now = imp_timeGetTime();      // CALL [0x006007b0] 0x00427d72
        while (pSprite->nNumFrames > 1 && now >= pSprite->dwNextFrameTime) {
            int next = pSprite->nCurrentFrame + 1;   // 0x00427d8d-94 INC EBX; CMP EBX,EDX
            pSprite->nCurrentFrame = next;           // 0x00427d96 MOV [ESI+0xa0],EBX
            if (next == pSprite->nNumFrames) {
                pSprite->nCurrentFrame = 0;          // 0x00427d9e MOV [ESI+0xa0],0
            }
            pSprite->dwNextFrameTime += pSprite->dwFrameDelayMs; // 0x00427da8-add
            bFrameChanged = true;                    // 0x00427db6 MOV EBX,1
        }
    }

    // 0x00427dc3-0x00427ded: redraw when the frame advanced (JNZ 0x00427dd3 at
    // 0x00427dbf) or either pixel slot differs; call args (pFront, 1, 1) at
    // 0x00427dd3-7e (PUSH 1; PUSH 1; PUSH [ESP+0x1c]=front; CALL 0x00427e10).
    if (bFrameChanged || self->nLastPixelX != pixelX || self->nLastPixelY != pixelY) {
        CSoftwareCursorManager_SaveUnderAndDraw(self, pFront, 1, 1);
        self->nLastPixelX = pixelX;         // 0x00427de7 MOV [EDI+0x78],EBP
        self->nLastPixelY = pixelY;         // 0x00427dea MOV [EDI+0x7c],ECX
    }

    LeaveCriticalSection(&self->csLock);    // 0x00427ded-7f4 LEA/PUSH/CALL [0x00600618]
    return self->bCursorHidden;             // 0x00427dfd MOV EAX,[EDI+0x58]
}
RE_REPLACE_SIG(0x00427d10, CSoftwareCursorManager_SetHidden, "d3dapp.cpp", "8b44240483");

// Callees not rebuilt yet (conventions verified THIS session against the
// 0x00427e10 asm: 4 pushed args, no ADD ESP at 0x00427f98 => RET 0x10 seen at
// 0x00428152; 3 pushed args, no cleanup at 0x00427f7d => RET 0xc seen at both
// 0x004281d2 (1) and 0x004281da (0)).
// 0x00428120: out = { pInRect->l - x, pInRect->t - y, pInRect->r - x,
// pInRect->b - y } (screen rect -> sprite-local rect).
#define Rect_OffsetToLocal  RE_FUNC(void (__attribute__((thiscall)) *)(CSoftwareCursorManager *, RECT *, int, int, RECT *), 0x00428120)
// 0x00428160: intersect *pA and *pB into *pOut, 1 if they overlap else 0.
#define Rect_Intersect  RE_FUNC(int (__attribute__((thiscall)) *)(CSoftwareCursorManager *, RECT *, RECT *, RECT *), 0x00428160)

// 0x00427e10: __thiscall(CSoftwareCursorManager *self, IDirectDrawSurface2
// *pTargetSurf, int bWaitForVBlank, int bRestoreSavedUnder), RET 0xc.
// ASM-CHECKED IN FULL THIS session (598 B dump). Arg roles come from the asm
// loads: [ESP+0x3c]=arg1 pTargetSurf (0x00427e15), [ESP+0x48]=arg2 gates
// WaitForVerticalBlank (0x00427e25, vtable +0x58, PUSH 1=DDWAITVB_BLOCKBEGIN/0),
// [ESP+0x4c]=arg3 gates the restore (0x00427e3a && [ESI+0x94]). The older
// cursor.h comment called them (bForce, bWaitForVBlank) - wrong roles, the
// macro's arg types/position are unaffected.
void __attribute__((thiscall)) CSoftwareCursorManager_SaveUnderAndDraw(
    CSoftwareCursorManager *self, IDirectDrawSurface2 *pTargetSurf,
    int bWaitForVBlank, int bRestoreSavedUnder)
{
    RECT rcClippedScreen;   // 0x00428160 out (screen space) - [ESP+0x10] in asm
    RECT rcLocal;           // 0x00428120 out (sprite local) - [ESP+0x20] in asm
    RECT rcUnclipped;       // [ESP+0x30] in asm

    // 0x00427e15-0x00427e1f: EBP = arg1; guard NULL target surface
    if (pTargetSurf == NULL) {
        return;
    }

    // 0x00427e25-0x00427e37: arg2 gates the vblank wait on pDD (+0x4)
    if (bWaitForVBlank != 0) {
        DDraw2_WaitForVerticalBlank(self->pDD, DDWAITVB_BLOCKBEGIN, NULL);
    }

    // 0x00427e3a-0x00427edc: restore the last saved-under region. Both gates
    // (arg3, [ESI+0x94]) must pass before 0x00427edc clears [ESI+0x94]; any
    // inner condition failing still jumps there (0x00427e69/e73/e9b) and
    // skips only the blit.
    if (bRestoreSavedUnder != 0 && self->bSaveUnder1Valid != 0) {
        if (self->nCurrentPage == self->nSaveUnder1Page ||
            self->bSaveUnderBothBuffers != 0) {
            IDirectDrawSurface2 *pSaveSurf = self->pSaveUnderSurface1; // [ESI+0x98] 0x00427e6b
            if (pSaveSurf != NULL) {
                // 0x00427e75-7e: dest = front when pages match, else back
                IDirectDrawSurface2 *pDestSurf =
                    (self->nCurrentPage == self->nSaveUnder1Page)
                        ? self->pPrimarySurface
                        : self->pBackBuffer;
                // 0x00427e81-94: IsLost (+0x60); lost -> Restore (+0x6c), NO blit
                if (DDSurf_IsLost(pSaveSurf) == DD_OK) {
                    if (pDestSurf != NULL) {
                        // 0x00427e9d-0x00427ed6: up to 16 Blt(+0x14, DDBLT_WAIT)
                        // retries (counter kept in the freed arg2 slot, 0x00427ea3)
                        int retries = 16;
                        do {
                            if (DDSurf_Blt(pDestSurf, &self->rcSaveUnder1Dst, pSaveSurf,
                                           &self->rcSaveUnder1Src, DDBLT_WAIT, NULL) == DD_OK) {
                                break;                    // 0x00427ec9 JZ 0x00427ed8
                            }
                            --retries;
                        } while (retries > 0);
                    }
                } else {
                    DDSurf_Restore(pSaveSurf);            // then JMP 0x00427edc
                }
            }
        }
        self->bSaveUnder1Valid = 0;                       // 0x00427edc
    }

    // 0x00427ee6-0x00427ef6: need an active sprite and a VISIBLE cursor
    CCursorSprite *pSprite = self->pActiveCursor;         // [ESI+0x5c]
    if (pSprite == NULL || self->bCursorHidden != 0) {
        return;
    }

    // 0x00427efc-0x00427f33: scale nFixedX and nFixedY by nCoordShift
    // (SHL when shift<0, SAR when shift>0; EDX=shift stays live for both)
    int shift = self->nCoordShift;                        // [ESI+0x4c] 0x00427efc
    int px = self->nFixedX;                               // [ESI+0x70] 0x00427eff
    int py = self->nFixedY;                               // [ESI+0x74] 0x00427f14
    if (shift < 0) {
        px <<= (-shift);                                  // 0x00427f06-0c
        py <<= (-shift);                                  // 0x00427f25-29
    } else if (shift > 0) {
        px >>= shift;                                     // 0x00427f0e-12
        py >>= shift;                                     // 0x00427f2d-31
    }

    // 0x00427f33-0x00427f48: screen draw origin = client origin + pixel pos -
    // sprite hotspot (x at 0x00427f19/48, y at 0x00427f38-43)
    int drawX = self->ptClientScreenOrigin.x + px - pSprite->nHotspotX;
    int drawY = self->ptClientScreenOrigin.y - pSprite->nHotspotY + py;

    // 0x00427f45-0x00427f6d: unclipped screen rect = rcCursorFrame + draw pos
    rcUnclipped.left   = drawX + self->rcCursorFrame.left;     // [ESI+0x60]
    rcUnclipped.top    = self->rcCursorFrame.top + drawY;      // [ESI+0x64]
    rcUnclipped.right  = self->rcCursorFrame.right + drawX;    // [ESI+0x68]
    rcUnclipped.bottom = self->rcCursorFrame.bottom + drawY;   // [ESI+0x6c]

    // 0x00427f71-0x00427f84: clip against rcSurface; no overlap -> done
    if (Rect_Intersect(self, &self->rcSurface, &rcUnclipped, &rcClippedScreen) != 0) {
        // 0x00427f8a-0x00427f98: local (sprite-frame) rect for the same area
        Rect_OffsetToLocal(self, &rcClippedScreen, drawX, drawY, &rcLocal);

        if (self->pSaveUnderSurface1 != NULL) {           // 0x00427f9d-0x00427fa5
            // 0x00427fab-0x00427fbe: IsLost(+0x60) -> Restore(+0x6c), then CONTINUE
            if (DDSurf_IsLost(self->pSaveUnderSurface1) != DD_OK) {
                DDSurf_Restore(self->pSaveUnderSurface1);
            }
            // 0x00427fc1-0x00427feb: save the target surface area first:
            // Blt(pSaveUnder1, dst=local, src=pTargetSurf, src=clipped screen)
            int retries = 16;                             // 0x00427fc7 MOV EBX,0x10
            do {
                if (DDSurf_Blt(self->pSaveUnderSurface1, &rcLocal, pTargetSurf,
                               &rcClippedScreen, DDBLT_WAIT, NULL) == DD_OK) {
                    break;                                // 0x00427fe6 JZ 0x00427fed
                }
                --retries;
            } while (retries > 0);

            // 0x00427fed-0x00428043: record saved-under state (local->0xac,
            // screen->0xbc, page copied from [ESI+0xf8])
            self->bSaveUnder1Valid = 1;
            self->rcSaveUnder1Src = rcLocal;
            self->rcSaveUnder1Dst = rcClippedScreen;
            self->nSaveUnder1Page = self->nCurrentPage;
        }

        // 0x00428049-0x00428057: blit the cursor frame (ECX reloaded to the
        // sprite at 0x00428052): (pTargetSurf, dst=clipped, src=local), RET 0xc
        CSoftwareCursorFrame_BltToSurface(self->pActiveCursor, pTargetSurf,
                                          &rcClippedScreen, &rcLocal);
    }
}
RE_REPLACE_SIG(0x00427e10, CSoftwareCursorManager_SaveUnderAndDraw, "d3dapp.cpp", "83ec305355");

// ============================================================ I103 chunk 5 (P090 "j", session 537)
// The last two M090 reply functions: 0x00425cb0 Stratosphere_FatalErrorBox and
// 0x00425b00 App_Shutdown (reply name Stratosphere_ShutdownApplication; canonical
// src family = App_Shutdown, component.cpp:72/explore.cpp/scriptvm.cpp/world.cpp).
// Both NOT self-testable (live app teardown, MessageBoxA/PostQuitMessage IAT, DDraw
// COM, no-op debug stub) -> bodies checked against the FULL asm of both functions
// THIS session (decomp/strat_all.asm 0x00425b00-0x00425caf, 0x00425cb0-0x00425d73).
// Canonical name 0x00425cb0 = Stratosphere_FatalErrorBox (majority family ~45 call
// sites; the 9 Fatal_ErrorBox macros renamed in this session per the V090 row).

#define CJoystickInput_Shutdown   RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004e3cb0) // RET 0 @0x004e3cd1 (PUSH ESI; MOV ESI,ECX; release [ESI+4] vtbl +0x20/+0x8; RET)
#define Explore_ShutdownGameWorld              RE_FUNC(void (__cdecl *)(void), 0x004acac0)                     // session/world list free; no caller cleanup @0x00425bac -> RET 0
#define D3DApp_Destroy              RE_FUNC(int (__cdecl *)(void), 0x00422ca0)                      // D3D device teardown; early exit POP ESI/RET @0x00422cb3 (RET 0)
#define D3DApp_GetLastErrorString              RE_FUNC(const char *(__cdecl *)(void), 0x00422c90)              // MOV EAX,0x005fd160 / RET @0x00422c95 (= g_D3DAppErrorBuf)
#define BlackBackdropWindow_Destroy              RE_FUNC(int (__cdecl *)(void), 0x00428930)                      // backdrop DestroyWindow; RET 0 (b801000000/c3 @0x0042894f, M091 row)
#define KeyboardHook_UninstallSystemKeyBlocker              RE_FUNC(int (__cdecl *)(void), 0x00428710)                      // keyboard-hook uninstall + screensaver; return 1, RET 0 (M091 row)
#define CFileManager_DestroyGlobalInstance RE_FUNC(void (__cdecl *)(void), 0x004dbab0)            // RET 0 @0x004dbaca (Release(1) on [0x005eaec0], clear)
#define NullSub_DebugLogStub      RE_FUNC(void (__cdecl *)(const char *, ...), 0x00404200)        // bare-RET no-op stub, RE_REPLACEd in net_sync.cpp:2995
typedef void (__stdcall *IAT_PostQuitMessage_t)(int nExitCode);
#define g_IAT_PostQuitMessage     PostQuitMessage                    // PUSH 0 / CALL [0x00600784] @0x00425ca0

#undef Stratosphere_FatalErrorBox   // RE_FUNC macro at 2737 (earlier call sites route through the patched VA)
// 0x00425cb0: __cdecl(const char *fmt, ...), plain RET @0x00425d73 (size 196).
// ASM-CHECKED IN FULL: buf = 0x100 B stack frame; wvsprintfA(buf, fmt, args) IAT
// [0x0060072c] @0x00425cba-c9 (args = [ESP+0x108] after SUB ESP,0x100 = first
// vararg slot); lstrcatA(buf, "\r\n") IAT [0x00600550] @0x00425cd3-9 (string read
// via Ghidra read_memory 0x00545460 this session); D3DApp_Pause(1) MOV ECX,1
// CALL 0x00422af0 @0x00425ce4; de-topmost guard [0x005749b8] != 0 AND +0xee4 != 0
// @0x00425ce9-d00 -> SetWindowPos IAT [0x006006b0] (g_hWnd=0x00574990,
// HWND_NOTOPMOST, 0,0,0,0, SWP_NOMOVE|SWP_NOSIZE=0x3); NullSub_DebugLogStub
// (0x00545448 = "Temporal Anomaly: %s\n", read this session, buf) @0x00425d17-26
// (ADD ESP,8 -> cdecl RET 0, and 0x00404200 is a no-op stub); MessageBoxA IAT
// [0x006006c8] (NULL, buf, buf, MB_OK=0) @0x00425d29-37; guard block re-read
// @0x00425d3d repeated with HWND_TOPMOST (-1); D3DApp_Pause(0) XOR ECX,ECX
// @0x00425d65. The old "NullSub_DebugLogStub" naming of the REPLY was verified
// genuine only because 0x00404200 really is that no-op stub (net_sync.cpp:2995).
void __cdecl Stratosphere_FatalErrorBox(const char *fmt, ...) {
    char buf[0x100];                                  // SUB ESP,0x100 @0x00425cb4
    va_list args;
    va_start(args, fmt);
    wvsprintfA(buf, fmt, args);                       // IAT [0x0060072c] @0x00425cc9
    va_end(args);
    lstrcatA(buf, kStr_545460); // "\r\n" IAT [0x00600550] @0x00425cd9

    D3DApp_Pause(1);                                  // MOV ECX,1 / CALL 0x00422af0 @0x00425ce4

    void *pMainApp = *g_p_5749b8;  // MOV EAX,[0x005749b8] @0x00425ce9
    if (pMainApp != NULL && *(int *)((uint8_t *)pMainApp + 0xee4) != 0) { // +0xee4 test @0x00425cf8-00
        g_IAT_SetWindowPos(g_hWnd, HWND_NOTOPMOST, 0, 0, 0, 0,
                           SWP_NOMOVE | SWP_NOSIZE);  // IAT [0x006006b0] @0x00425d02-15
    }

    NullSub_DebugLogStub(kStr_545448, buf); // "Temporal Anomaly: %s\n" @0x00425d17-26

    g_IAT_MessageBoxA(NULL, buf, buf, MB_OK);         // IAT [0x006006c8] @0x00425d29-37

    pMainApp = *g_p_5749b8;        // re-read @0x00425d3d
    if (pMainApp != NULL && *(int *)((uint8_t *)pMainApp + 0xee4) != 0) {
        g_IAT_SetWindowPos(g_hWnd, HWND_TOPMOST, 0, 0, 0, 0,
                           SWP_NOMOVE | SWP_NOSIZE);  // @0x00425d50-63
    }

    D3DApp_Pause(0);                                  // XOR ECX,ECX / CALL 0x00422af0 @0x00425d65
}
RE_REPLACE_SIG(0x00425cb0, Stratosphere_FatalErrorBox, "d3dapp.cpp", "8b4c240481");

#undef App_Shutdown                   // RE_FUNC macro at 10438 (pump call 11066 routes through the patched VA)
// 0x00425b00: App_Shutdown (reply "Stratosphere_ShutdownApplication") -
// __cdecl(void), plain RET @0x00425caf (size 432). ASM-CHECKED IN FULL:
// guard g_AppShouldExit [0x00574998] early-out @0x00425b0a (JNZ 0x00425cac);
// if [0x005fe230] != NULL the ClearScreenBuffers triple inlined (two 8x
// colour-fill Blt vtable +0x14 retry loops, rect [0x005b9e60] 0x00425b4a,
// flags 0x1000400, DDBLTFX on stack dwSize 0x64 @0x00425b1e / dwFillColor 0
// @0x00425b26, no other fields init kept) around one 8x D3D_Present(1) loop
// @0x00425b61-72; CNetWorldSyncManager_ShutdownAndDestroyGlobal(&g_NetSession_574644,0) @0x00425ba7;
// Explore_ShutdownGameWorld @0x00425bac; stats [0x005bc4a8] dtor+free+clear, single read,
// store INSIDE the branch @0x00425bb1-dd; SoftwareCursor_Destroy @0x00425bd5;
// CJoystickInput_Shutdown(0x005eee30) @0x00425bdf; sound Stop/Destroy pairs at
// 0x005bc1f0/0x005bb408/0x005b7a60 (ECX [0x005b78c8] re-read before EVERY
// call) + SoundShutdown/free @0x00425be4-5f, [0x005b78c8]=0 @0x00425c62
// inside the outer guard; d3dOk = D3DApp_Destroy @0x00425c6c then BlackBackdropWindow_Destroy
// @0x00425c73 BEFORE the test, d3dOk==0 -> FatalErrorBox(0x005453a4,
// D3DApp_GetLastErrorString()) @0x00425c7c-8c (PUSH errStr PUSH fmt ADD ESP,8);
// g_AppShouldExit=1 only AFTER that @0x00425c8f; KeyboardHook_UninstallSystemKeyBlocker @0x00425c99;
// PostQuitMessage(0) IAT [0x00600784] @0x00425c9e-a0;
// CFileManager_DestroyGlobalInstance @0x00425ca6.
void __cdecl App_Shutdown(void) {
    if (g_AppShouldExit != 0) {                       // 0x00425b00-0a
        return;
    }

    if (g_pBackBuffer_5fe230 != NULL) {                // 0x00425b10-18
        DDBLTFX bltfx;
        bltfx.dwSize = 0x64;                          // 0x00425b1e
        bltfx.dwFillColor = 0;                        // 0x00425b26

        int retries = 8;                              // 0x00425b2e
        for (;;) {
            void *surf = (void *)g_pBackBuffer_5fe230; // re-read @0x00425b35
            Surf_Blt_t pfnBlt = ((Surf_Blt_t *)(*(void ***)surf))[5]; // CALL [ECX+0x14] @0x00425b50
            if (pfnBlt(surf, g_pScreenRect_5b9e60, NULL, NULL,
                DDBLT_COLORFILL | DDBLT_WAIT, &bltfx) == DD_OK) {
                break;                                // 0x00425b55
            }
            if (--retries <= 0) break;                // 0x00425b57-5a
        }

        retries = 8;                                  // 0x00425b5c
        while (D3D_Present(1) == 0) {                 // MOV ECX,1 / CALL 0x00425530 @0x00425b66
            if (--retries <= 0) break;                // 0x00425b6f-72
        }

        retries = 8;                                  // 0x00425b74
        for (;;) {
            void *surf = (void *)g_pBackBuffer_5fe230; // re-read @0x00425b79
            Surf_Blt_t pfnBlt = ((Surf_Blt_t *)(*(void ***)surf))[5]; // @0x00425b94
            if (pfnBlt(surf, g_pScreenRect_5b9e60, NULL, NULL,
                DDBLT_COLORFILL | DDBLT_WAIT, &bltfx) == DD_OK) {
                break;                                // 0x00425b97
            }
            if (--retries <= 0) break;                // 0x00425b9b-9e
        }
    }

    CNetWorldSyncManager_ShutdownAndDestroyGlobal(&g_NetSession_574644, 0);          // 0x00425ba0-a7
    Explore_ShutdownGameWorld();                                   // 0x00425bac

    void *pStats = g_GameStats_5bc4a8;                // MOV ESI,[0x005bc4a8] @0x00425bb1
    if (pStats != NULL) {
        CGameStatsScreen_Destructor(pStats);          // 0x00425bbd
        Mem_Free(pStats);                             // 0x00425bc3
        g_GameStats_5bc4a8 = NULL;                    // 0x00425bcb
    }

    SoftwareCursor_Destroy();                                   // 0x00425bd5
    CJoystickInput_Shutdown(((void *)(uintptr_t)&g_JoystickInputObj)); // MOV ECX,0x005eee30 / CALL 0x004e3cb0 @0x00425bdf

    if (g_SoundMgr_5b78c8 != NULL) {                     // 0x00425be4-ec
        Sound_Stop(g_SoundMgr_5b78c8, g_hMenuMusic_5bc1f0);        // ECX re-read @0x00425bee
        Sound_DestroyStream(g_SoundMgr_5b78c8, g_hMenuMusic_5bc1f0);
        Sound_Stop(g_SoundMgr_5b78c8, g_hGameMusicA_5bb408);
        Sound_DestroyStream(g_SoundMgr_5b78c8, g_hGameMusicA_5bb408);
        Sound_Stop(g_SoundMgr_5b78c8, g_hGameMusicB_5b7a60);
        Sound_DestroyStream(g_SoundMgr_5b78c8, g_hGameMusicB_5b7a60);

        void *pSnd = g_SoundMgr_5b78c8;                  // MOV ESI,[0x005b78c8] @0x00425c48
        if (pSnd != NULL) {
            SoundShutdown(pSnd);                      // 0x00425c54
            Mem_Free(pSnd);                           // 0x00425c5a
        }
        g_SoundMgr_5b78c8 = NULL;                        // 0x00425c62
    }

    int d3dOk = D3DApp_Destroy();                       // 0x00425c6c
    BlackBackdropWindow_Destroy();                                   // 0x00425c73 (before the test)
    if (d3dOk == 0) {                                 // 0x00425c78-7a
        Stratosphere_FatalErrorBox(g_szFmtString_5453a4,
                                    D3DApp_GetLastErrorString());  // 0x00425c7c-8c (ADD ESP,8)
    }

    g_AppShouldExit = 1;                              // 0x00425c8f (NOT before the teardown)
    KeyboardHook_UninstallSystemKeyBlocker();                                   // 0x00425c99
    g_IAT_PostQuitMessage(0);                         // PUSH 0 / CALL [0x00600784] @0x00425c9e-a0
    CFileManager_DestroyGlobalInstance();             // 0x00425ca6
}
RE_REPLACE_SIG(0x00425b00, App_Shutdown, "d3dapp.cpp", "a198495700");

// ============================================================================
// I104 chunk 1 (P091a_prep, session 538): 8 of the 25 M091 functions live in the
// software-cursor region 0x00428070..0x00428320. The six self-testable ones
// landed from the prep and are covered by src/selftest/st_d3dapp.cpp (differential
// PASS proves args/RET n/semantics); 0x00428070 CSoftwareCursorFrame_BltToSurface
// and 0x00428320 SoftwareCursor_Destroy are NOT TESTABLE (DDraw COM vtable,
// CRITICAL_SECTION, heap teardown) and are checked against the FULL asm of each.
// The prep's struct/typedef block is redundant: CSoftwareCursorManager,
// CCursorSprite, MouseCallbackEvent and the four sprite globals were already
// verified in cursor.h (included at :10718); field names below are the cursor.h
// ones. The 0x00428120/160/1e0/240/260/320 and cursor.h RE_FUNC macros
// stay in place - older call sites keep them and reach the patched VA at runtime.
// ============================================================================

#undef CSoftwareCursorManager_FixedToPixel  // cursor.h:207 RE_FUNC macro (call site :12535 keeps it -> patched VA)

// 0x00428120: __stdcall(const RECT *pSrc, int32_t dx, int32_t dy, RECT *pDst),
// RET 0x10 (seen at 0x00428152, chunk-4 session). The 0x00428120 macro
// (:12575) passes self in ECX but the fn reads only [ESP+4..0x10], so the
// stdcall form has the identical stack layout. Screen rect -> sprite-local rect.
#undef Rect_OffsetToLocal  // M132b: thunk macro ends; rebuilt body (RE_REPLACE_SIG :13726) follows
void __stdcall Rect_OffsetToLocal(const RECT *pSrc, int32_t dx, int32_t dy, RECT *pDst)
{
    pDst->left   = pSrc->left   - dx;
    pDst->top    = pSrc->top    - dy;
    pDst->right  = pSrc->right  - dx;
    pDst->bottom = pSrc->bottom - dy;
}
RE_REPLACE_SIG(0x00428120, Rect_OffsetToLocal, "d3dapp.cpp", "8b4424048b");

// 0x00428160: __stdcall(const RECT *pR1, const RECT *pR2, RECT *pOut), RET 0xc
// (seen at 0x004281d2/0x004281da, chunk-4 session). 1 + clamped intersection in
// *pOut when the rects overlap (touching edges count), 0 leaves *pOut untouched.
#undef Rect_Intersect  // M132b: thunk macro ends; rebuilt body (RE_REPLACE_SIG :13753) follows
int32_t __stdcall Rect_Intersect(const RECT *pR1, const RECT *pR2, RECT *pOut)
{
    int32_t r2Left = pR2->left;
    if (pR1->right < r2Left) {
        return 0;
    }
    int32_t r1Left = pR1->left;
    if (r1Left > pR2->right) {
        return 0;
    }
    if (pR1->top > pR2->bottom) {
        return 0;
    }
    if (pR1->bottom < pR2->top) {
        return 0;
    }
    pOut->left   = (r1Left > r2Left) ? r1Left : r2Left;
    pOut->top    = (pR1->top > pR2->top) ? pR1->top : pR2->top;
    pOut->right  = (pR1->right < pR2->right) ? pR1->right : pR2->right;
    pOut->bottom = (pR1->bottom < pR2->bottom) ? pR1->bottom : pR2->bottom;
    return 1;
}
RE_REPLACE_SIG(0x00428160, Rect_Intersect, "d3dapp.cpp", "8b4424048b");

// 0x004281e0: __thiscall(CSoftwareCursorManager *self), RET 0.
// nFixedX (+0x70) -> [0, +0x120], nFixedY (+0x74) -> [0, +0x124]; +0x120/+0x124
// are rcScaledBounds.right/bottom in the cursor.h verified layout (+0x118 RECT).
#undef CSoftwareCursorManager_ClampPosition  // M132b: thunk macro ends; rebuilt body (RE_REPLACE_SIG :13771) follows
void __attribute__((thiscall)) CSoftwareCursorManager_ClampPosition(CSoftwareCursorManager *self)
{
    if (self->nFixedX < 0) {
        self->nFixedX = 0;
    } else if (self->nFixedX > self->rcScaledBounds.right) {
        self->nFixedX = self->rcScaledBounds.right;
    }
    if (self->nFixedY < 0) {
        self->nFixedY = 0;
    } else if (self->nFixedY > self->rcScaledBounds.bottom) {
        self->nFixedY = self->rcScaledBounds.bottom;
    }
}
RE_REPLACE_SIG(0x004281e0, CSoftwareCursorManager_ClampPosition, "d3dapp.cpp", "8b417085c0");

// 0x00428220: __thiscall(self, int32_t fixedVal), RET 4 (cursor.h:205-207).
// Fixed -> pixel scaling by nCoordShift (+0x4c): shift < 0 -> SHL(-shift),
// shift > 0 -> SAR(shift), shift == 0 -> unchanged.
int32_t __attribute__((thiscall)) CSoftwareCursorManager_FixedToPixel(CSoftwareCursorManager *self, int32_t val)
{
    int32_t shift = self->nCoordShift;
    if (shift < 0) {
        return val << (-shift);
    }
    if (shift > 0) {
        return val >> shift;
    }
    return val;
}
RE_REPLACE_SIG(0x00428220, CSoftwareCursorManager_FixedToPixel, "d3dapp.cpp", "8b494c85c9");

// 0x00428240: __thiscall(self, int32_t pixelVal), RET 4 (macro at :12309:
// one pushed arg + no ADD ESP at the call site). Pixel -> fixed scaling,
// the inverse direction of 0x00428220: shift < 0 -> val >> (-shift),
// shift > 0 -> val << shift.
#undef CSoftwareCursorManager_PixelToFixed  // M132b: thunk macro ends; rebuilt body (RE_REPLACE_SIG :13804) follows
int32_t __attribute__((thiscall)) CSoftwareCursorManager_PixelToFixed(CSoftwareCursorManager *self, int32_t val)
{
    int32_t shift = self->nCoordShift;
    if (shift < 0) {
        return val >> (-shift);
    }
    if (shift > 0) {
        return val << shift;
    }
    return val;
}
RE_REPLACE_SIG(0x00428240, CSoftwareCursorManager_PixelToFixed, "d3dapp.cpp", "8b494c85c9");

// 0x00428260: __thiscall(CSoftwareCursorManager *self), RET 0 (macro at :12310).
// Scale nFixedX/nFixedY by nCoordShift, notify the mouse callback (+0x174) with
// WM_MOUSEMOVE (0x200) and a MouseCallbackEvent on the stack, then export the
// pixel coordinates through pExportPixelX/Y (+0x80/+0x84) via InterlockedExchange
// (IAT [0x006005a4]).
#undef CSoftwareCursorManager_SyncSharedPosition  // M132b: thunk macro ends; rebuilt body (RE_REPLACE_SIG :13844) follows
void __attribute__((thiscall)) CSoftwareCursorManager_SyncSharedPosition(CSoftwareCursorManager *self)
{
    int32_t shift = self->nCoordShift;
    int32_t pixX = self->nFixedX;
    if (shift < 0) {
        pixX <<= (-shift);
    } else if (shift > 0) {
        pixX >>= shift;
    }
    int32_t pixY = self->nFixedY;
    if (shift < 0) {
        pixY <<= (-shift);
    } else if (shift > 0) {
        pixY >>= shift;
    }

    if (self->pfnMouseCallback != NULL) {
        MouseCallbackEvent ev;
        ev.x = pixX;
        ev.y = pixY;
        ev.hWnd = self->hWndMain;   // event +0x08 = manager +0x000 (cursor.h:22-28)
        ev.unk_0c = 0;
        ev.unk_10 = 0;
        self->pfnMouseCallback(0x200, &ev);   // fastcall ECX = uMsg, EDX = &ev
    }

    if (self->pExportPixelX != NULL) {
        InterlockedExchange(self->pExportPixelX, pixX);
    }
    if (self->pExportPixelY != NULL) {
        InterlockedExchange(self->pExportPixelY, pixY);
    }
}
RE_REPLACE_SIG(0x00428260, CSoftwareCursorManager_SyncSharedPosition, "d3dapp.cpp", "83ec145355");

#undef CSoftwareCursorFrame_BltToSurface  // cursor.h:197 RE_FUNC macro (call sites :12702 keep it -> patched VA)

// 0x00428070: __thiscall(CCursorSprite *self, IDirectDrawSurface2 *pDestSurf,
// RECT *pDestRect, RECT *pSrcRect), RET 0xc. NOT TESTABLE (IDirectDrawSurface2
// COM vtable +0x60 IsLost / +0x14 Blt + reload helper 0x00421f50).
// ASM-CHECKED IN FULL THIS session (0x00428070-0x0042811f, 175 B):
// - pSurface (+0x00) NULL -> EAX = 0x88760037 (0x0042807c), frame restored;
// - stack RECT lives at [ESP+8..0x14] after the PUSH ESI/PUSH EDI (frame SUB
//   ESP,0x10; RET 0xc pops the three stack args at +0x1c/+0x20/+0x24 there);
// - nNumFrames (+0x9c) == 1 -> copy *pSrcRect (0x00428094-0af); else
//   yOffset = nCurrentFrame (+0xa0) IMUL nFrameHeight (+0xa4) @0x004280bf is
//   added to TOP and BOTTOM only, left/right copied unchanged (0x004280b5-0e1);
// - IsLost (vtbl +0x60) runs on the SPRITE surface: PUSH EDX (this) @0x004280e7,
//   CALL [EAX+0x60]; EAX != 0 (lost) -> 0x00421f50 called fastcall with
//   ECX = [ESI] re-read and EDX = ESI+0x1c (szFilename) @0x004280ef-f4, no
//   caller cleanup follows (0x004280f9 is the next block) -> RET 0;
// - Blt (vtbl +0x14) runs on *pDestSurf (ECX=[EAX] @0x00428108): args
//   pDestRect ([ESP+0x30] = arg2), pSurface re-read from [ESI] @0x0042810b,
//   &stackRECT, 0x01008000 (DDBLT_WAIT|DDBLT_KEYSRC), NULL; the Blt HRESULT is
//   the return value (EAX reaches POP EDI/POP ESI/RET 0xc untouched).
HRESULT __attribute__((thiscall)) CSoftwareCursorFrame_BltToSurface(
    CCursorSprite *self, IDirectDrawSurface2 *pDestSurf, RECT *pDestRect, RECT *pSrcRect)
{
    IDirectDrawSurface2 *pSurf = self->pSurface;   // 0x00428076 MOV EDX,[ESI]
    if (pSurf == NULL) {
        return (HRESULT)0x88760037;                // 0x0042807c
    }

    RECT srcRect;                                  // [ESP+8..0x14] in the asm
    if (self->nNumFrames == 1) {                   // 0x0042808f CMP EAX,1 / JNZ
        srcRect = *pSrcRect;                       // 0x00428094-0af
    } else {
        int32_t yOffset = self->nCurrentFrame * self->nFrameHeight; // 0x004280b5-0bf
        srcRect.left   = pSrcRect->left;           // 0x004280c6-0c8
        srcRect.right  = pSrcRect->right;          // 0x004280cc-0cf
        srcRect.top    = pSrcRect->top + yOffset;  // 0x004280d3-0dd
        srcRect.bottom = pSrcRect->bottom + yOffset; // 0x004280d6-0e1
    }

    if (DDSurf_IsLost(pSurf) != DD_OK) {           // 0x004280e5-0ed, vtbl +0x60
        DDrawUtil_ReLoadBitmapSurface(self->pSurface, self->szFilename); // 0x004280ef-f4
    }

    // 0x004280f9-0117, vtbl +0x14; [ESI] re-read at 0x0042810b (the reload may
    // have replaced the surface pointer) - kept as a fresh load of self->pSurface.
    return DDSurf_Blt(pDestSurf, pDestRect, self->pSurface, &srcRect,
                      0x01008000, NULL);
}
RE_REPLACE_SIG(0x00428070, CSoftwareCursorFrame_BltToSurface, "d3dapp.cpp", "83ec10568b");

// 0x00428320: int __cdecl(void), plain RET at 0x0042846c (size 333). NOT TESTABLE
// (Enter/LeaveCriticalSection IAT [0x0060058c]/[0x00600618], the 0x00427e10 draw
// path, Dtor 0x004e1c00 + CRT free 0x00523220 teardown).
// ASM-CHECKED IN FULL THIS session (0x00428320-0x0042846c; EBP = 0 is the NULL
// sentinel, ECX carries the manager through the whole fn):
// - mgr = [0x00574be0]; mgr == 0 jumps straight to the sprite block @0x004283d6,
//   which then runs with ECX = 0: the four 0x004e24f0 calls get this = 0 and the
//   tail free is skipped - kept below as passing NULL;
// - bCursorHidden (+0x58) != 1 (CMP EAX,1 / JZ 0x004283b6): EDI = mgr+0x140,
//   1 stored @0x00428349 BEFORE EnterCriticalSection @0x0042834d;
//   EBX = pPrimarySurface (+0x8) @0x00428353; nLastPixelX (+0x78) = -1
//   @0x0042835d BEFORE GetPixelPosition (0x004284d0: PUSH &pt (stack scratch
//   [ESP+0x10]), CALL 0x00428364, no caller cleanup => RET 4 confirmed at this
//   site); pActiveCursor (+0x5c) NULL -> position compare @0x00428379, else
//   AdvanceAnimation (0x00428470, ECX=sprite, TEST EAX @0x00428375 with no
//   cleanup => RET 4-callee confirmed: plain RET 0) and non-zero -> redraw;
//   redraw also when the compare at 0x00428379-8d fails (note +0x78 is -1
//   there, exactly as prep); SaveUnderAndDraw = PUSH 1/PUSH 1/PUSH EBX/
//   CALL 0x00427e10 @0x0042838f-96, no cleanup => RET 0xc confirmed, then
//   [ESI+0x78/0x7c] = pt; LeaveCriticalSection + ECX reload @0x004283b0;
// - +0x94 cleared through ECX (= the hidden-path mgr) @0x004283b6, +0x54
//   through a FRESH [0x00574be0] load @0x004283bc, SetActiveCursorSprite with
//   ECX reloaded @0x004283c5 (PUSH 0, CALL 0x004e2530, no cleanup @0x004283d0
//   => RET 4, matches cursor.cpp:709), then ECX = [0x00574be0] @0x004283d0;
// - four sprite slots in order 0x005b78d4 / 0x005bbe60 / 0x005b89c4 /
//   0x005b7cf4: guard != 0, PUSH slot, CALL 0x004e24f0 (ECX = current ECX;
//   RET 4 - no caller cleanup at 0x004283e5 etc., matches cursor.cpp:591),
//   then ECX = [0x00574be0] reload and only THEN the slot store 0
//   (0x004283e5/0x004283eb pattern);
// - tail @0x00428442: ECX != 0 -> Dtor 0x004e1c00 @0x0042844c (bare CALL, next
//   is PUSH ESI => RET 0), PUSH ESI / CALL 0x00523220 / ADD ESP,4 (cdecl free),
//   [0x00574be0] = 0 @0x0042845a; EAX = 1 @0x00428463.
#undef SoftwareCursor_Destroy  // M132b: thunk macro ends; rebuilt body (RE_REPLACE_SIG :13995) follows
int __cdecl SoftwareCursor_Destroy(void)
{
    CSoftwareCursorManager *mgr = g_pSoftwareCursorManager;      // 0x00428320
    if (mgr != NULL) {
        if (mgr->bCursorHidden != 1) {                           // 0x0042833e-41
            mgr->bCursorHidden = 1;                              // 0x00428349 (BEFORE Enter)
            EnterCriticalSection(&mgr->csLock);                  // LEA EDI,[ESI+0x140] 0x00428343
            IDirectDrawSurface2 *pPrimary = mgr->pPrimarySurface; // 0x00428353
            mgr->nLastPixelX = -1;                               // 0x0042835d
            POINT pt;                                            // stack scratch [ESP+0x10/0x14]
            CSoftwareCursorManager_GetPixelPosition(mgr, &pt);   // 0x00428364 (RET 4 at this site)
            bool bRedraw = false;
            if (mgr->pActiveCursor != NULL) {                    // 0x00428369-6e
                if (CSoftwareCursorSprite_AdvanceAnimation(mgr->pActiveCursor) != 0) {
                    bRedraw = true;                              // 0x00428377 JNZ
                }
            }
            if (!bRedraw &&
                (mgr->nLastPixelX != pt.x || mgr->nLastPixelY != pt.y)) { // 0x00428379-8d
                bRedraw = true;
            }
            if (bRedraw) {
                CSoftwareCursorManager_SaveUnderAndDraw(mgr, pPrimary, 1, 1); // 0x00427e10 (real body, RET 0xc)
                mgr->nLastPixelX = pt.x;                         // 0x004283a3
                mgr->nLastPixelY = pt.y;                         // 0x004283a6
            }
            LeaveCriticalSection(&mgr->csLock);                  // 0x004283a9-ad
            mgr = g_pSoftwareCursorManager;                      // 0x004283b0 (ECX reload)
        }
        mgr->bSaveUnder1Valid = 0;                               // 0x004283b6 (ECX = mgr)
        g_pSoftwareCursorManager->bSaveUnderBothBuffers = 0;     // fresh load 0x004283bc-cc
        CSoftwareCursorManager_SetActiveCursorSprite(g_pSoftwareCursorManager, NULL); // 0x004283c1-cb
        mgr = g_pSoftwareCursorManager;                          // 0x004283d0
    }

    // destroy order 0x005b78d4/0x005bbe60/0x005b89c4/0x005b7cf4 (Shell/Finger/
    // Cancel/Wait); mgr (ECX) is the CURRENT global - NULL when the manager was
    // NULL on entry - and reloaded after every 0x004e24f0 call, before the slot
    // store (0x004283e0/0x004283e5/0x004283eb pattern).
    if (g_pCursorSpriteDefault_5b78d4 != NULL) {                   // 0x004283d6-dd
        CSoftwareCursorManager_DestroyCursorSprite(mgr, (CCursorSprite *)g_pCursorSpriteDefault_5b78d4); // 0x004283e0
        mgr = g_pSoftwareCursorManager;                          // 0x004283e5
        g_pCursorSpriteDefault_5b78d4 = NULL;                      // 0x004283eb
    }
    if (g_pCursorSpriteStyle1_5bbe60 != NULL) {                  // 0x004283f1-f8
        CSoftwareCursorManager_DestroyCursorSprite(mgr, (CCursorSprite *)g_pCursorSpriteStyle1_5bbe60); // 0x004283fb
        mgr = g_pSoftwareCursorManager;                          // 0x00428400
        g_pCursorSpriteStyle1_5bbe60 = NULL;                     // 0x00428406
    }
    if (g_pCursorSpriteStyle2_5b89c4 != NULL) {                  // 0x0042840c-13
        CSoftwareCursorManager_DestroyCursorSprite(mgr, (CCursorSprite *)g_pCursorSpriteStyle2_5b89c4); // 0x00428416
        mgr = g_pSoftwareCursorManager;                          // 0x0042841b
        g_pCursorSpriteStyle2_5b89c4 = NULL;                     // 0x00428421
    }
    if (g_pCursorSpriteStyle3_5b7cf4 != NULL) {                    // 0x00428427-2e
        CSoftwareCursorManager_DestroyCursorSprite(mgr, (CCursorSprite *)g_pCursorSpriteStyle3_5b7cf4);   // 0x00428431
        mgr = g_pSoftwareCursorManager;                          // 0x00428436
        g_pCursorSpriteStyle3_5b7cf4 = NULL;                       // 0x0042843c
    }

    if (mgr != NULL) {                                           // 0x00428442-4a
        CSoftwareCursorManager_Dtor(mgr);                        // 0x0042844c (cursor.cpp body, RET 0)
        Mem_Free(mgr);                                           // 0x00428451-57 (CALL 0x00523220, ADD ESP,4)
        g_pSoftwareCursorManager = NULL;                         // 0x0042845a
    }
    return 1;                                                    // 0x00428463 MOV EAX,1
}
RE_REPLACE_SIG(0x00428320, SoftwareCursor_Destroy, "d3dapp.cpp", "8b0de04b57");

// ============================================================================
// I104 chunk 2 (P091b_prep.txt, session 539): cursor sprite animation + standard
// handle release (0x00428470/0x004284d0/0x00428510), the loading-bar total helper
// (0x00428590) and the loading-progress-bar / keyboard-hook / black-backdrop group
// (0x004285c0..0x00428880). Structs and IAT helpers come from cursor.h / globals.h
// and this file's existing macros; the prep's four NEW TYPE blocks are rejected
// (pack rule 2).
// 0x00428590/0x004285c0: fnctx THIS session shows EXACTLY ONE caller each, at
// 0x004aa7b7 / 0x004aa7be, both inside the shared body 0x004aa6d0 which is reached
// only through the two rebuilt thunks Explore_InitGameWorld / Explore_InitCutsceneWorld
// (explore.cpp:5092/:5099; the two thunks are the only xrefs, verified session 392).
// The original epilogue of 0x00428590 is RET 0x8 (0x004285b0 c20800, seen THIS
// session) and the original caller has no ADD ESP - but no live caller of the
// original remains: all callers are our C code (explore.cpp:4704..4712), so both
// hooks keep the GCC __fastcall (caller-cleanup) convention those sites use.
// 0x00428590 canonical rename (the V091 row's "I104 decides this once" item): the
// "D3DDeviceScore" story is REFUTED (docs/rebuild_replies_digest.md:707, both notes
// there point at the single 0x004aa7b7..be loading-bar call), so the canonical name
// is LoadingProgressBar_ComputeTotal; explore.cpp's RE_FUNC macro and its two C
// call sites are renamed to match (one name per VA).
// ============================================================================

// ---- IAT slots + .bss globals first named in this chunk (slot/global addresses
// are the CALL [addr] / store sites in the fnctx asm read THIS session) ----
typedef HGDIOBJ (__stdcall *IAT_GetStockObject_t)(int);
#define g_IAT_GetStockObject        GetStockObject  // @0x0042880a
typedef DWORD (__stdcall *IAT_GetCurrentThreadId_t)(void);
#define g_IAT_GetCurrentThreadId    GetCurrentThreadId // @0x004286e1
typedef BOOL (__stdcall *IAT_UnhookWindowsHookEx_t)(HHOOK);
#define g_IAT_UnhookWindowsHookEx   UnhookWindowsHookEx // @0x0042872b
typedef LRESULT (__stdcall *IAT_CallNextHookEx_t)(HHOOK, int, WPARAM, LPARAM);
#define g_IAT_CallNextHookEx        CallNextHookEx  // P091b claim (0x00428750 not asm-read this session)
typedef BOOL (__stdcall *IAT_SystemParametersInfoA_t)(UINT, UINT, PVOID, UINT);
#define g_IAT_SystemParametersInfoA SystemParametersInfoA // @0x004286db / 0x0042871b
typedef HHOOK (__stdcall *IAT_SetWindowsHookExA_t)(int, HOOKPROC, HINSTANCE, DWORD);
#define g_IAT_SetWindowsHookExA     SetWindowsHookExA // @0x004286f1
typedef ATOM (__stdcall *IAT_RegisterClassA_t)(const WNDCLASSA *);
#define g_IAT_RegisterClassA        RegisterClassA   // @0x00428821
typedef HWND (__stdcall *IAT_CreateWindowExA_t)(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
#define g_IAT_CreateWindowExA       CreateWindowExA  // @0x00428854

#ifndef g_pLoadingProgressBar
#endif
#ifndef ADDR_EmptyStr
#endif
#define g_szBlackWinClassName  ((LPCSTR)(uintptr_t)0x00545614) // "StratBlackWin" (Ghidra read_memory 0x00545600 THIS session)

// 0xC4-byte loading progress bar behind g_pLoadingProgressBar (0x00574be4): only
// +0x40 is seen in this chunk (MOV dword ptr [EAX+0x40],1 at 0x004285d1 before the
// destructor run); the rest belongs to the un-rebuilt 0x0051bed0/0x0051c090 pair.
#include "loading_bar.h"   // CLoadingProgressBar: one definition (work log 11.53); +0x40 is m_bAborted
static_assert(sizeof(CLoadingProgressBar) == 0xC4, "CLoadingProgressBar size");

// External callees; the pushes/stack balance are the 0x004285c0 asm read THIS
// session. Ctor arg order (my own ESP trace of the pushes 0x00428690-0x004286a8:
// with ESP=0x9C at 0x00428697 the LEA gives the bg-name buffer (frame slot
// +0x20), and with ESP=0x94 at 0x0042869e the LEA gives the RECT at slot +0x10;
// reversing the push order): (total, &RECT, 0xe67b6c, szBgName, 1, 0xc0c0c0, 0)
// - exactly the P091b call and the V091 row. The caller does NO ADD ESP after
// CALL 0x0051bed0, and POP EDI/ESI/EBX at 0x004286b5-b7 must land on their
// 0x004285cc-ca slots -> the ctor pops the 7 args itself: RET 0x1C.
#define CLoadingProgressBar_Constructor \
    RE_FUNC(CLoadingProgressBar *(__attribute__((thiscall)) *)(void *self, int a1, RECT *pBarRect, uint32_t color1, const char *szBgName, int a5, uint32_t color2, int a7), 0x0051bed0)
// dtor: DIRECT CALL 0x0051c090 with ECX=ESI at 0x004285e2-4 (not a vtable call here).
#define CLoadingProgressBar_Destructor \
    RE_FUNC(void (__attribute__((thiscall)) *)(CLoadingProgressBar *self), 0x0051c090)
// M124i bridge: the 0x005373c0 _itoa thunk is called as crt_itoa (crt_compat.h).
// Exe convention at the call site: PUSH 0xa @0x00428609, ADD ESP,0xc @0x0042867c.

// 0x00428470: __thiscall (ECX = pSprite), RET 0 (fnctx asm IN FULL THIS session;
// NOT TESTABLE: CALL [0x006007b0] timeGetTime -> wall-clock ticks). EBX = result
// (0/1), cached numFrames EDX at 0x0042847f is NOT re-read (0x0042849b/0x004284be
// both use EDX); the tick compare at 0x00428490-92 is UNSIGNED (JC exits).
// Callers 0x00428370/0x004e27f6/0x0050b864 are all thiscall-with-no-stack-args
// (fnctx THIS session); the first two sit in already-rebuilt bodies.
#undef CSoftwareCursorSprite_AdvanceAnimation   // cursor.h:199 RE_FUNC macro -> now the real body
int __attribute__((thiscall)) CSoftwareCursorSprite_AdvanceAnimation(CCursorSprite *self)
{
    uint32_t tick = imp_timeGetTime();          // 0x00428479 ff15 b0076000
    int32_t n = self->nNumFrames;               // 0x0042847f
    int advanced = 0;                           // 0x00428475-77 XOR EBX/EDI
    // 0x00428485-88 pre-test numFrames > 1 + 0x0042848a-92 loop head +
    // 0x004284be-0x004284c0 back edge (CMP EDX,1 -> constant here):
    while (n > 1 && tick >= self->dwNextFrameTime) {
        int32_t f = self->nCurrentFrame + 1;    // 0x00428494-9a
        self->nCurrentFrame = f;                // 0x0042849d
        if (f == n) {                           // 0x0042849b / 7506 / 0x004284a5
            self->nCurrentFrame = 0;
        }
        self->dwNextFrameTime = self->dwFrameDelayMs + self->dwNextFrameTime; // 0x004284ab-b3
        advanced = 1;                           // 0x004284b9
    }
    return advanced;                            // 0x004284c2 MOV EAX,EDI
}
RE_REPLACE_SIG(0x00428470, CSoftwareCursorSprite_AdvanceAnimation, "d3dapp.cpp", "5356578bf1");

// 0x004284d0: __thiscall (ECX = self, stack = pOutPt), RET 4. Self-tested; body
// per P091b (not independently asm-read this session; sig "8bd1568b4a" =
// MOV EDX,ECX / PUSH ESI / MOV ECX,[EDX+0x4c] agrees with the nCoordShift read).
// Shift convention is the cursor.h:205-206 one: shift < 0 -> SHL(-shift),
// shift > 0 -> arithmetic SAR.
#undef CSoftwareCursorManager_GetPixelPosition  // cursor.h:201 RE_FUNC macro -> now the real body
void __attribute__((thiscall)) CSoftwareCursorManager_GetPixelPosition(CSoftwareCursorManager *self, POINT *pOutPt)
{
    int shift = self->nCoordShift;
    int v = self->nFixedX;
    if (shift < 0) { v <<= -shift; }
    else if (shift > 0) { v >>= shift; }
    pOutPt->x = v;
    shift = self->nCoordShift;                  // re-read before the Y half (per P091b)
    v = self->nFixedY;
    if (shift < 0) { v <<= -shift; }
    else if (shift > 0) { v >>= shift; }
    pOutPt->y = v;
}
RE_REPLACE_SIG(0x004284d0, CSoftwareCursorManager_GetPixelPosition, "d3dapp.cpp", "8bd1568b4a");

// 0x00428510: __cdecl, RET 0. Self-tested (all-NULL guard paths; the callee call
// is never reached in the test, so "ECX = g_pSoftwareCursorManager" per P091b is
// not independently proven this session). Canonical name; this file's
// SoftwareCursor_ReleaseStandardHandles macro (:12307, used at :12337/:12361) stays and now reaches the
// hook. Sig "a1d4785b00" = MOV EAX,[0x005b78d4] = the Shell-slot guard (verified).
#undef SoftwareCursor_ReleaseStandardHandles  // M132b: thunk macro ends; rebuilt body (RE_REPLACE_SIG :14141) follows
void __cdecl SoftwareCursor_ReleaseStandardHandles(void)
{
    // four slots in address order 0x005b78d4 / 0x005bbe60 / 0x005b89c4 /
    // 0x005b7cf4 (the same order 0x00428320 destroys them in, :13096):
    // guard != NULL -> cursor.cpp's CSoftwareCursorManager_DestroyCursorSprite
    // (0x004e24f0, RET 4 confirmed there), then clear the slot.
    if (g_pCursorSpriteDefault_5b78d4 != NULL) {
        CSoftwareCursorManager_DestroyCursorSprite(g_pSoftwareCursorManager, (CCursorSprite *)g_pCursorSpriteDefault_5b78d4);
        g_pCursorSpriteDefault_5b78d4 = NULL;
    }
    if (g_pCursorSpriteStyle1_5bbe60 != NULL) {
        CSoftwareCursorManager_DestroyCursorSprite(g_pSoftwareCursorManager, (CCursorSprite *)g_pCursorSpriteStyle1_5bbe60);
        g_pCursorSpriteStyle1_5bbe60 = NULL;
    }
    if (g_pCursorSpriteStyle2_5b89c4 != NULL) {
        CSoftwareCursorManager_DestroyCursorSprite(g_pSoftwareCursorManager, (CCursorSprite *)g_pCursorSpriteStyle2_5b89c4);
        g_pCursorSpriteStyle2_5b89c4 = NULL;
    }
    if (g_pCursorSpriteStyle3_5b7cf4 != NULL) {
        CSoftwareCursorManager_DestroyCursorSprite(g_pSoftwareCursorManager, (CCursorSprite *)g_pCursorSpriteStyle3_5b7cf4);
        g_pCursorSpriteStyle3_5b7cf4 = NULL;
    }
}
RE_REPLACE_SIG(0x00428510, SoftwareCursor_ReleaseStandardHandles, "d3dapp.cpp", "a1d4785b00");

// 0x00428590: __fastcall (ECX, EDX; flags in the two stack slots), self-tested.
// Original epilogue RET 0x8 (0x004285b0 c20800, asm IN FULL THIS session): the
// ONLY caller 0x004aa7b7 lives in the rebuilt world-init body, so the hook uses
// the GCC caller-cleanup form of its real callers (see this chunk's header).
// Renamed per the digest:707 refutation (result = loading-bar total).
int __attribute__((fastcall)) LoadingProgressBar_ComputeTotal(int a, int b, int flag1, int flag2)
{
    int v = b + a * 10;                 // 0x00428590 LEA EAX,[ECX+ECX*4] + 0x00428599 LEA EAX,[EDX+EAX*2]
    if (flag1 != 0) { v += 200; }       // 0x0042859c TEST [ESP+4] / 0x0042859e ADD EAX,0xc8
    if (flag2 != 0) { v += 1000; }      // 0x004285a3 TEST [ESP+8] / 0x004285ab ADD EAX,0x3e8
    return v;
}
RE_REPLACE_SIG(0x00428590, LoadingProgressBar_ComputeTotal, "d3dapp.cpp", "8d04898b4c");

// 0x004285c0: __fastcall (ECX = total; 0x004285cd MOV EBX,ECX), RET 0 (no stack
// args). Body read IN FULL from the fnctx asm THIS session (NOT TESTABLE:
// Mem_Alloc/Mem_Free 0x00523420/0x00523220 + Ctor/Dtor 0x0051bed0/0x0051c090).
void __attribute__((fastcall)) LoadingProgressBar_Create(int total)
{
    CLoadingProgressBar *pOld = (CLoadingProgressBar *)g_pLoadingProgressBar; // 0x004285c0
    if (pOld != NULL) {                              // 0x004285c8-0x004285cf
        pOld->m_bAborted = 1;                           // 0x004285d1
        pOld = (CLoadingProgressBar *)g_pLoadingProgressBar; // 0x004285d8 re-read
        if (pOld != NULL) {                          // 0x004285de
            CLoadingProgressBar_Destructor(pOld);    // 0x004285e2-4 (ECX=pOld)
            Mem_Free(pOld);                          // 0x004285e9-ef PUSH/CALL/ADD ESP,4
        }
        g_pLoadingProgressBar = NULL;                // 0x004285f2 (only on this path)
    }

    // 0x004285fc-0x00428649: bar RECT from the selected display mode
    // ([0x005fe250] << 4 + 0x5fe254/+0x5fe258 = g_D3DAppModeTable[idx] .width/.height,
    // both SAR'd - signed, but mode sizes are > 0):
    int w = g_D3DAppModeTable[g_D3DAppCurModeIndex].width;   // 0x0042860b
    int h = g_D3DAppModeTable[g_D3DAppCurModeIndex].height;  // 0x00428611
    int mx = w >> 3;                                 // 0x00428619
    int hu = h >> 4;                                 // 0x00428622
    RECT rc;
    rc.left = mx;                                    // [ESP+0x10] @0x0042861e
    rc.top = ((hu << 3) - hu) << 1;                  // 0x00428629-35 + [ESP+0x14]
    rc.right = w - mx;                               // 0x0042861c + [ESP+0x18]
    rc.bottom = (hu * 3) * 5;                        // 0x0042863b + [ESP+0x1c]

    // 0x00428643-0x0042867c: copy "LOADINGBACKGROUND" + NUL, then _itoa(0,
    // end, 10) appends "0" -> the name is ALWAYS "LOADINGBACKGROUND0"
    // (digest :1293 / ai_analysis_index :148; XOR EAX,EAX @0x0042865e).
    char bgName[0x20];
    const size_t len = strlen(g_szLoadingBgName_545600) + 1; // SCASB strlen+1 0x00428643-47
    memcpy(bgName, g_szLoadingBgName_545600, len);           // MOVSD/MOVSB @0x0042864d-63
    crt_itoa(0, bgName + strlen(bgName), 10);            // 0x00428665-7c

    void *mem = Mem_Alloc(0xc4);                       // 0x0042867f-89
    if (mem != NULL) {                               // 0x0042868c-8e
        // ctor args per the push trace at 0x00428690-a8 (see the RE_FUNC block
        // above): (total, &rc, 0xe67b6c, bgName, 1, 0xc0c0c0, 0) - the bg-name
        // buffer is the frame slot right after the RECT, which is what the two
        // LEAs at 0x00428697/0x0042869e address.
        g_pLoadingProgressBar = CLoadingProgressBar_Constructor(
            mem, total, &rc, 0xe67b6c, bgName, 1, 0xc0c0c0, 0);
    } else {
        g_pLoadingProgressBar = NULL;                // 0x004286be
    }
}
RE_REPLACE_SIG(0x004285c0, LoadingProgressBar_Create, "d3dapp.cpp", "a1e44b5700");

// 0x004286d0: __cdecl, RET 0, EAX = 0/1 (0x004286fe-05 SETNZ/MOV EAX,ECX). Body
// read IN FULL THIS session (NOT TESTABLE: installs a live WH_KEYBOARD hook).
// Single caller 0x00424ae1 in Win_CreateMainWindow (WinMain region, rebuilt :11602;
// RE_NOTES:33325: g_bClipCursorEnabled gates it) and it ignores the return -
// the old macro here (:10881) had a void type.
#undef KeyboardHook_InstallSystemKeyBlocker     // :10881 RE_FUNC macro -> now the real body
int __cdecl KeyboardHook_InstallSystemKeyBlocker(void)
{
    // 0x004286d0-0x004286db: SystemParametersInfoA(SPI_SETSCREENSAVERRUNNING=0x61,
    // 1, &g_OldScreenSaverState, 0) via CALL [0x00600774].
    g_IAT_SystemParametersInfoA(0x61, 1, &g_OldScreenSaverState, 0);
    // 0x004286e1-0x004286f9: SetWindowsHookExA(WH_KEYBOARD=2, proc RAW VA
    // 0x00428750, NULL, GetCurrentThreadId()) -> g_hKeyboardHook; the raw VA
    // keeps pointing at the patched slot, i.e. reaches the proc below.
    g_hKeyboardHook = g_IAT_SetWindowsHookExA(WH_KEYBOARD, RE_FUNC(HOOKPROC, 0x00428750),
                                              NULL, g_IAT_GetCurrentThreadId());
    return g_hKeyboardHook != NULL ? 1 : 0;
}
RE_REPLACE_SIG(0x004286d0, KeyboardHook_InstallSystemKeyBlocker, "d3dapp.cpp", "6a0068e84b");

// 0x00428710: __cdecl, RET 0, returns 1 (0x0042873b). Body read IN FULL THIS
// session (NOT TESTABLE: live SystemParametersInfoA/UnhookWindowsHookEx). Single
// caller 0x00425c99 inside the rebuilt App_Shutdown (:12869 calls it through the
// KeyboardHook_UninstallSystemKeyBlocker macro :12723, which stays and reaches this hook). Canonical name
// per the M091 row note at :12723 ("keyboard-hook uninstall + screensaver").
#undef KeyboardHook_UninstallSystemKeyBlocker  // M132b: thunk macro ends; rebuilt body (RE_REPLACE_SIG :14242) follows
int __cdecl KeyboardHook_UninstallSystemKeyBlocker(void)
{
    g_IAT_SystemParametersInfoA(0x61, 0, &g_OldScreenSaverState, 0); // 0x00428710-1b
    if (g_hKeyboardHook != NULL) {                 // 0x00428721-28
        g_IAT_UnhookWindowsHookEx(g_hKeyboardHook);// 0x0042872a-b CALL [0x00600764]
        g_hKeyboardHook = NULL;                    // 0x00428731
    }
    return 1;
}
RE_REPLACE_SIG(0x00428710, KeyboardHook_UninstallSystemKeyBlocker, "d3dapp.cpp", "6a0068e84b");

// 0x00428750: __stdcall (code, wParam, lParam), RET 0xc - the WH_KEYBOARD hook
// proc (name kept from P091b; WH_KEYBOARD, not LL). Self-tested on the three
// block paths (return 1) ONLY: the test never reaches CallNextHookEx, so the
// IAT slot [0x0060076c], the code<0 path and the VK_CONTROL tracking branch
// remain P091b claims, not asm-verified this session.
LRESULT __stdcall KeyboardHook_LowLevelProc(int code, WPARAM wParam, LPARAM lParam)
{
    if (code < 0) {
        return g_IAT_CallNextHookEx(g_hKeyboardHook, code, wParam, lParam);
    }
    // VK_CONTROL (0x11) tracking: lParam bit31 = 1 -> key being RELEASED.
    int32_t ctrlDown;
    if (wParam == VK_CONTROL) {
        ctrlDown = ((uint32_t)lParam & 0x80000000U) == 0 ? 1 : 0;
        g_bCtrlKeyDown = ctrlDown;
    } else {
        ctrlDown = g_bCtrlKeyDown;
    }
    // block Alt+Tab / Alt+Esc (lParam bit29 = previous "down" -> Alt held) and
    // Ctrl+Esc; TESTED paths.
    if (wParam == VK_TAB || wParam == VK_ESCAPE) {
        if (((uint32_t)lParam & 0x20000000U) != 0) {
            return 1;
        }
        if (wParam == VK_ESCAPE && ctrlDown != 0) {
            return 1;
        }
    }
    return g_IAT_CallNextHookEx(g_hKeyboardHook, code, wParam, lParam);
}
RE_REPLACE_SIG(0x00428750, KeyboardHook_LowLevelProc, "d3dapp.cpp", "568b742408");

// 0x004287e0: __fastcall (ECX = hInstance, 0x004287e4 MOV ESI,ECX), RET 0. Body
// read IN FULL THIS session (NOT TESTABLE: live RegisterClassA/CreateWindowExA/
// ShowWindow). Single caller 0x00424c28 (WinMain region; :10887 macro, replaced
// below). WNDCLASSA on the stack at [ESP+8] (10 dwords zeroed 0x004287e7-92);
// GetStockObject arg 4 = BLACK_BRUSH pushed @0x004287f4 and popped by the
// stdcall CALL [0x006004e0] @0x0042880a. RegisterClassA's ATOM is tested as
// 16-bit (TEST AX @0x00428827). Class name 0x00545614 "StratBlackWin" and title
// buffer 0x00574bf8 (ADDR_EmptyStr) per the PUSHes @0x00428848/0x0042884d.
#ifdef STRAT_STANDALONE
// 0x00428950 (128-fix-9b): the wndproc registered for class "StratBlackWin"
// by BlackBackdropWindow_Create (PUSH 0x428950 @0x004287fe). Full asm read
// THIS session (0x00428950-0x0042896c): a 7-instruction forwarder - it reads
// the four WNDPROC args ([ESP+4..0x10]), pushes (hwnd, msg, wParam, lParam),
// CALL [0x0060077c] and RET 0x10. Import name read THIS session (Ghidra
// read_memory 0x00600e04: hint 0x0080 + "DefWindowProcA"), so EVERY message
// goes to the default handler; the black backdrop window never processes a
// message itself. DefWindowProcA is stdcall (pops its own 4), the RET 0x10
// pops the callback's incoming args -> standard WNDPROC.
static LRESULT CALLBACK BlackBackdropWindow_WndProcDef_00428950(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    return DefWindowProcA(hWnd, uMsg, wParam, lParam);
}
#endif

#undef BlackBackdropWindow_Create               // :10887 RE_FUNC macro -> now the real body
int __attribute__((fastcall)) BlackBackdropWindow_Create(HINSTANCE hInstance)
{
    WNDCLASSA wc;
    memset(&wc, 0, sizeof(wc));
    wc.style = CS_HREDRAW | CS_VREDRAW;           // 3 @0x004287f6
    wc.lpfnWndProc = CB_BLACKWNDPROC_00428950;   // @0x004287fe; the wndproc itself stays un-hooked (M091 row)
    wc.hInstance = hInstance;                     // @0x00428806
    wc.hbrBackground = (HBRUSH)g_IAT_GetStockObject(4); // BLACK_BRUSH; store @0x00428818
    wc.lpszClassName = g_szBlackWinClassName;     // 0x00545614 @0x00428810
    if (g_IAT_RegisterClassA(&wc) == 0) {         // 0x00428821-2a
        return 0;                                 // 0x0042882c
    }
    HWND hWnd = g_IAT_CreateWindowExA(0, g_szBlackWinClassName, ADDR_EmptyStr, WS_POPUP,
                                      0, 0, 0, 0, NULL, NULL, hInstance, NULL); // 0x00428834-54
    g_hBlackBackdropWnd = hWnd;                   // 0x0042885c: store BEFORE the NULL test
    if (hWnd == NULL) {
        return 0;                                 // 0x00428863-68
    }
    g_IAT_ShowWindow(hWnd, SW_HIDE);              // 0x00428869-6c CALL [0x006006e4]
    return 1;                                     // 0x00428872
}
RE_REPLACE_SIG(0x004287e0, BlackBackdropWindow_Create, "d3dapp.cpp", "83ec28568b");

// 0x00428880: __fastcall (ECX = hFocusWnd, EDX = bShow), RET 0, returns 1.
// Self-tested on the guard paths ONLY (g_hBlackBackdropWnd NULL / bShow 0): the
// test never calls SetWindowPos/SetFocus, so those IAT slots [0x006006b0]/
// [0x006006a8], the 0x800 size, the HWND_TOPMOST pair and the global re-read
// before the second call remain P091b claims, not asm-verified this session.
// (display_map/RE_NOTES:1091 once called this Win_ReclaimFocus - canonical name
// is the one this file's :10890 macro already used.)
#undef BlackBackdropWindow_ShowFullscreen       // :10890 RE_FUNC macro -> now the real body
int __attribute__((fastcall)) BlackBackdropWindow_ShowFullscreen(HWND hFocusWnd, int bShow)
{
    HWND hWnd = g_hBlackBackdropWnd;              // sig "a1f04b5700" = MOV EAX,[0x00574bf0]
    if (hWnd != NULL && bShow != 0) {
        g_IAT_SetWindowPos(hWnd, HWND_TOPMOST, 0, 0, 0x800, 0x800, SWP_NOACTIVATE);
        g_IAT_SetWindowPos(g_hBlackBackdropWnd, HWND_TOPMOST, 0, 0, 0x800, 0x800, SWP_SHOWWINDOW); // global re-read (per P091b @0x004288ac)
        g_IAT_SetFocus(hFocusWnd);
    }
    return 1;
}
RE_REPLACE_SIG(0x00428880, BlackBackdropWindow_ShowFullscreen, "d3dapp.cpp", "a1f04b5700");

// ===========================================================================
// I104 chunk 3 (P091c, LAST): backdrop Hide/Destroy + D3DApp reset/callback/
// driver-pick/mode-filter (0x004288e0..0x00428bfd)
// ===========================================================================

// ---- globals first named in this chunk (grep showed no other src/ definition
// of 0x005fc738 or 0x005fe24c; 0x005fe360 needs none - it is
// g_CurrentMode_5fe354.refresh, globals.h:1451) ----

typedef int32_t (__attribute__((fastcall)) *D3DAppDestroyCallbackFn)(void *ctx);
typedef int32_t (__stdcall *D3DAppInitCallbackFn)(void *pGuid, void *ctx);
// The same callback seen with its register inputs: 0x004252d0 hands the ECX/EDX it was
// entered with to 0x00425360 (CreateD3DViewport, fastcall width/height); stack args
// (pGuid, ctx) are popped by the callee (RET 8), which is exactly GCC fastcall.
typedef int32_t (__attribute__((fastcall)) *D3DAppInitCallbackRegFn)(int32_t ecx, int32_t edx,
                                                                    void *pGuid, void *ctx);

// 0x004288e0: __fastcall(ECX = hFocusWnd), RET 0, returns 1. NOT TESTABLE (Win32
// HWND calls) -> checked against the FULL asm this session (0x004288e0-0x00428927):
// if g_hBlackBackdropWnd != NULL: SetWindowPos (IAT [0x006006b0]) with
// HWND_BOTTOM(1)/0,0,0,0/uFlags 0x10=SWP_NOACTIVATE (0x004288ed-f0), then the
// GLOBAL IS RE-READ (MOV EAX,[0x00574bf0] @0x00428902) and called again with
// uFlags 0x80=SWP_HIDEWINDOW (0x00428907-17), then SetFocus(EDI=hFocusWnd) via
// IAT [0x006006a8] (0x00428919-1a). P091c "HWND_BOTTOM" args confirmed.
#undef BlackBackdropWindow_Hide                 // :10892-93 RE_FUNC macro -> now the real body
                                                  // (:11065/:11068 call sites keep the macro, the
                                                  // hook patches 0x004288e0 either way)
int32_t __attribute__((fastcall)) BlackBackdropWindow_Hide(HWND hFocusWnd)
{
    if (g_hBlackBackdropWnd != NULL) {          // 0x004288e0-ea MOV/TEST/JZ
        g_IAT_SetWindowPos(g_hBlackBackdropWnd, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOACTIVATE);   // 0x004288ed-f0
        g_IAT_SetWindowPos(g_hBlackBackdropWnd, HWND_BOTTOM, 0, 0, 0, 0, SWP_HIDEWINDOW);   // 0x00428902-17
        g_IAT_SetFocus(hFocusWnd);              // 0x00428919-1a
    }
    return 1;                                   // 0x00428921 MOV EAX,1
}
RE_REPLACE_SIG(0x004288e0, BlackBackdropWindow_Hide, "d3dapp.cpp", "a1f04b5700");

// 0x00428930: __cdecl(void), RET 0, returns 1. NOT TESTABLE (Win32) -> checked
// against the FULL asm this session (0x00428930-0x0042894f): DestroyWindow (IAT
// [0x006006cc], the g_imp_DestroyWindow pattern of :12104) then MOV
// [0x00574bf0],0 (0x00428940) clears the handle.
#undef BlackBackdropWindow_Destroy  // M132b: thunk macro ends; rebuilt body (RE_REPLACE_SIG :14394) follows
int32_t __cdecl BlackBackdropWindow_Destroy(void)
{
    if (g_hBlackBackdropWnd != NULL) {          // 0x00428935-37 TEST/JZ
        g_imp_DestroyWindow(g_hBlackBackdropWnd);      // 0x00428939-3a
        g_hBlackBackdropWnd = NULL;             // 0x00428940
    }
    return 1;                                   // 0x0042894a
}
RE_REPLACE_SIG(0x00428930, BlackBackdropWindow_Destroy, "d3dapp.cpp", "a1f04b5700");

// 0x00428970: __cdecl(void), RET 0. Three REP STOSD blocks (P091c: 0x100, 0x100
// and 0x40 dwords at 0x5fcb80/0x5fc760/0x5fd160 = 0x00428971-97) then scalar
// clears 0x00428999-cf. Every target is an ALREADY-NAMED repo global (merge:
// P091c's g_D3DAppUnk_* rejected): g_SystemPalette_5fcb80 + g_SavedSystemPalette
// (0x5fc760, :7512) + g_D3DAppErrorBuf (0x5fd160), then g_DDClipper (0x5fc740,
// :7615!), g_pDDPalette_574984, g_IsPalettizedMode, g_PaletteAttached,
// g_InModeSwitch, g_DDResult and the four callback globals of :9109-9112.
// Self-tested (0x00428970).
#undef D3DApp_ResetGlobals                    // :9149 RE_FUNC macro -> now the real body
                                              // (the call in D3DApp_Init stays on the macro:
                                              // the hook patches 0x00428970 either way)
void __cdecl D3DApp_ResetGlobals(void)
{
    memset(g_SystemPalette_5fcb80, 0, 0x400);   // 0x00428971-7d
    memset(g_SavedSystemPalette, 0, 0x400);     // 0x0042897f-89
    memset(g_D3DAppErrorBuf, 0, 0x100);         // 0x0042898b-97
    g_DDClipper = NULL;                         // 0x005fc740 (clipper ptr!)
    g_pDDPalette_574984 = NULL;                 // 0x00574984 (palette ptr!)
    g_IsPalettizedMode = 0;                     // 0x005fd268
    g_PaletteAttached = 0;                      // 0x005fd270
    g_InModeSwitch = 0;                         // 0x005fcb60
    g_DDResult = 0;                             // 0x005fd26c
    g_D3DAppDestroyCallback = NULL;             // 0x005fd260
    g_D3DAppDestroyContext = NULL;              // 0x005fd264
    g_D3DAppInitCallback = NULL;                // 0x005fc730
    g_D3DAppInitContext = NULL;                 // 0x005fd460
}
RE_REPLACE_SIG(0x00428970, D3DApp_ResetGlobals, "d3dapp.cpp", "57b9000100");

// 0x004289e0: __cdecl(void), RET 0. Self-tested (0x004289e0): g_D3DAppDestroy
// Callback (0x005fd260) is called with ctx (0x005fd264) in ECX (__fastcall)
// only when non-NULL AND g_D3DAppCallbackDepth (0x005fc738) != 0; the depth is
// decremented before the call (P091c 0x004289f3-a0). Guard paths return 1.
int32_t __cdecl D3DApp_InvokeDestroyCallback(void)
{
    D3DAppDestroyCallbackFn pfn = (D3DAppDestroyCallbackFn)g_D3DAppDestroyCallback;
    if (pfn != NULL && g_D3DAppCallbackDepth != 0) {
        g_D3DAppCallbackDepth = g_D3DAppCallbackDepth - 1;
        return pfn(g_D3DAppDestroyContext);
    }
    return 1;                                   // 0x00428a02-07
}
RE_REPLACE_SIG(0x004289e0, D3DApp_InvokeDestroyCallback, "d3dapp.cpp", "a160d25f00");

// 0x00428a10: __fastcall(ECX width, EDX height), RET 0. It never reads ECX/EDX, but it
// does not touch them either (only EAX/ESI), so the caller's 0x00422492-94 MOV EDX,EDI /
// MOV ECX,ESI reach the init callback: 0x004252d0 calls 0x00425360 with them, i.e. they
// are the viewport size. (I104 declared it cdecl(void): SetViewport2 got garbage
// width/height -> hidden "SetViewport failed" box, black main menu.) The INIT callback is __stdcall, confirmed
// in the asm THIS session (0x00428a10-0x00428a3c): PUSH ctx[0x005fd460];
// PUSH 0x005fd494; CALL EAX @0x00428a33 then POP ESI/RET @0x00428a35-36 with
// NO caller ADD ESP,8 -> the callee pops 8 (RET 8). Depth INC through ESI
// (0x00428a1a-21) happens before the call; NULL -> return 1 (0x00428a37).
// Self-tested (0x00428a10).
int32_t __attribute__((fastcall)) D3DApp_InvokeInitCallback(int32_t width, int32_t height)
{
    D3DAppInitCallbackRegFn pfn = (D3DAppInitCallbackRegFn)g_D3DAppInitCallback;
    if (pfn != NULL) {
        g_D3DAppCallbackDepth = g_D3DAppCallbackDepth + 1;   // 0x00428a1a-21
        return pfn(width, height, ((void *)(uintptr_t)&g_pD3DRenderer_5fd494),
                   g_D3DAppInitContext);                    // 0x00428a2d-33, ECX/EDX as entered
    }
    return 1;
}
RE_REPLACE_SIG(0x00428a10, D3DApp_InvokeInitCallback, "d3dapp.cpp", "a130c75f00");

// 0x00428a40: __fastcall(ECX = pOutDriverIdx, EDX = depthMask), RET 0. Picks the
// first driver whose depth mask matches, then improves it over all drivers:
// depth-mask match required; g_D3DAppForceHW (0x005fe398 - repo name, P091c's
// "g_bTexturesDisabled" rejected) makes entry+0x14C nonzero beat zero; a
// nonzero bIsHardware beats zero; on an equal-hardware tie the byte at
// entry+0x68 (= Desc.dcmColorModel, :9562) is tested for bit 1 (default) or
// bit 2 (when g_bWindowedMode_574b44 != 0 - P091c's "g_PreferredDriverFlag"
// rejected, globals.h:692). No match anywhere -> *pOut = -100. Always returns
// 1. Self-tested (0x00428a40); P091c absolute constants 0x5fd5a4/5e4/5f4/510
// mapped onto the repo D3DAppDriverInfo (base 0x005fd4a8 stride 0x150):
// +0xFC Desc.dwDeviceRenderBitDepth, +0x13C bIsHardware, +0x14C bIsRGB (NOT
// bDoesTextures +0x140 - P091c reads 0x5fd5f4), +0x68 Desc.dcmColorModel.
int32_t __attribute__((fastcall)) D3DApp_PickDriver(int32_t *pOutDriverIdx, uint32_t depthMask)
{
    int32_t numDrivers = g_NumDrivers_5fd49c;          // 0x005fd49c (:9605)
    int32_t bestIdx = 0;

    // 0x00428a5f-71: find first driver supporting depthMask
    if (numDrivers > 0) {
        do {
            if ((g_D3DAppDrivers[bestIdx].Desc.dwDeviceRenderBitDepth & depthMask) != 0) {
                break;
            }
            bestIdx++;
        } while (bestIdx < numDrivers);
    }
    if (bestIdx >= numDrivers) {                // 0x00428a73-89
        *pOutDriverIdx = -100;
        return 1;
    }

    // 0x00428a8a-b2d: compare every driver against the current best
    if (numDrivers > 0) {
        for (int32_t i = 0; i < numDrivers; i++) {
            if ((g_D3DAppDrivers[i].Desc.dwDeviceRenderBitDepth & depthMask) == 0) {
                continue;                       // 0x00428aab-b1
            }
            if (g_D3DAppForceHW != 0 &&
                g_D3DAppDrivers[i].bIsRGB != 0 &&
                g_D3DAppDrivers[bestIdx].bIsRGB == 0) {   // 0x00428ab3-cf
                bestIdx = i;
                continue;
            }
            int32_t curHw = g_D3DAppDrivers[i].bIsHardware;
            int32_t bestHw = g_D3DAppDrivers[bestIdx].bIsHardware;
            if (curHw != 0 && bestHw == 0) {    // 0x00428ad1-e2
                bestIdx = i;
                continue;
            }
            if (curHw == bestHw) {              // 0x00428ae4-1c tie-break
                uint32_t curFlags = g_D3DAppDrivers[i].Desc.dcmColorModel;
                uint32_t bestFlags = g_D3DAppDrivers[bestIdx].Desc.dcmColorModel;
                if (g_bWindowedMode_574b44 == 0) {
                    if ((curFlags & 1u) != 0 && (bestFlags & 1u) == 0) bestIdx = i;
                } else {
                    if ((curFlags & 2u) != 0 && (bestFlags & 2u) == 0) bestIdx = i;
                }
            }
        }
    }

    // 0x00428b31-56
    if (bestIdx >= numDrivers) {
        *pOutDriverIdx = -100;
    } else {
        *pOutDriverIdx = bestIdx;
    }
    return 1;
}
RE_REPLACE_SIG(0x00428a40, D3DApp_PickDriver, "d3dapp.cpp", "83ec085355");

// 0x00428b60: __fastcall(ECX = driverIdx), RET 0, returns 1. For every mode of
// g_D3DAppModeTable: entry+0xc (= DisplayMode.refresh, the repo field) = 0, then
// 1 if the driver's Desc.dwDeviceRenderBitDepth (0x5fd5a4) covers the mode's
// DDBD flag from the ALREADY REBUILT D3DApp_BPPToDBD (0x00421b00 :8460) AND
// (driver is not hardware (0x5fd5e4 = bIsHardware) or total VRAM 0 or
// VRAM >= width*bpp*height*3/8); VRAM total is the ALSO-REBUILT
// D3DApp_TotalVideoMemory (0x00421b90 :8480) - no FUN_ macros needed.
// g_NumDisplayModes = 0x005fe24c re-read per iteration (g_ModeTable_5fe24c).
// Finally the CURRENT mode's flag is copied to 0x005fe360 =
// g_CurrentMode_5fe354.refresh. Self-tested (0x00428b60).
int32_t __attribute__((fastcall)) D3DApp_FilterDisplayModes(int32_t driverIdx)
{
    uint32_t driverDepths = g_D3DAppDrivers[driverIdx].Desc.dwDeviceRenderBitDepth; // 0x00428b60-80
    uint32_t totalVram = (uint32_t)D3DApp_TotalVideoMemory();

    for (int32_t i = 0; i < *(int32_t *)&g_ModeTable_5fe24c; i++) {        // 0x00428b82-bdf
        DisplayMode *mode = &g_D3DAppModeTable[i];
        mode->refresh = 0;                                  // 0x00428b93-97
        uint32_t modeDbd = (uint32_t)D3DApp_BPPToDBD(mode->bpp);  // 0x00428b99-a1
        if ((driverDepths & modeDbd) != 0) {                // 0x00428ba3-a7
            if (g_D3DAppDrivers[driverIdx].bIsHardware == 0 || totalVram == 0) {
                mode->refresh = 1;                          // 0x00428bb4-b9
            } else {
                uint32_t reqVram = (uint32_t)(mode->width * mode->bpp * mode->height * 3) >> 3;
                if (totalVram >= reqVram) {
                    mode->refresh = 1;                      // 0x00428bcf-d2
                }
            }
        }
    }

    // 0x00428be0-bfd: copy the current mode's flag
    g_CurrentMode_5fe354.refresh = g_D3DAppModeTable[g_D3DAppCurModeIndex].refresh;
    return 1;
}
RE_REPLACE_SIG(0x00428b60, D3DApp_FilterDisplayModes, "d3dapp.cpp", "518bc153c1");

// ============================================================================
// I105 chunk 1 (M092_reply, P092a + P092b): 0x00428c00..0x00429470
// P092a/P092b NEW TYPE/#define blocks REJECTED in favour of repo names:
// DisplayMode (strat.h, +0xc = refresh, NOT the prep's "ThisDriverCanDo"),
// ModeList16 g_D3DAppModeTable (0x005fe254), g_ModeTable_5fe24c (0x005fe24c),
// RectList30/ErrBuf256 + g_D3DAppFront/BackDirty* (:8769-8791), g_D3DAppClientOrigin
// (POINT 0x005fe380), D3DAppDriverInfo g_D3DAppDrivers (+0xFC = 0x005fd5a4).
// Prep name D3DApp_SetErrorString REJECTED: 0x00429470 is the established repo
// name Strat_ReportError (strat.h:28, ddraw_display.cpp:103/146). The prep
// paired front rects with 0x005fcf80 - the asm-verified repo pairs are the
// OTHER way round (back 0x005fd274/0x005fcf80, front 0x005fc73c/0x005fd280,
// :8810/:9399); repo pairs used. New names: g_5fe378/Height
// (0x005fe378/0x005fe37c; globals.h only had placeholders g_5fe378/7c).
// Earlier call sites keep the RE_FUNC macros; #undef just before the bodies.
// ============================================================================

#undef Strat_ReportError            // :7499 / strat.h:28 -> real body below
#undef D3DApp_InitDirtyRects        // :8802 (call sites 8887, 9315 keep it)
#undef D3DApp_CopyRectList          // :8803 (call sites 8827..11503 keep it)
#undef D3DApp_VerifyDriverAndMode   // :9160 (call site 9271 keeps it)
#undef D3DApp_UpdateWindowDimensions // :9162 (call site 9274 keeps it)
#undef D3DApp_MergeRectLists        // :9362 (call sites 9474, 11475 keep it)

// 0x00429470: __cdecl(LPCSTR fmt, ...), RET 0. SUB ESP,0x100; byte [ESP]=0;
// wvsprintfA(buf, fmt, args) (IAT [0x0060072c]); lstrcatA(buf, 0x00545460 =
// "\r\n", read_memory THIS session); inline byte copy into g_D3DAppErrorBuf
// (0x005fd160). Self-tested (0x00429470).
void __cdecl Strat_ReportError(const char *fmt, ...)
{
    char buf[256];
    buf[0] = '\0';
    va_list args;
    va_start(args, fmt);
    wvsprintfA(buf, fmt, args);                        // 0x0042947f-0x00429492
    lstrcatA(buf, kStr_545460); // 0x00429498-0x004294a2
    strcpy(g_D3DAppErrorBuf, buf);                     // 0x004294a8-0x004294cb
}
RE_REPLACE_SIG(0x00429470, Strat_ReportError, "d3dapp.cpp", "81ec000100");

// 0x00428c00: __fastcall(int *pOutMode ECX, uint32_t dbdMask EDX, stack
// width/height/bpp), RET 0xc. Scan 1 (0x00428c00-c37): first g_D3DAppModeTable
// entry whose DDBD bit is in dbdMask. Scan 2 (0x00428c39-ca1): from there
// remember a 640x480x16 fallback; stop on an exact width/height/bpp match.
// None (0x00428ca3-cd6): *pOutMode = -100. Always returns 1.
// Self-tested (0x00428c00).
int __attribute__((fastcall)) D3DApp_PickDisplayMode(int *pOutMode, uint32_t dbdMask,
                                                     int width, int height, int bpp)
{
    int i = 0;
    if (*(int32_t *)&g_ModeTable_5fe24c > 0) {
        do {
            if ((dbdMask & (uint32_t)D3DApp_BPPToDBD(g_D3DAppModeTable[i].bpp)) != 0) break;
            i++;
        } while (i < *(int32_t *)&g_ModeTable_5fe24c);
    }
    int best = i;
    if (i < *(int32_t *)&g_ModeTable_5fe24c) {
        do {
            if ((dbdMask & (uint32_t)D3DApp_BPPToDBD(g_D3DAppModeTable[i].bpp)) != 0) {
                if (g_D3DAppModeTable[i].width == 640 && g_D3DAppModeTable[i].height == 480 &&
                    g_D3DAppModeTable[i].bpp == 16) {
                    best = i;
                }
                if (g_D3DAppModeTable[i].width == width && g_D3DAppModeTable[i].height == height &&
                    g_D3DAppModeTable[i].bpp == bpp) {
                    best = i;
                    break;
                }
            }
            i++;
        } while (i < *(int32_t *)&g_ModeTable_5fe24c);
    }
    if (best < *(int32_t *)&g_ModeTable_5fe24c) {
        *pOutMode = best;
    } else {
        *pOutMode = -100;
    }
    return 1;
}
RE_REPLACE_SIG(0x00428c00, D3DApp_PickDisplayMode, "d3dapp.cpp", "83ec08a14c");

// 0x00428ce0: __fastcall(int *pDriverIdx ECX, int *pModeIdx EDX, stack
// width/height/bpp), RET 0xc. Sentinels: -25 = "you decide", -24 = window.
// mode -24 needs the primary-DDraw path ([0x005fe228] g_IsPrimaryDDraw_5fe228, the
// prep's "g_D3DAppCanWindow"); driver -25 resolves via D3DApp_PickDriver (the
// depth mask = desktop DDBD, ALL mode DDBD bits OR-ed, or the mode's bit).
// Then (0x00428e40-fb4) verify mode vs g_D3DAppDrivers[driver].Desc.
// dwDeviceRenderBitDepth (+0xFC): -25 -> desktop depth else PickDisplayMode,
// -24/explicit mode mismatch -> recurse with mode = -25. Every "no driver"
// path reports a 0x00546xxx string via Strat_ReportError (read_memory THIS
// session: driver/mode incompatibility texts, no % specifiers). Returns 0 on
// those errors, else 1 with *pDriverIdx/*pModeIdx stored (-100 possible).
// Self-tested (0x00428ce0).
int __attribute__((fastcall)) D3DApp_VerifyDriverAndMode(int *pDriverIdx, int *pModeIdx,
                                                         int width, int height, int bpp)
{
    int driver = *pDriverIdx;
    int mode = *pModeIdx;

    if (mode == -24 && g_IsPrimaryDDraw_5fe228 == 0) {       // 0x00428ce0-0x00428d21
        Strat_ReportError(kStr_546250); // "Cannot render to a window..."
        return 0;
    }

    if (driver == -25) {                              // 0x00428d24-0x00428e3f
        if (mode == -24) {                            // 0x00428d2d-0x00428d73
            if (!D3DApp_PickDriver(&driver, (uint32_t)D3DApp_BPPToDBD((int)g_DesktopBPP_5fe370)))
                return 0;
            if (driver != -100) {
                *pDriverIdx = driver;
                *pModeIdx = mode;
                return 1;
            }
            Strat_ReportError(kStr_5461f8); // "...current display depth."
            return 0;
        } else if (mode == -25) {                     // 0x00428d76-0x00428dec
            uint32_t dbdMask = 0;
            if (g_IsPrimaryDDraw_5fe228 != 0)
                dbdMask = (uint32_t)D3DApp_BPPToDBD((int)g_DesktopBPP_5fe370);
            for (int i = 0; i < *(int32_t *)&g_ModeTable_5fe24c; i++)
                dbdMask |= (uint32_t)D3DApp_BPPToDBD(g_D3DAppModeTable[i].bpp);
            if (!D3DApp_PickDriver(&driver, dbdMask))
                return 0;
            if (driver == -100) {
                Strat_ReportError(kStr_546180);
                return 0;
            }
        } else {                                      // 0x00428def-0x00428e33
            if (!D3DApp_PickDriver(&driver, (uint32_t)D3DApp_BPPToDBD(g_D3DAppModeTable[mode].bpp)))
                return 0;
            if (driver != -100) {
                *pDriverIdx = driver;
                *pModeIdx = mode;
                return 1;
            }
            Strat_ReportError(kStr_546124);
            return 0;
        }
    }

    uint32_t drvDepths = g_D3DAppDrivers[driver].Desc.dwDeviceRenderBitDepth;
    if (mode == -25) {                                // 0x00428e4d-0x00428ed8
        if (g_IsPrimaryDDraw_5fe228 != 0 &&
            (drvDepths & (uint32_t)D3DApp_BPPToDBD((int)g_DesktopBPP_5fe370)) != 0) {
            *pDriverIdx = driver;
            *pModeIdx = -24;
            return 1;
        }
        if (!D3DApp_PickDisplayMode(&mode, drvDepths, width, height, bpp))
            return 0;
        if (mode == -100) {
            Strat_ReportError(kStr_5460b0); // "The selected D3D device driver..."
            return 0;
        }
        *pDriverIdx = driver;
        *pModeIdx = mode;
        return 1;
    } else if (mode == -24) {                         // 0x00428edb-0x00428f37
        if ((drvDepths & (uint32_t)D3DApp_BPPToDBD((int)g_DesktopBPP_5fe370)) == 0) {
            mode = -25;
            if (!D3DApp_VerifyDriverAndMode(&driver, &mode, width, height, bpp))
                return 0;
            if (driver == -100)
                return 0;
        }
    } else {                                          // 0x00428f39-0x00428f98
        if ((drvDepths & (uint32_t)D3DApp_BPPToDBD(g_D3DAppModeTable[mode].bpp)) == 0) {
            mode = -25;
            if (!D3DApp_VerifyDriverAndMode(&driver, &mode, width, height, bpp))
                return 0;
            if (driver == -100)
                return 0;
        }
    }

    *pDriverIdx = driver;                             // 0x00428f9f-0x00428fb4
    *pModeIdx = mode;
    return 1;
}
RE_REPLACE_SIG(0x00428ce0, D3DApp_VerifyDriverAndMode, "d3dapp.cpp", "83ec0c5355");

// 0x00428fc0: __cdecl(void), RET 0. Both dirty lists = 1 full-client rect
// (0x00428fc0-0x00429007; sig 8b0d78e35f = MOV CX,[0x005fe378] first).
// Repo pairs (asm-verified :8810): BACK count 0x005fd274 + rects 0x005fcf80,
// FRONT count 0x005fc73c + rects 0x005fd280 (P092a had the two RECT arrays
// swapped; immaterial here but the repo names are used). Self-tested (0x00428fc0).
void __cdecl D3DApp_InitDirtyRects(void)
{
    g_D3DAppFrontDirtyCount_5fc73c = 1;
    g_D3DAppBackDirtyCount_5fd274 = 1;
    SetRect(&g_D3DAppBackDirtyRects[0], 0, 0, g_5fe378, g_5fe37c);
    SetRect(&g_D3DAppFrontDirtyRects[0], 0, 0, g_5fe378, g_5fe37c);
}
RE_REPLACE_SIG(0x00428fc0, D3DApp_InitDirtyRects, "d3dapp.cpp", "8b0d78e35f");

// 0x00429010: __fastcall(int *pDstCount ECX, RECT *dst EDX, stack srcCount +
// srcRects), RET 8. REP MOVSD copy of srcCount 16-byte RECTs (0x0042901d-4d),
// then *pDstCount = srcCount (0x0042904f). count <= 0: no copy, still stored.
// Self-tested (0x00429010).
void __attribute__((fastcall)) D3DApp_CopyRectList(int *pDstCount, RECT *dstRects,
                                                   int srcCount, const RECT *srcRects)
{
    if (srcCount > 0) {
        for (int i = 0; i < srcCount; i++)
            dstRects[i] = srcRects[i];
    }
    *pDstCount = srcCount;
}
RE_REPLACE_SIG(0x00429010, D3DApp_CopyRectList, "d3dapp.cpp", "51578b7c24");

// 0x00429060: __fastcall(int *pOutCount ECX, RECT *outRects EDX, stack
// count1/rects1/count2/rects2), RET 0x10. NOT TESTABLE (CRT_malloc/Mem_Free
// 0x005230f0/0x00523220) -> ASM-CHECKED against the full body 0x00429060-
// 0x004293ef THIS session. Allocates 60 RECTs (0x3c0) + 60 ints (0xf0),
// copies both input lists with validity flags, transitively unions
// overlapping rects (restart scan at 0 on every merge), >30 survivors
// collapse to one bounding rect, else the active list is copied out.
void __attribute__((fastcall)) D3DApp_MergeRectLists(int *pOutCount, RECT *outRects,
                                                     int count1, const RECT *rects1,
                                                     int count2, const RECT *rects2)
{
    // 0x0042906d-0x004290b1: two zeroed 60-entry scratch arrays
    RECT *rects = (RECT *)CRT_malloc(0x3c0);
    memset(rects, 0, 0x3c0);
    int *active = (int *)CRT_malloc(0xf0);
    memset(active, 0, 0xf0);

    // 0x004290b3-0x0042912f: list 1; invalid (zero or inverted) -> active 0
    if (count1 > 0) {
        for (int i = 0; i < count1; i++) {
            rects[i] = rects1[i];
            if ((rects[i].left == 0 && rects[i].right == 0) ||
                (rects[i].top == 0 && rects[i].bottom == 0) ||
                rects[i].left > rects[i].right ||
                rects[i].top > rects[i].bottom) {
                active[i] = 0;
            } else {
                active[i] = 1;
            }
        }
    }

    // 0x0042912f-0x004291a8: list 2 appended; only inversion checked here
    if (count2 > 0) {
        for (int i = 0; i < count2; i++) {
            int idx = count1 + i;
            rects[idx] = rects2[i];
            if (rects[idx].left > rects[idx].right || rects[idx].top > rects[idx].bottom)
                active[idx] = 0;
            else
                active[idx] = 1;
        }
    }

    // 0x004291a8-0x004292b8: iteratively merge overlapping active rects
    int total = count1 + count2;
    for (int i = 0; i < total - 1; i++) {
        if (active[i] != 0) {
            int j = i + 1;
            int merged;
            do {
                merged = 0;
                for (; j < total; j++) {
                    if (j != i && active[j] != 0) {
                        int overlapX = (rects[i].left < rects[j].left)
                                           ? (rects[i].right >= rects[j].left)
                                           : (rects[j].right >= rects[i].left);
                        if (overlapX) {
                            int overlapY = (rects[i].top < rects[j].top)
                                               ? (rects[i].bottom >= rects[j].top)
                                               : (rects[j].bottom >= rects[i].top);
                            if (overlapY) {
                                // 0x00429240-0x0042929a: union j into i, kill j, restart at 0
                                if (rects[j].left < rects[i].left)   rects[i].left = rects[j].left;
                                if (rects[j].top < rects[i].top)     rects[i].top = rects[j].top;
                                if (rects[j].right > rects[i].right) rects[i].right = rects[j].right;
                                if (rects[j].bottom > rects[i].bottom) rects[i].bottom = rects[j].bottom;
                                merged = 1;
                                active[j] = 0;
                                j = 0;
                                break;
                            }
                        }
                    }
                }
            } while (merged != 0);
        }
    }

    // 0x004292b8-0x004292d2: count survivors
    int activeCount = 0;
    for (int i = 0; i < total; i++)
        if (active[i] != 0)
            activeCount++;

    // 0x004292d2-0x004293ce: >30 survivors -> single bounding rect; else copy out
    if (activeCount > 30) {
        int first = 0;
        while (first < total && active[first] == 0)
            first++;
        if (first < total) {
            *pOutCount = 1;
            outRects[0] = rects[first];
            for (int i = first; i < total; i++) {
                if (active[i] != 0) {
                    if (rects[i].left < outRects[0].left)     outRects[0].left = rects[i].left;
                    if (rects[i].top < outRects[0].top)      outRects[0].top = rects[i].top;
                    if (rects[i].right > outRects[0].right)  outRects[0].right = rects[i].right;
                    if (rects[i].bottom > outRects[0].bottom) outRects[0].bottom = rects[i].bottom;
                }
            }
        } else {
            *pOutCount = 0;
        }
    } else {
        int outIdx = 0;
        for (int i = 0; i < total; i++) {
            if (active[i] != 0) {
                outRects[outIdx] = rects[i];
                outIdx++;
            }
        }
        *pOutCount = outIdx;
    }

    // 0x004293ce-0x004293ef: free scratch
    Mem_Free(rects);
    Mem_Free(active);
}
RE_REPLACE_SIG(0x00429060, D3DApp_MergeRectLists, "d3dapp.cpp", "83ec105355");

// 0x00429400: __fastcall(HWND hWnd ECX), RET 0. NOT TESTABLE (Win32
// ClientToScreen/GetClientRect on a real HWND) -> ASM-CHECKED against
// 0x00429400-0x0042946b THIS session. Windowed ([0x005fe364] g_unk_5fe364
// == 0, the fullscreen flag :11394): origin zeroed y-then-x (0x00429403-0a),
// ClientToScreen (IAT [0x00600738]) + GetClientRect -> g_5fe378/
// Height. Fullscreen: the current mode's width/height.
void __attribute__((fastcall)) D3DApp_UpdateWindowDimensions(HWND hWnd)
{
    g_D3DAppClientOrigin.y = 0;                     // 0x00429403-0x0042940a
    g_D3DAppClientOrigin.x = 0;
    if (g_unk_5fe364 == 0) {
        ClientToScreen(hWnd, &g_D3DAppClientOrigin);
        RECT rc;
        GetClientRect(hWnd, &rc);
        g_5fe378 = rc.right;             // 0x00429438-0x0042944a
        g_5fe37c = rc.bottom;
    } else {
        g_5fe378 = g_CurrentMode_5fe354.width;   // 0x0042944b-0x00429465
        g_5fe37c = g_CurrentMode_5fe354.height;
    }
}
RE_REPLACE_SIG(0x00429400, D3DApp_UpdateWindowDimensions, "d3dapp.cpp", "83ec1033c0");

// ============================================================================
// I105 chunk 2 (M092_reply P092c + P092d + P092e): CFortress_* 0x00429680..0x0042a7b0
// All prep NEW TYPE blocks REJECTED in favour of component.h (CComponentDef =
// the prep's SUnitDef: +0x10/14/18 cost10/14/18, +0x28 maxHealth28 = "stat28",
// +0x3e subType3e = category flags, +0x48 voiceCue48 = prep "unit type",
// +0xe0 rangeScale_e0, +0xf0 energyFactorF0; NEW component.h fields
// footprintIdx34/cap100/cap110/fStat1fc, CFortressComponent::outputRate5d8,
// CFortress 0x49c..0x52c stats block).
// coreComponent@0xbc = prep "citadel"; ownerFortress@0x3f4; def@0x54c;
// minRange5b4 = prep "stat5B4"; componentCount/components3d90; hexGrid@0x2d88
// and hexFlags@0x5784 are X-MAJOR ((x+dx)*0x20 + (y+dy)) - confirmed THIS
// session by the 0x00437950 decompile; queue530 IS the repair-blueprint array
// (entry 0x58 B: +0x00 def, +0x08 facing, +0x0c hexX, +0x10 hexY CONFIRMED
// THIS session - the 0x004361c0 decompile copies entry+0x00/08/0c/10 into
// fort+0x160(buildDef160)/0x15c/0x154/0x158; +0x14 timestamp per P092e);
// i514 auto-repair; field51c + NEW dmgFortCount520 damaged-tile counts;
// byte524 scan row / byte518 selected index / byte13c / byte150 are accessed
// as DWORDS via casts (the header's byte typing comes from the save
// serializer only - byte494 precedent component.h:532); queueCount528; NEW
// lastTileDamage52c; mass floats via (float*)&field1c28 (world.cpp:21229
// precedent); f1d68/f1d6c/floatstone = the three stocks, FCOMP order
// 1d68/1d70/1d6c vs def cost10/14/18 per the V092 review row (0x00429f10
// body read: "stocks [ECX+0x1d68/1d70/1d6c] FCOMP [EDX+0x10/14/18]").
// Callees Explore_LoadUnitData 0x004a7040 and Explore_BuildSpiralHexDistance-
// Table 0x004a74a0 are ALREADY REBUILT in explore.cpp (prep names
// Explore_LoadUnitDataFile / Explore_InitUnitTypeTables REJECTED;
// RE_NOTES:8640/8679 canonical). Footprint_InitLookupTables /
// CFortress_ValidateHexAction / CFortress_QueueHexBuildAction /
// CFortress_EvaluateUnitPlacementFootprintPreview /
// CFortressComponent_GetEffectiveMaxRange (long double RET 0, world.cpp:3660)
// keep the repo canonical names; own per-TU RE_FUNC macros here.
// NEW names THIS session: CFortress_HasAnyComponentNeighborHex 0x00437950
// (thiscall coord*, RET 4 - tail C2 04 00 read via Ghidra THIS session;
// tests 6 neighbours for hexFlags&0x10000 && hexGrid!=0, decompile read
// THIS session), CFortress_QueueUnitRebuildFromBlueprint 0x004361c0
// (thiscall(fort, idx), RET 4 - tail C2 04 00 THIS session),
// CFortress_CanAffordResourceCost 0x0043aec0 thiscall 3 pushed floats
// RET 0xc (tail C2 0C 00 THIS session; same macro as world.cpp:6409).
// Tables: g_FootprintOffsetTable/g_FootprintHexData = world.cpp:3227/3228
// names; NEW: g_afCategoryWeights 0x005462b0, g_acFootprintRotX/Y
// 0x00575b67/0x00575567, g_fNormalTileBuildTime/g_fFortifiedTileBuildTime.
// Clock triple + camera slot use the globals.h names (re-defined here in the
// identical form for this TU). g_pfnTimeGetTime_6007b0 (:4466) reused.
// ============================================================================


#define CFortressComponent_GetEffectiveMaxRange \
    RE_FUNC(long double (__attribute__((thiscall)) *)(CFortressComponent *), 0x004443d0)
#define CFortress_HasAnyComponentNeighborHex \
    RE_FUNC(int (__attribute__((thiscall)) *)(CFortress *, const int *), 0x00437950)
#define CFortress_CanAffordResourceCost \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(CFortress *, float, float, float), 0x0043aec0)
#define CFortress_ValidateHexAction \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(CFortress *, int32_t *, int, int, int, int, int), 0x00434660) // RET 0x18
#define CFortress_QueueHexBuildAction \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *, int32_t *, int), 0x00436100) // RET 8
#define CFortress_QueueUnitRebuildFromBlueprint \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *, int), 0x004361c0) // RET 4
#define CFortress_EvaluateUnitPlacementFootprintPreview \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(CFortress *, int32_t *, int, const CComponentDef *, int, int), 0x0043d200) // RET 0x14
#define Footprint_InitLookupTables \
    RE_FUNC(void (__cdecl *)(void), 0x0043cdc0)
#define Explore_LoadUnitData \
    RE_FUNC(void (__cdecl *)(void), 0x004a7040)  // rebuilt body, explore.cpp:2301
#define Explore_BuildSpiralHexDistanceTable \
    RE_FUNC(void (__cdecl *)(void), 0x004a74a0)  // rebuilt body, explore.cpp:2532

// Repair-blueprint entry of CFortress::queue530 (stride 0x58; entry fields
// +0x00/08/0c/10 confirmed THIS session through the 0x004361c0 decompile).
struct CFortressRepairBlueprint {
    CComponentDef *def;        // +0x00 -> fort+0x160 buildDef160 in 0x004361c0
    uint32_t flags04;          // +0x04 bit 1 = has own neighbour, bit 2 = occupied; 0x00429bf0 clears+sets
    int32_t facing08;          // +0x08 -> fort+0x15c
    int32_t hexX0c;            // +0x0c -> fort+0x154
    int32_t hexY10;            // +0x10 -> fort+0x158
    uint32_t timestamp14;      // +0x14 compared +12000 vs game tick (0x00429f70)
    uint8_t unk18[0x3c];
    void *ghostObj54;          // +0x54 deleting-dtor'd with arg 1 by 0x0042a2f0
};
static_assert(sizeof(CFortressRepairBlueprint) == 0x58, "CFortressRepairBlueprint size");
#define BLUEPRINT_AT(fort, i) \
    ((CFortressRepairBlueprint *)((fort)->queue530 + (size_t)(i) * 0x58))

// 0x005283d0: MSVC CRT _ftol (ST(0) -> EAX, pops ST(0)); same helper the modelmgr
// callers use. Used for g_fNormalTileBuildTime / g_fFortifiedTileBuildTime.
static inline int32_t ftol_5283d0(float v)
{
    int32_t r;
    uintptr_t addr = (uintptr_t)(void *)&crt_ftol;  // M124i: crt_compat bridge (was 0x005283d0)
    __asm__ volatile(
        "flds %[v]\n\t"
        "call *%[addr]"
        : "=a"(r)
        : [v] "m"(v), [addr] "r"(addr)
        : "ecx", "edx", "cc", "memory");
    return r;
}

// FLD a; FCOMP b; FNSTSW - C0 (bit 0x100) = a < b OR unordered (memory rule
// x87-fcom-flags-cmp-style). Matches the 0x00429f10/0x00429e24 FCOMP pattern.
static inline uint16_t x87_fcomp_f32(float a, float b)
{
    uint16_t sw;
    __asm__ volatile(
        "flds %2\n\t"
        "fcomps %1\n\t"
        "fnstsw %0"
        : "=a"(sw)
        : "m"(b), "m"(a)
        : "cc");
    return sw;
}
// ---- I105 chunk 2 preamble END ----

void __attribute__((thiscall)) CFortress_UpdateMassAndSpeedMultipliers(CFortress *thisPtr);

// 0x00429680: __thiscall(CFortress *thisPtr), RET 0. Zeros the aggregate stats,
// sums component outputRate5d8 per category (def->subType3e >> 3) over the
// components whose ownerFortress == this, tracks weapon min/max (categories 1
// and 8 call 0x004443d0), sums the def caps/costs, then computes the ratios
// (divide, or multiply by the 1e30 fallback 0x0053bcd0 when the denominator is
// 0.0f OR NaN: FCOMP + TEST AH,0x40) and the effective accelerations; tail-calls
// CFortress_UpdateMassAndSpeedMultipliers. Self-tested (0x00429680).
void __attribute__((thiscall)) CFortress_RecalculateAggregateStats(CFortress *thisPtr)
{
    // 0x00429688..0x004296ec
    thisPtr->powerOut49c = 0.0f;
    thisPtr->mpRecharge4a0 = 0.0f;
    thisPtr->mpOut4a4 = 0.0f;
    thisPtr->thrust4a8 = 0.0f;
    thisPtr->turnThrust4ac = 0.0f;
    thisPtr->stat4b0 = 0.0f;
    thisPtr->weaponOut4b4 = 0.0f;
    thisPtr->capFloatstone4d4 = 0.0f;
    thisPtr->capPower4d8 = 0.0f;
    thisPtr->sum4dc = 0.0f;
    thisPtr->totalOre4e0 = 0.0f;
    thisPtr->totalEnergy4e4 = 0.0f;
    thisPtr->totalCrystal4e8 = 0.0f;
    thisPtr->sum4f8 = 0.0f;
    thisPtr->ownedCount508 = 0;
    thisPtr->minWeaponStat50c = 0.0f;
    thisPtr->maxWeaponPower510 = 0.0f;

    // 0x004296f2..0x00429705
    int count = thisPtr->componentCount;
    int hasWeapon = 0;

    for (int i = 0; i < count; ++i) {
        CFortressComponent *comp = thisPtr->components3d90[i];
        if (comp->ownerFortress == thisPtr) {
            // 0x0042972c..0x00429749
            thisPtr->ownedCount508++;
            switch ((int)(int8_t)comp->def->subType3e >> 3) {
            case 1: {
                // 0x00429756..0x004297fe
                thisPtr->weaponOut4b4 =
                    (float)((long double)comp->outputRate5d8 + (long double)thisPtr->weaponOut4b4);
                if (hasWeapon == 0) {
                    thisPtr->minWeaponStat50c = comp->minRange5b4;
                    long double maxRange = (long double)CFortressComponent_GetEffectiveMaxRange(comp);
                    hasWeapon = 1;
                    thisPtr->maxWeaponPower510 =
                        (float)(maxRange * (long double)comp->def->fStat1fc *
                                (long double)comp->def->rangeScale_e0);
                } else {
                    // 0x004297a1..0x004297ba: FCOMP + TEST AH,0x41 -> update when
                    // min > comp or unordered
                    if (thisPtr->minWeaponStat50c > comp->minRange5b4) {
                        thisPtr->minWeaponStat50c = comp->minRange5b4;
                    }
                    long double maxRange = (long double)CFortressComponent_GetEffectiveMaxRange(comp);
                    volatile float score =
                        (float)(maxRange * (long double)comp->def->fStat1fc *
                                (long double)comp->def->rangeScale_e0);
                    float curMax = thisPtr->maxWeaponPower510;
                    // 0x004297e5..0x004297f8: FCOMP + TEST AH,0x01 -> update when
                    // curMax < score or unordered
                    if (!(curMax >= score)) {
                        thisPtr->maxWeaponPower510 = score;
                    }
                }
                break;
            }
            case 2:
                thisPtr->mpOut4a4 =
                    (float)((long double)comp->outputRate5d8 + (long double)thisPtr->mpOut4a4);
                break;
            case 3:
                thisPtr->powerOut49c =
                    (float)((long double)comp->outputRate5d8 + (long double)thisPtr->powerOut49c);
                break;
            case 4:
                thisPtr->mpRecharge4a0 =
                    (float)((long double)comp->outputRate5d8 + (long double)thisPtr->mpRecharge4a0);
                break;
            case 5:
                thisPtr->stat4b0 =
                    (float)((long double)comp->outputRate5d8 + (long double)thisPtr->stat4b0);
                break;
            case 6:
                thisPtr->thrust4a8 =
                    (float)((long double)comp->outputRate5d8 + (long double)thisPtr->thrust4a8);
                break;
            case 7:
                thisPtr->turnThrust4ac =
                    (float)((long double)comp->outputRate5d8 + (long double)thisPtr->turnThrust4ac);
                break;
            case 8: {
                // 0x00429803..0x00429899: weapon stats without the output sum
                if (hasWeapon == 0) {
                    thisPtr->minWeaponStat50c = comp->minRange5b4;
                    long double maxRange = (long double)CFortressComponent_GetEffectiveMaxRange(comp);
                    hasWeapon = 1;
                    thisPtr->maxWeaponPower510 =
                        (float)(maxRange * (long double)comp->def->fStat1fc *
                                (long double)comp->def->rangeScale_e0);
                } else {
                    if (thisPtr->minWeaponStat50c > comp->minRange5b4) {
                        thisPtr->minWeaponStat50c = comp->minRange5b4;
                    }
                    long double maxRange = (long double)CFortressComponent_GetEffectiveMaxRange(comp);
                    volatile float score =
                        (float)(maxRange * (long double)comp->def->fStat1fc *
                                (long double)comp->def->rangeScale_e0);
                    float curMax = thisPtr->maxWeaponPower510;
                    if (!(curMax >= score)) {
                        thisPtr->maxWeaponPower510 = score;
                    }
                }
                break;
            }
            default:
                break;
            }

            // 0x00429911..0x004299b1
            thisPtr->capFloatstone4d4 =
                (float)((long double)comp->def->cap110 + (long double)thisPtr->capFloatstone4d4);
            thisPtr->capPower4d8 =
                (float)((long double)comp->def->cap100 + (long double)thisPtr->capPower4d8);
            thisPtr->sum4dc =
                (float)((long double)comp->def->energyFactorF0 + (long double)thisPtr->sum4dc);
            thisPtr->totalOre4e0 =
                (float)((long double)comp->def->cost10 + (long double)thisPtr->totalOre4e0);
            thisPtr->totalEnergy4e4 =
                (float)((long double)comp->def->cost14 + (long double)thisPtr->totalEnergy4e4);
            thisPtr->totalCrystal4e8 =
                (float)((long double)comp->def->cost18 + (long double)thisPtr->totalCrystal4e8);
            thisPtr->sum4f8 =
                (float)((long double)comp->def->maxHealth28 + (long double)thisPtr->sum4f8);
        }
    }

    const float kLargeFallback = k_f_53bcd0;
    const float kZero = k_f_53bcd4;

    // 0x004299c4..0x004299e0
    if (count != 0) {
        thisPtr->weaponAvg4b8 = (float)((long double)thisPtr->weaponOut4b4 / (long double)count);
    } else {
        thisPtr->weaponAvg4b8 = (float)((long double)thisPtr->weaponOut4b4 * (long double)kLargeFallback);
    }

    // 0x004299e6..0x00429a3b: 004299e6 FLD [sum4dc]; 004299ec FCOMP dword
    // [0x0053bcd4] (Ghidra read_memory THIS session: 0x0053bcd4 = 00 00 00 00 =
    // 0.0f; 0x0053bcd0 = ff ff 79 44 = 999.99994f, NOT 1e30); 004299f4 TEST
    // AH,0x40 (C3) + 004299f7 JNZ -> the 999.99994f fallback. C3 is CMP-style:
    // set for EQUAL and UNORDERED only (the session-472 correction; re-proven
    // THIS session: rewriting this gate to "denom > 0.0f" FAILED self-test
    // 0x00429680 case 0, where a negative [0x4dc] makes the ORIGINAL divide).
    // Fallback iff denom == 0.0f (either sign) or NaN; negatives DO divide.
    if (thisPtr->sum4dc != kZero && !__builtin_isnan(thisPtr->sum4dc)) {
        thisPtr->mpRatio4bc = (float)((long double)thisPtr->mpOut4a4 / (long double)thisPtr->sum4dc);
        thisPtr->mpRechargeRatio4c4 =
            (float)((long double)thisPtr->mpRecharge4a0 / (long double)thisPtr->sum4dc);
    } else {
        thisPtr->mpRatio4bc = (float)((long double)thisPtr->mpOut4a4 * (long double)kLargeFallback);
        thisPtr->mpRechargeRatio4c4 =
            (float)((long double)thisPtr->mpRecharge4a0 * (long double)kLargeFallback);
    }

    // 0x00429a41..0x00429a68: same FCOMP-0.0/C3 gate (00429a47/00429a55/00429a58):
    // fallback iff == 0.0f or NaN; negative capPower4d8 divides (see 0x004299ec).
    if (thisPtr->capPower4d8 != kZero && !__builtin_isnan(thisPtr->capPower4d8)) {
        thisPtr->powerRatio4c0 =
            (float)((long double)thisPtr->powerOut49c / (long double)thisPtr->capPower4d8);
    } else {
        thisPtr->powerRatio4c0 = (float)((long double)thisPtr->powerOut49c * (long double)kLargeFallback);
    }

    // 0x00429a6e..0x00429a95: same FCOMP-0.0/C3 gate (00429a74/00429a82/00429a85).
    if (thisPtr->sum4f8 != kZero && !__builtin_isnan(thisPtr->sum4f8)) {
        thisPtr->stat4c8 = (float)((long double)thisPtr->stat4b0 / (long double)thisPtr->sum4f8);
    } else {
        thisPtr->stat4c8 = (float)((long double)thisPtr->stat4b0 * (long double)kLargeFallback);
    }

    // 0x00429a9b..0x00429abf (invMass = [0x1c2c], mass story see 0x00429b00)
    float *massSlots = (float *)&thisPtr->field1c28;      // +0x1c28/0x1c2c/0x1c30
    thisPtr->effAccel4cc =
        (float)((long double)massSlots[1] * (long double)thisPtr->thrust4a8);
    thisPtr->effTurnAccel4d0 =
        (float)((long double)massSlots[1] * (long double)thisPtr->turnThrust4ac);

    // 0x00429ac5: CALL 0x00429b00
    CFortress_UpdateMassAndSpeedMultipliers(thisPtr);
}
RE_REPLACE_SIG(0x00429680, CFortress_RecalculateAggregateStats, "d3dapp.cpp", "83ec0c5355");

// 0x00429b00: __thiscall(CFortress *thisPtr), RET 0. invMass = k/[0x1c28],
// normalizedMassFactor = clamp([0x1c28] - k2, k2lo, k2hi) * k3, citadel factor
// from coreComponent's def type (+0x48) - 8 (else constant), weightScore504 =
// citadelFactor * (float)(2*(oreTot+extraO) + (energyTot+extraE) - k*(crystalTot
// +extraC)) * techLevel * k4 - single 32-bit stack round at 0x00429bd4.
// Self-tested (0x00429b00).
void __attribute__((thiscall)) CFortress_UpdateMassAndSpeedMultipliers(CFortress *thisPtr)
{
    // 0x00429b01..0x00429b1b
    float *massSlots = (float *)&thisPtr->field1c28;
    long double invMass =
        (long double)k_f_53bcd8 / (long double)massSlots[0];
    long double massOffset =
        (long double)massSlots[0] - (long double)k_f_53bcdc;
    massSlots[1] = (float)invMass;

    // 0x00429b21..0x00429b36: FCOM + TEST AH,0x41 -> clamp high
    long double maxMassOffset = (long double)k_f_53bce0;
    if (massOffset > maxMassOffset) {
        massOffset = maxMassOffset;
    }
    // 0x00429b36..0x00429b4b: FCOM + TEST AH,0x01 -> clamp low (C0=1 incl NaN)
    long double minMassOffset = (long double)k_f_53bcd4;
    if (!(massOffset >= minMassOffset)) {
        massOffset = minMassOffset;
    }

    // 0x00429b4b..0x00429b59
    massSlots[2] =
        (float)(massOffset * (long double)k_f_53bce4);

    // 0x00429b51..0x00429b8e: citadelFactor stays 80-bit
    long double citadelFactor;
    if (thisPtr->coreComponent != NULL && thisPtr->i1f4 == 0) {
        int32_t tier = (int32_t)thisPtr->coreComponent->def->voiceCue48 - 8;
        citadelFactor = (long double)tier * (long double)k_f_53bccc;
    } else {
        citadelFactor = (long double)k_f_53bce8;
    }

    // 0x00429b8e..0x00429be2
    long double oreSum = (long double)thisPtr->totalOre4e0 + (long double)thisPtr->extraOre4ec;
    long double energySum = (long double)thisPtr->extraEnergy4f0 + (long double)thisPtr->totalEnergy4e4;
    long double crystalRaw = (long double)thisPtr->extraCrystal4f4 + (long double)thisPtr->totalCrystal4e8;
    long double oreDoubled = oreSum + oreSum;
    long double crystalSum = crystalRaw * (long double)k_f_53bcf0;
    long double oreAndEnergy = oreDoubled + energySum;
    long double netResources = oreAndEnergy - crystalSum;
    long double scaledResources =
        (netResources * (long double)thisPtr->techLevel_1d74) *
        (long double)k_f_53bccc;
    volatile float weightedResources32 = (float)scaledResources;   // FSTP dword [ESP] 0x00429bd4
    thisPtr->weightScore504 = (float)(citadelFactor * (long double)weightedResources32);
}
RE_REPLACE_SIG(0x00429b00, CFortress_UpdateMassAndSpeedMultipliers, "d3dapp.cpp", "51d905d8bc");
// ---- I105 chunk 2 part A END ----

// 0x00429bf0: __thiscall(CFortress *thisPtr), RET 0. For every build-queue
// (repair-blueprint) entry: clear flags04 bits 1/2, walk the def's footprint
// pair list (g_FootprintHexData, flag byte at the pair address, packed (+8)
// offsets in the byte BEFORE it; bit 0x40 = auxiliary entry skip), rotate the
// offset by facing through the 0x100-byte g_acFootprintRotX/Y tables (index
// ((row-8 + facing<<4)<<4) + (col-8)), odd-Y row adjustment, then set bit 1
// when a neighbour hex of (x,y) holds a component (0x00437950) and bit 2 when
// the hex itself is occupied. Self-tested (0x00429bf0).
void __attribute__((thiscall)) CFortress_ValidateRepairBlueprints(CFortress *thisPtr)
{
    if (thisPtr->queueCount528 <= 0) {
        return;
    }

    for (int i = 0; i < thisPtr->queueCount528; ++i) {
        CFortressRepairBlueprint *bp = BLUEPRINT_AT(thisPtr, i);
        bp->flags04 &= ~3u;                                    // 0x00429c19-1e

        int hexX = bp->hexX0c;
        int hexY = bp->hexY10;
        int facing = bp->facing08;
        int fpIdx = (int)bp->def->footprintIdx34;              // MOVSX word
        int startOffset = (int)g_FootprintOffsetTable[fpIdx];  // 0x00429c20-4e
        const uint8_t *pEntry = g_FootprintHexData + startOffset * 2;

        if (*pEntry != 0) {
            int facingShifted = facing << 4;
            int oddY = hexY & 1;
            do {
                uint8_t packed = pEntry[-1];
                int rotIdx = (((int)(packed & 0x0f) - 8 + facingShifted) << 4) +
                             ((int)(packed >> 4) - 8);
                int dx = (int)g_acFootprintRotX[rotIdx];
                int dy = (int)g_acFootprintRotY[rotIdx];
                if (oddY != 0 && (dy & 1) != 0) {              // odd-row shift
                    ++dx;
                }
                int coord[2];
                coord[0] = dx + hexX;
                coord[1] = dy + hexY;

                if ((*pEntry & 0x40) == 0) {                   // 0x00429ca1-cdf
                    if (CFortress_HasAnyComponentNeighborHex(thisPtr, coord) != 0) {
                        bp->flags04 |= 1u;
                    }
                    if (thisPtr->hexGrid[coord[0]][coord[1]] != 0) {
                        bp->flags04 |= 2u;
                    }
                }
                pEntry += 2;                                   // 0x00429ce1-e9
            } while (*pEntry != 0);
        }
    }
}
RE_REPLACE_SIG(0x00429bf0, CFortress_ValidateRepairBlueprints, "d3dapp.cpp", "83ec188bd1");

// 0x00429f10: __thiscall(CFortress *thisPtr, const CComponentDef *def), RET 4
// (scriptvm.cpp:3510 "RETC 0x4 verified"; stack arg popped by the callee).
// Quick test: fewer than 64 components and every stock >= its cost
// (FCOMP + TEST AH,0x01: fail when less OR unordered); otherwise fall back to
// CFortress_CanAffordResourceCost (0x0043aec0). Self-tested (0x00429f10).
int __attribute__((thiscall)) CFortress_CanAffordComponent(CFortress *thisPtr,
                                                           const CComponentDef *def)
{
    if (thisPtr->componentCount >= 0x40 ||
        (x87_fcomp_f32(thisPtr->f1d68, def->cost10) & 0x0100) != 0 ||
        (x87_fcomp_f32(thisPtr->floatstone, def->cost14) & 0x0100) != 0 ||
        (x87_fcomp_f32(thisPtr->f1d6c, def->cost18) & 0x0100) != 0) {
        int res = CFortress_CanAffordResourceCost(thisPtr, def->cost10, def->cost14, def->cost18);
        if (res == 0) {
            return res;
        }
    }
    return 1;
}
RE_REPLACE_SIG(0x00429f10, CFortress_CanAffordComponent, "d3dapp.cpp", "8b818c3d00");

// 0x00429d20: __thiscall(CFortress *thisPtr), RET 0. Validate first, then if
// auto-repair (i514) is on and entries exist, score every blueprint: 20.0f if
// flag bit 1, minus the 0x0053bcf0 overlap penalty if bit 2, plus
// categoryWeight[def subType3e&7] * missing/total ratio for that category
// (ratio from per-category counts of owned components + blueprint entries,
// each counted against the -1.0f constant 0x0053bcf4), with the inline
// affordability chain 0x00429e24-9c (identical to 0x00429f10, inlined, NO
// call - V092 STEP 4 #2) gating selection; the running bestScore stays 80-bit
// until the FCOMP with the candidate. Selected index -> *(dword*)&byte518.
// Self-tested (0x00429d20).
void __attribute__((thiscall)) CFortress_SelectHighestPriorityRepairBlueprint(CFortress *thisPtr)
{
    CFortress_ValidateRepairBlueprints(thisPtr);       // 0x00429d29 CALL 0x00429bf0

    int32_t *selected = (int32_t *)&thisPtr->byte518;  // dword view (byte518 is the serializer's cut)
    int32_t autoRepair = thisPtr->i514;
    *selected = -1;                                    // 0x00429d2e-50
    if (autoRepair == 0) {
        return;
    }
    int bpCount = thisPtr->queueCount528;
    if (bpCount == 0) {
        return;
    }

    int compCount = thisPtr->componentCount;
    float missingByCat[7];
    float totalByCat[7];
    float ratioByCat[7];
    for (int c = 0; c < 7; ++c) {
        missingByCat[c] = 0.0f;
    }
    for (int c = 0; c < 7; ++c) {
        totalByCat[c] = 0.0f;
    }

    // 0x00429d74..0x00429dac: totalByCat[cat] - (-1) per owned component
    const float kNegOne = k_f_53bcf4;
    for (int i = 0; i < compCount; ++i) {
        CFortressComponent *comp = thisPtr->components3d90[i];
        int cat = comp->def->subType3e & 7;
        __asm__ volatile(
            "flds %0\n\t"
            "fsubs %1\n\t"
            "fstps %0"
            : "+m"(totalByCat[cat])
            : "m"(kNegOne));
    }

    // 0x00429dae..0x00429de7: both accumulators per blueprint entry
    if (bpCount > 0) {
        CFortressRepairBlueprint *bp = BLUEPRINT_AT(thisPtr, 0);
        int rem = bpCount;
        do {
            int cat = bp->def->subType3e & 7;
            ++bp;
            --rem;
            __asm__ volatile(
                "flds %0\n\t"
                "fsubs %2\n\t"
                "fstps %0\n\t"
                "flds %1\n\t"
                "fsubs %2\n\t"
                "fstps %1"
                : "+m"(totalByCat[cat]), "+m"(missingByCat[cat])
                : "m"(kNegOne));
        } while (rem != 0);
    }

    // 0x00429de9..0x00429e14: ratio per category (FCOMP 0.0f; C3 = equal or
    // unordered -> 0.0f, else missing/total)
    const float kZero = k_f_53bcd4;
    for (int c = 0; c < 7; ++c) {
        uint16_t sw = x87_fcomp_f32(totalByCat[c], kZero);
        if ((sw & 0x4000) == 0) {
            __asm__ volatile(
                "flds %1\n\t"
                "fdivs %2\n\t"
                "fstps %0"
                : "=m"(ratioByCat[c])
                : "m"(missingByCat[c]), "m"(totalByCat[c]));
        } else {
            ratioByCat[c] = 0.0f;
        }
    }

    // 0x00429e16..0x00429efc
    if (bpCount > 0) {
        const float kOverlapPenalty = k_f_53bcf0;
        const float kAffordBonusNeg = k_f_53bcf8;
        float bestScore = 0.0f;
        for (int i = 0; i < thisPtr->queueCount528; ++i) {
            CFortressRepairBlueprint *bp = BLUEPRINT_AT(thisPtr, i);
            float score = 0.0f;
            if ((bp->flags04 & 1u) != 0) {          // 0x00429e34-38
                score = 20.0f;
            }
            if ((bp->flags04 & 2u) != 0) {          // 0x00429e40-4e FSUB [0x0053bcf0]
                __asm__ volatile(
                    "flds %0\n\t"
                    "fsubs %1\n\t"
                    "fstps %0"
                    : "+m"(score)
                    : "m"(kOverlapPenalty));
            }

            CComponentDef *def = bp->def;
            bool canAfford = false;
            if (thisPtr->componentCount < 0x40 &&
                (x87_fcomp_f32(thisPtr->f1d68, def->cost10) & 0x0100) == 0 &&
                (x87_fcomp_f32(thisPtr->floatstone, def->cost14) & 0x0100) == 0 &&
                (x87_fcomp_f32(thisPtr->f1d6c, def->cost18) & 0x0100) == 0) {
                canAfford = true;                  // 0x00429e24-6a inline chain
            } else if (CFortress_CanAffordResourceCost(thisPtr, def->cost10, def->cost14,
                                                       def->cost18) != 0) {
                canAfford = true;                  // 0x00429e9c
            }

            int cat = def->subType3e & 7;
            float weight = g_afCategoryWeights[cat];
            float ratio = ratioByCat[cat];
            int32_t curSel = *selected;
            if (canAfford) {
                if (curSel == -1) {
                    __asm__ volatile(
                        "flds %1\n\t"
                        "fsubs %2\n\t"
                        "flds %3\n\t"
                        "fmuls %4\n\t"
                        "faddp\n\t"
                        "fstps %0"
                        : "=m"(bestScore)
                        : "m"(score), "m"(kAffordBonusNeg), "m"(weight), "m"(ratio));
                    *selected = i;
                } else {
                    uint16_t sw;
                    __asm__ volatile(
                        "flds %2\n\t"
                        "fsubs %3\n\t"
                        "flds %4\n\t"
                        "fmuls %5\n\t"
                        "faddp\n\t"
                        "flds %0\n\t"
                        "fcomp\n\t"
                        "fnstsw %1\n\t"
                        "testb $1, %%ah\n\t"
                        "jz 1f\n\t"
                        "fstps %0\n\t"
                        "jmp 2f\n\t"
                        "1:\n\t"
                        "fstp %%st(0)\n\t"
                        "2:"
                        : "+m"(bestScore), "=a"(sw)
                        : "m"(score), "m"(kAffordBonusNeg), "m"(weight), "m"(ratio)
                        : "cc");
                    if ((sw & 0x0100) != 0) {
                        *selected = i;
                    }
                }
            } else {
                if (curSel == -1) {
                    __asm__ volatile(
                        "flds %1\n\t"
                        "flds %2\n\t"
                        "fmuls %3\n\t"
                        "faddp\n\t"
                        "fstps %0"
                        : "=m"(bestScore)
                        : "m"(score), "m"(weight), "m"(ratio));
                    *selected = i;
                } else {
                    uint16_t sw;
                    __asm__ volatile(
                        "flds %2\n\t"
                        "flds %3\n\t"
                        "fmuls %4\n\t"
                        "faddp\n\t"
                        "flds %0\n\t"
                        "fcomp\n\t"
                        "fnstsw %1\n\t"
                        "testb $1, %%ah\n\t"
                        "jz 1f\n\t"
                        "fstps %0\n\t"
                        "jmp 2f\n\t"
                        "1:\n\t"
                        "fstp %%st(0)\n\t"
                        "2:"
                        : "+m"(bestScore), "=a"(sw)
                        : "m"(score), "m"(weight), "m"(ratio)
                        : "cc");
                    if ((sw & 0x0100) != 0) {
                        *selected = i;
                    }
                }
            }
        }
    }
}
RE_REPLACE_SIG(0x00429d20, CFortress_SelectHighestPriorityRepairBlueprint, "d3dapp.cpp", "83ec5c5355");
// ---- I105 chunk 2 part B END ----

// 0x00429f70: __thiscall(CFortress *thisPtr), RET 0. Tick of the automatic
// component-rebuild + damaged-hex-tile repair machinery:
//  - (flags & 0x800) == 0 (0x00429f7b-9c: TEST AH,0x8 on the byte at +0x17) ->
//    clear field51c/dmgFortCount520/queueCount528 and return;
//  - i514 == 0 && *selected == -1 -> return; camera-controller slot +0x38 != 0
//    -> return (0x00429fb2-ba);
//  - blueprint branch (0x00429fc0-0x0042a0b9): if queueCount528, no pending
//    build (buildActive14c / dword@byte150), selected >= 0 and the entry's
//    timestamp14 + 12000 ms has passed (game clock: g_ClockPausedAt_5bd964
//    while g_ClockPauseCount_5bd960 != 0, else CALL [0x006007b0] -
//    g_ClockBaseTick_5bd968), check affordability (inline chain == 0x00429f10
//    OR 0x0043aec0) and the footprint preview 0x0043d200, then queue the
//    rebuild 0x004361c0 and RETURN;
//  - normal tile branch (flag 0x200000, return code 6, action 2) and fortified
//    tile branch (0x400000, code 7, action 3): same 12000 ms gate on
//    lastTileDamage52c, dword@byte13c / field148 must be 0, scan hexFlags
//    column coord[1]=byte524 row, validate 0x00434660, queue 0x00436100, timer
//    = ftol(build time float) << 1, else advance/wrap the scan row.
// Self-tested (0x00429f70; deep callee branches not covered by the test).
void __attribute__((thiscall)) CFortress_TickAutoRebuildAndTileRepair(CFortress *thisPtr)
{
    int32_t *hexAction13c = (int32_t *)&thisPtr->byte13c;   // dword view
    int32_t *buildAction150 = (int32_t *)&thisPtr->byte150; // dword view
    int32_t *selected = (int32_t *)&thisPtr->byte518;       // dword view
    int32_t *scanRow = (int32_t *)&thisPtr->byte524;        // dword view

    if ((thisPtr->flags & 0x800u) == 0) {
        thisPtr->field51c = 0;
        thisPtr->dmgFortCount520 = 0;
        thisPtr->queueCount528 = 0;
        return;
    }

    if (thisPtr->i514 == 0 && *selected == -1) {
        return;
    }
    if (*(int32_t *)((uint8_t *)g_pCameraController_5bde80 + 0x38) != 0) {  // 0x00429fb2-ba
        return;
    }

    int triedBlueprint = 0;
    if (thisPtr->queueCount528 != 0 &&
        thisPtr->buildActive14c == 0 &&
        buildAction150[0] == 0 &&
        *selected >= 0) {
        int bpIdx = *selected;
        // 0x00429ff2..0x0042a00d: game clock
        uint32_t now = (g_ClockPauseCount_5bd960 != 0)
                           ? g_ClockPausedAt_5bd964
                           : ((uint32_t)g_pfnTimeGetTime_6007b0() - g_ClockBaseTick_5bd968);
        CFortressRepairBlueprint *bp = BLUEPRINT_AT(thisPtr, bpIdx);
        if (bp->timestamp14 + 0x2ee0u < now) {              // 0x0042a00d-25
            CComponentDef *def = bp->def;
            if ((thisPtr->componentCount < 0x40 &&
                 thisPtr->f1d68 >= def->cost10 &&
                 thisPtr->floatstone >= def->cost14 &&
                 thisPtr->f1d6c >= def->cost18) ||
                CFortress_CanAffordResourceCost(thisPtr, def->cost10, def->cost14,
                                                def->cost18) != 0) {
                triedBlueprint = 1;                        // 0x0042a083-b9
                if (CFortress_EvaluateUnitPlacementFootprintPreview(thisPtr,
                        &bp->hexX0c, bp->facing08, bp->def, 1, 1) != 0) {
                    CFortress_QueueUnitRebuildFromBlueprint(thisPtr, bpIdx);
                    return;
                }
            }
        }
    }

    // normal tile repair (flag 0x200000)
    if (((thisPtr->i514 != 0 && thisPtr->queueCount528 == 0) || triedBlueprint != 0) &&
        thisPtr->field51c != 0) {
        uint32_t now = (g_ClockPauseCount_5bd960 != 0)
                           ? g_ClockPausedAt_5bd964
                           : ((uint32_t)g_pfnTimeGetTime_6007b0() - g_ClockBaseTick_5bd968);
        if (thisPtr->lastTileDamage52c + 0x2ee0u < now &&
            *hexAction13c == 0 &&
            thisPtr->field148 == 0) {
            int coord[2];
            coord[1] = *scanRow;
            for (coord[0] = 0; coord[0] < 32; ++coord[0]) {
                if ((thisPtr->hexFlags[coord[0]][coord[1]] & 0x200000u) != 0) {
                    if (CFortress_ValidateHexAction(thisPtr, coord, 1, 0, 0, 0, 1) == 6) {
                        CFortress_QueueHexBuildAction(thisPtr, coord, 2);
                        thisPtr->field148 = ftol_5283d0(g_fNormalTileBuildTime) << 1;
                        return;
                    }
                }
            }
            int nextRow = *scanRow + 1;
            *scanRow = nextRow;
            if (nextRow >= 32) {
                *scanRow = 0;
            }
        }
    }

    // fortified tile repair (flag 0x400000)
    if (thisPtr->i514 != 0 &&
        thisPtr->queueCount528 == 0 &&
        thisPtr->field51c == 0 &&
        thisPtr->dmgFortCount520 != 0) {
        uint32_t now = (g_ClockPauseCount_5bd960 != 0)
                           ? g_ClockPausedAt_5bd964
                           : ((uint32_t)g_pfnTimeGetTime_6007b0() - g_ClockBaseTick_5bd968);
        if (thisPtr->lastTileDamage52c + 0x2ee0u < now &&
            *hexAction13c == 0 &&
            thisPtr->field148 == 0) {
            int coord[2];
            coord[1] = *scanRow;
            for (coord[0] = 0; coord[0] < 32; ++coord[0]) {
                if ((thisPtr->hexFlags[coord[0]][coord[1]] & 0x400000u) != 0) {
                    if (CFortress_ValidateHexAction(thisPtr, coord, 1, 1, 0, 0, 1) == 7) {
                        CFortress_QueueHexBuildAction(thisPtr, coord, 3);
                        thisPtr->field148 = ftol_5283d0(g_fFortifiedTileBuildTime) << 1;
                        return;
                    }
                }
            }
            int nextRow = *scanRow + 1;
            *scanRow = nextRow;
            if (nextRow >= 32) {
                *scanRow = 0;
            }
        }
    }
}
RE_REPLACE_SIG(0x00429f70, CFortress_TickAutoRebuildAndTileRepair, "d3dapp.cpp", "83ec085355");

// 0x0042a2f0: __thiscall(CFortress *thisPtr), RET 0. Scalar-deleting dtor
// (vtable slot 0, arg 1) on every blueprint ghost entry+0x54, reset the queue
// counters/selection/scan row, and clear tile flag bits 0x01600000 (bits
// 21/22/24) across all 32x32 hexFlags. Self-tested (0x0042a2f0).
void __attribute__((thiscall)) CFortress_ClearRepairBlueprints(CFortress *thisPtr)
{
    int32_t *selected = (int32_t *)&thisPtr->byte518;
    int32_t *scanRow = (int32_t *)&thisPtr->byte524;

    for (int i = 0; i < thisPtr->queueCount528; ++i) {
        CFortressRepairBlueprint *bp = BLUEPRINT_AT(thisPtr, i);
        if (bp->ghostObj54 != NULL) {
            typedef void (__attribute__((thiscall)) *DtorFn)(void *, int);
            DtorFn dtor = *(DtorFn *)(*(uintptr_t *)bp->ghostObj54);
            dtor(bp->ghostObj54, 1);
            bp->ghostObj54 = NULL;
        }
    }

    thisPtr->field51c = 0;
    thisPtr->dmgFortCount520 = 0;
    thisPtr->queueCount528 = 0;
    *scanRow = 0;
    *selected = -1;

    for (int col = 0; col < 32; ++col) {
        for (int row = 0; row < 32; ++row) {
            thisPtr->hexFlags[row][col] &= 0xfe9fffffu;
        }
    }
}
RE_REPLACE_SIG(0x0042a2f0, CFortress_ClearRepairBlueprints, "d3dapp.cpp", "535556578b");

// 0x0042a7b0: __cdecl(void), RET 0. Explore_LoadUnitData(); Footprint_InitLookup-
// Tables(); JMP tail-call Explore_BuildSpiralHexDistanceTable(). NOT TESTABLE
// (0x004a7040 loads unit files from disk/VFS) -> asm-checked in full instead.
void __cdecl CFortress_RebuildGeometryAndPhysics(void)
{
    Explore_LoadUnitData();                  // CALL 0x004a7040 (0x0042a7b5 sig byte E8 8B C8 07 00)
    Footprint_InitLookupTables();            // CALL 0x0043cdc0
    Explore_BuildSpiralHexDistanceTable();   // JMP  0x004a74a0 (tail call)
}
RE_REPLACE_SIG(0x0042a7b0, CFortress_RebuildGeometryAndPhysics, "d3dapp.cpp", "e88bc80700");
// ---- I105 chunk 2 part C END ----

// ---------------------------------------------------------------------------
// 128-fix-13a (session 327): 0x0041e910 (LAB_0041e910) - the SECOND scalar
// deleting dtor variant of the CBitStreamBuffer family: fptr_0053b72c
// (src/data/rdata.c:525) entry 2, i.e. slot VA 0x0053b734; entries 0/1/3 are
// 0x0041e930 (CBitStreamBuffer_ScalarDeletingDtor, RE_REPLACE_SIG at
// d3dapp.cpp:6401). The slot is a LAB, not a function entry (check_hooks rule
// (a)), so the proxy build registers nothing; the standalone exe gets this
// body through Strat_ApplyExtraVtableFixups (src/core/standalone_init.cpp).
// Body 0x0041e910..0x0041e92d read from the pack asm.py dump THIS session:
//   AL=[E+4] flags; ESI=ECX(this); TEST AL,1; MOV [ESI],0x0053b734 (SECOND
//   vftable base: its slots are {0x0041e910, 0x0041e930}); flags&1 ->
//   PUSH ESI; CALL 0x00523220 (Mem_Free); ADD ESP,4; EAX=ESI; POP ESI; RET 4.
// ABI note like the handler family: in the standalone exe all callers are
// rebuild code through a thiscall typedef, so this is plain thiscall (RET 0),
// mirroring the CBitStreamBuffer_ScalarDeletingDtor model at :6382.
// ---------------------------------------------------------------------------
#ifdef STRAT_STANDALONE
extern "C" void *__attribute__((thiscall)) CBitStreamBuffer_ScalarDeletingDtor2_0041e910(
    void *self, uint32_t flags)
{
    *(void **)self = (void *)(uintptr_t)g_p_53b734;  // 0x0041e919 MOV [ESI],0x53b734
    if ((uint8_t)flags & 1)                          // 0x0041e910 MOV AL,[E+4] / 0x0041e917 TEST AL,1
        Mem_Free(self);                              // 0x0041e921..27 PUSH ESI; CALL 0x00523220
    return self;                                     // 0x0041e92a MOV EAX,ESI
}
#endif // STRAT_STANDALONE


