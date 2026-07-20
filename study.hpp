#pragma once
#include "gx_api.h" // GUIX API

// ============================================================================
// 1. 各種定数・マクロ・構造体の定義
// ============================================================================

// Zオーダー指定用のダミー特殊値
#define HWND_TOP        ((HWND)0)
#define HWND_BOTTOM     ((HWND)1)
#define HWND_TOPMOST    ((HWND)-1)
#define HWND_NOTOPMOST  ((HWND)-2)

// SetWindowPos用フラグマクロ
#define SWP_NOSIZE          0x0001
#define SWP_NOMOVE          0x0002
#define SWP_NOZORDER        0x0004
#define SWP_NOACTIVATE      0x0010
#define SWP_SHOWWINDOW      0x0040
#define SWP_HIDEWINDOW      0x0080

// 互換用 CPoint 構造体
struct CPoint {
    int x;
    int y;
};

// 互換用 CREATESTRUCT 構造体
struct CREATESTRUCT {
    int cx;
    int cy;
    // 必要に応じて他のメンバを追加
};
typedef CREATESTRUCT* LPCREATESTRUCT;

// 型定義のプレースホルダー
typedef unsigned int UINT;
typedef uintptr_t UINT_PTR;
typedef int BOOL;
#define TRUE  1
#define FALSE 0

// ============================================================================
// 2. クラス定義および SetWindowPos の実装
// ============================================================================

class CWnd {
protected:
    GX_WIDGET* m_pWidget; // GUIXのウィジェットポインタへの参照

public:
    CWnd() : m_pWidget(nullptr) {}

    BOOL SetWindowPos(const CWnd* pWndInsertAfter, int x, int y, int cx, int cy, UINT nFlags) {
        if (!m_pWidget) return FALSE;

        // 1. 位置またはサイズの変更がある場合、現在の矩形情報を取得
        GX_RECTANGLE cur_rect = m_pWidget->gx_widget_size;
        int cur_x = cur_rect.gx_rectangle_left;
        int cur_y = cur_rect.gx_rectangle_top;
        int cur_cx = cur_rect.gx_rectangle_right - cur_rect.gx_rectangle_left + 1;
        int cur_cy = cur_rect.gx_rectangle_bottom - cur_rect.gx_rectangle_top + 1;

        int target_x = (nFlags & SWP_NOMOVE) ? cur_x : x;
        int target_y = (nFlags & SWP_NOMOVE) ? cur_y : y;
        int target_cx = (nFlags & SWP_NOSIZE) ? cur_cx : cx;
        int target_cy = (nFlags & SWP_NOSIZE) ? cur_cy : cy;

        // 2. サイズ変更の適用
        if (!(nFlags & SWP_NOSIZE)) {
            GX_RECTANGLE new_size;
            new_size.gx_rectangle_left = target_x;
            new_size.gx_rectangle_top = target_y;
            new_size.gx_rectangle_right = target_x + target_cx - 1;
            new_size.gx_rectangle_bottom = target_y + target_cy - 1;
            
            gx_widget_resize(m_pWidget, &new_size);
        }
        // 3. 位置変更の適用（SWP_NOSIZEで既に位置が変わっている場合はスキップ）
        else if (!(nFlags & SWP_NOMOVE)) {
            int shift_x = target_x - cur_x;
            int shift_y = target_y - cur_y;
            
            gx_widget_shift(m_pWidget, shift_x, shift_y);
        }

        // 4. Zオーダー（重ね合わせ順序）の変更適用
        if (!(nFlags & SWP_NOZORDER)) {
            if (pWndInsertAfter == (CWnd*)HWND_TOP || pWndInsertAfter == (CWnd*)HWND_TOPMOST) {
                gx_widget_front_move(m_pWidget, nullptr);
            }
            else if (pWndInsertAfter == (CWnd*)HWND_BOTTOM) {
                gx_widget_back_move(m_pWidget, nullptr);
            }
        }

        // 5. 表示・非表示フラグの適用
        if (nFlags & SWP_SHOWWINDOW) {
            gx_widget_show(m_pWidget);
        }
        else if (nFlags & SWP_HIDEWINDOW) {
            gx_widget_hide(m_pWidget);
        }

        return TRUE;
    }
};

class CDialog : public CWnd {
    // 既存のCDialog定義
};

// ============================================================================
// 3. メッセージマップマクロと共用体の拡張
// ============================================================================

// 各メッセージハンドラのシグネチャ定義
typedef void (CDialog::*PFN_ONTIMER)(UINT_PTR);
typedef void (CDialog::*PFN_ONMOUSE)(UINT, CPoint);

// メンバー関数ポインタの共用体
union MessageMapFunctions {
    void (CDialog::*pfn_v_v)();
    int  (CDialog::*pfn_i_cs)(LPCREATESTRUCT);
    void (CDialog::*pfn_v_ui)(UINT_PTR);      // OnTimer用
    void (CDialog::*pfn_v_u_pt)(UINT, CPoint); // マウスイベント用
};

// メッセージマップエントリー構造体
struct MSGMAP_ENTRY {
    UINT nMessage;
    UINT nSenderId;
    MessageMapFunctions pfn;
};

// 追加マクロ定義
#define ON_WM_TIMER() \
    { WM_TIMER, 0, { reinterpret_cast<void (CDialog::*)()>(&ThisClass::OnTimer) } },

#define ON_WM_MOUSEMOVE() \
    { WM_MOUSEMOVE, 0, { reinterpret_cast<void (CDialog::*)()>(&ThisClass::OnMouseMove) } },

#define ON_WM_LBUTTONDOWN() \
    { WM_LBUTTONDOWN, 0, { reinterpret_cast<void (CDialog::*)()>(&ThisClass::OnLButtonDown) } },

#define ON_WM_LBUTTONUP() \
    { WM_LBUTTONUP, 0, { reinterpret_cast<void (CDialog::*)()>(&ThisClass::OnLButtonUp) } },

// ============================================================================
// 4. WindowProc でのルーティング処理 (実装ロジック)
// ============================================================================
/*
// ※以下のロジックを CDialog::WindowProc 内のメッセージ検索ループに組み込みます。

// 疑似的なGUIXメッセージからパラメータを抽出する想定
UINT msg_code = msg.message; 

switch (msg_code) {
    case WM_CREATE: {
        CREATESTRUCT cs = { 0 };
        cs.cx = m_pWidget->gx_widget_size.gx_rectangle_right - m_pWidget->gx_widget_size.gx_rectangle_left + 1;
        cs.cy = m_pWidget->gx_widget_size.gx_rectangle_bottom - m_pWidget->gx_widget_size.gx_rectangle_top + 1;
        
        int (CDialog::*pfnOnCreate)(LPCREATESTRUCT) = reinterpret_cast<int (CDialog::*)(LPCREATESTRUCT)>(pEntries[i].pfn.pfn_i_cs);
        if ((this->*pfnOnCreate)(&cs) == -1) {
            gx_window_close((GX_WINDOW*)m_pWidget);
        }
        return GX_SUCCESS;
    }

    case WM_TIMER: {
        UINT_PTR nIDEvent = (UINT_PTR)msg.wParam;
        void (CDialog::*pfnOnTimer)(UINT_PTR) = reinterpret_cast<void (CDialog::*)(UINT_PTR)>(pEntries[i].pfn.pfn_v_ui);
        (this->*pfnOnTimer)(nIDEvent);
        return GX_SUCCESS;
    }

    case WM_MOUSEMOVE:
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP: {
        int x = (int)(short)LOWORD(msg.lParam);
        int y = (int)(short)HIWORD(msg.lParam);
        UINT nFlags = (UINT)msg.wParam;

        void (CDialog::*pfnMouse)(UINT, CPoint) = reinterpret_cast<void (CDialog::*)(UINT, CPoint)>(pEntries[i].pfn.pfn_v_u_pt);
        CPoint pt = { x, y };
        (this->*pfnMouse)(nFlags, pt);
        return GX_SUCCESS;
    }
}
*/