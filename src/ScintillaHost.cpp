// Copyright (C) 2026 IvenSu
// SPDX-License-Identifier: GPL-3.0-only
// Windows host adapter for the pinned Scintilla 5.7.0 translation unit.
// LitePad accepts Explorer files via WM_DROPFILES. The stock inbound OLE target
// consumes text only and would otherwise have to be revoked on every view.
// Keep outbound text dragging, starting OLE only for the duration of a drag.
#define WIN32_LEAN_AND_MEAN 1
#include <windows.h>
#include <ole2.h>
#include <wrl.h>
static HRESULT hostOleDeferred(void*) noexcept {
    return E_FAIL;
}
static HRESULT hostFileDrop(HWND, IDropTarget*) noexcept {
    return DRAGDROP_E_NOTREGISTERED;
}
static HRESULT hostFileDropEnd(HWND) noexcept {
    return DRAGDROP_E_NOTREGISTERED;
}
static HRESULT hostDrag(IDataObject* data, IDropSource* source, DWORD effects, DWORD* result) noexcept {
    HRESULT hr = OleInitialize(nullptr);
    if (FAILED(hr))
        return hr;
    hr = DoDragDrop(data, source, effects, result);
    OleUninitialize();
    return hr;
}
// Scope the substitutions to this source inclusion only. The vendor tree stays pristine.
#define OleInitialize hostOleDeferred
#define RegisterDragDrop hostFileDrop
#define RevokeDragDrop hostFileDropEnd
#define DoDragDrop hostDrag
#include "../third_party/scintilla/win32/ScintillaWin.cxx"
#undef DoDragDrop
#undef RevokeDragDrop
#undef RegisterDragDrop
#undef OleInitialize
