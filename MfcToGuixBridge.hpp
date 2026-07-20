/**
 * @file MfcToGuixBridge.hpp
 * @brief MFC-like C++ Wrapper Layer for ThreadX + GUIX
 * @note 既存のMFC資産（CDialog/CWnd/メッセージマップ/DDX）を無改造で移植するための互換レイヤ
 */

#pragma once

#include "tx_api.h"
#include "gx_api.h"
#include <stdio.h>
#include <string.h>

// ============================================================================
// 1. Windows / MFC 互換用の型定義および定数マクロ
// ============================================================================
#define TRUE              1
#define FALSE             0
#define IDOK              1
#define IDCANCEL          2
#define afx_msg

// Windowsメッセージコードの模倣
#define WM_CREATE         0x0001
#define WM_KEYDOWN        0x0100
#define WM_KEYUP          0x0101
#define WM_COMMAND        0x0111
#define WM_TIMER          0x0113
#define WM_MOUSEMOVE      0x0200
#define WM_LBUTTONDOWN    0x0201
#define WM_LBUTTONUP      0x0202

// コントロール通知コード
#define BN_CLICKED        0

// 基本型
typedef int               BOOL;
typedef unsigned int      UINT;
typedef unsigned short    WORD;
typedef unsigned long     DWORD;
typedef uintptr_t         WPARAM;
typedef intptr_t          LPARAM;
typedef uintptr_t         DWORD_PTR;
typedef const char*       LPCSTR;
typedef void*             HINSTANCE;
typedef void*             HMENU;
typedef void*             HWND;
typedef intptr_t          INT_PTR;

// マクロヘルパー (HIWORD/LOWORD/パック)
#define LOWORD(l)         ((WORD)(((DWORD_PTR)(l)) & 0xffff))
#define HIWORD(l)         ((WORD)((((DWORD_PTR)(l)) >> 16) & 0xffff))
#define MAKEWPARAM(l, h)  ((DWORD)(((WORD)(((DWORD_PTR)(l)) & 0xffff)) | ((DWORD)((WORD)(((DWORD_PTR)(h)) & 0xffff))) << 16))
#define MAKELPARAM(l, h)  ((LPARAM)(((WORD)(((DWORD_PTR)(l)) & 0xffff)) | ((DWORD)((WORD)(((DWORD_PTR)(h)) & 0xffff))) << 16))

// グローバルリソース参照（アプリケーション全体のRoot、メモリプール）
extern GX_WINDOW*        global_root_window;
extern TX_BLOCK_POOL    g_guix_widget_pool;

// ============================================================================
// 2. Windows 互換構造体定義
// ============================================================================
struct MSG {
    UINT   message;  // WM_XXXX
    WPARAM wParam;
    LPARAM lParam;
};

struct CREATESTRUCT {
    void*     lpCreateParams;
    HINSTANCE hInstance;
    HMENU     hMenu;
    HWND      hwndParent;
    int       cy;
    int       cx;
    int       y;
    int       x;
    LONG      style;
    LPCSTR    lpszName;
    LPCSTR    lpszClass;
    DWORD     dwExStyle;
};
typedef CREATESTRUCT* LPCREATESTRUCT;

// ============================================================================
// 3. メッセージマップマクロ定義 (型安全共用体版)
// ============================================================================
class CDialog;

union MessageMapFunctions {
    void (CDialog::*pfn_v_v)();
    int (CDialog::*pfn_i_cs)(LPCREATESTRUCT);
};

struct AFX_MSGMAP_ENTRY {
    UINT nEventSignal;             // Windowsメッセージ(WM_) または GUIX生イベント
    UINT nSenderId;                // コントロールID
    MessageMapFunctions pfn;       // 共用体関数ポインタ
};

struct AFX_MSGMAP {
    const AFX_MSGMAP* pBaseMap;
    const AFX_MSGMAP_ENTRY* lpEntries;
};

#define DECLARE_MESSAGE_MAP() protected:     virtual const AFX_MSGMAP* GetMessageMap() const override;     static const AFX_MSGMAP_ENTRY _messageEntries[];     static const AFX_MSGMAP messageMap;

#define BEGIN_MESSAGE_MAP(theClass, baseClass)     typedef theClass ThisClass;     const AFX_MSGMAP* theClass::GetMessageMap() const { return &theClass::messageMap; }     const AFX_MSGMAP theClass::messageMap = { &baseClass::messageMap, &theClass::_messageEntries[0] };     const AFX_MSGMAP_ENTRY theClass::_messageEntries[] = {

#define ON_BN_CLICKED(id, memberFxn)     { GX_EVENT_SIGNAL, (UINT)(id), { reinterpret_cast<void (CDialog::*)()>(memberFxn) } },

#define ON_WM_CREATE()     { WM_CREATE, 0, { reinterpret_cast<void (CDialog::*)()>(&ThisClass::OnCreate) } },

#define END_MESSAGE_MAP()     { 0, 0, { nullptr } }     };

// ============================================================================
// 4. CWnd 抽象基底クラス (動的ウィジェット生成・主要API)
// ============================================================================
class CWnd {
public:
    CWnd() : m_pWidget(nullptr), m_id(0), m_isDynamicallyAllocated(false) {}
    virtual ~CWnd() {
        if (m_isDynamicallyAllocated && m_pWidget) {
            gx_widget_delete(m_pWidget);
            tx_block_release(m_pWidget);
        }
    }

    // 派生コントロールが実装する動的生成純粋仮想関数
    virtual BOOL CreateWidget(CWnd* pParentWnd, UINT nID) = 0;

    void EnableWindow(BOOL bEnable = TRUE) {
        if (m_pWidget) {
            if (bEnable) gx_widget_status_add(m_pWidget, GX_STATUS_ENABLED);
            else gx_widget_status_remove(m_pWidget, GX_STATUS_ENABLED);
        }
    }

    void ShowWindow(int nCmdShow) {
        if (m_pWidget) {
            if (nCmdShow == 0) gx_widget_hide(m_pWidget);
            else gx_widget_show(m_pWidget);
        }
    }

    void SetWindowText(const char* lpszString) {
        if (m_pWidget) {
            gx_prompt_text_set((GX_PROMPT*)m_pWidget, (CHAR*)lpszString);
        }
    }

public:
    GX_WIDGET* m_pWidget;
    UINT       m_id;
    bool       m_isDynamicallyAllocated;
};

// ============================================================================
// 5. GUIX対応コントロール具象クラス (CButton / CEdit)
// ============================================================================
class CButton : public CWnd {
public:
    virtual BOOL CreateWidget(CWnd* pParentWnd, UINT nID) override {
        void* block_ptr = nullptr;
        if (tx_block_allocate(&g_guix_widget_pool, &block_ptr, TX_NO_WAIT) != TX_SUCCESS) return FALSE;

        GX_BUTTON* pButton = reinterpret_cast<GX_BUTTON*>(block_ptr);
        GX_RECTANGLE size = {0, 0, 100, 30};

        UINT status = gx_button_create(pButton, (CHAR*)"", pParentWnd->m_pWidget, 
                                       GX_STYLE_ENABLED | GX_STYLE_VISIBLE, nID, &size);
        if (status == GX_SUCCESS) {
            m_pWidget = (GX_WIDGET*)pButton;
            m_id = nID;
            m_isDynamicallyAllocated = true;
            return TRUE;
        }
        tx_block_release(block_ptr);
        return FALSE;
    }

    void SetCheck(int nCheck) {
        if (m_pWidget && m_pWidget->gx_widget_type == GX_TYPE_CHECKBOX) {
            if (nCheck) gx_widget_status_add(m_pWidget, GX_STATUS_SELECTED);
            else gx_widget_status_remove(m_pWidget, GX_STATUS_SELECTED);
        }
    }
};

class CEdit : public CWnd {
public:
    virtual BOOL CreateWidget(CWnd* pParentWnd, UINT nID) override {
        void* block_ptr = nullptr;
        if (tx_block_allocate(&g_guix_widget_pool, &block_ptr, TX_NO_WAIT) != TX_SUCCESS) return FALSE;

        GX_SINGLE_LINE_TEXT_INPUT* pInput = reinterpret_cast<GX_SINGLE_LINE_TEXT_INPUT*>(block_ptr);
        GX_RECTANGLE size = {0, 0, 150, 30};
        static CHAR input_buffer[64];

        UINT status = gx_single_line_text_input_create(pInput, (CHAR*)"", pParentWnd->m_pWidget, 
                                                       input_buffer, sizeof(input_buffer),
                                                       GX_STYLE_ENABLED | GX_STYLE_VISIBLE, nID, &size);
        if (status == GX_SUCCESS) {
            m_pWidget = (GX_WIDGET*)pInput;
            m_id = nID;
            m_isDynamicallyAllocated = true;
            return TRUE;
        }
        tx_block_release(block_ptr);
        return FALSE;
    }
};

// ============================================================================
// 6. DoDataExchange (DDX) メカニズム
// ============================================================================
class CDataExchange {
public:
    CDataExchange(CWnd* pDlgWnd, BOOL bSaveAndValidate) 
        : m_pDlgWnd(pDlgWnd), m_bSaveAndValidate(bSaveAndValidate) {}
    BOOL  m_bSaveAndValidate;
    CWnd* m_pDlgWnd;
};

inline void DDX_Control(CDataExchange* pDX, UINT nIDC, CWnd& rControl) {
    if (!pDX->m_bSaveAndValidate) {
        if (rControl.m_pWidget == nullptr) {
            rControl.CreateWidget(pDX->m_pDlgWnd, nIDC);
        }
    }
}

inline void DDX_Text(CDataExchange* pDX, UINT nIDC, int& value) {
    GX_PROMPT* pPrompt = nullptr;
    if (gx_widget_find(pDX->m_pDlgWnd->m_pWidget, nIDC, GX_SEARCH_DEPTH_INFINITE, (GX_WIDGET**)&pPrompt) == GX_SUCCESS) {
        if (pDX->m_bSaveAndValidate) {
            // 画面回収ロジック
        } else {
            static char buf[32];
            snprintf(buf, sizeof(buf), "%d", value);
            gx_prompt_text_set(pPrompt, buf);
        }
    }
}

// ============================================================================
// 7. CDialog 抽象クラス定義 & ライフサイクル・ルーティング実装
// ============================================================================
class CDialog : public CWnd {
public:
    CDialog(USHORT resId) : m_resId(resId), m_modalResult(IDCANCEL) {}
    virtual ~CDialog() {}

    virtual INT_PTR DoModal() {
        GX_RECTANGLE screen_size = {0, 0, 640, 480};
        gx_window_create(&m_window, (CHAR*)"MfcBridgeDialog", global_root_window, 
                         GX_STYLE_ENABLED | GX_STYLE_VISIBLE, m_resId, &screen_size);

        m_window.gx_widget_event_process_handler = (UINT (*)(GX_WIDGET *, GX_EVENT *))guix_event_bridge;
        m_window.gx_widget_user_data = reinterpret_cast<ULONG>(this);
        m_pWidget = (GX_WIDGET*)&m_window;

        UpdateData(FALSE);
        OnInitDialog();
        gx_window_execute(&m_window, global_root_window);
        return m_modalResult;
    }

    BOOL UpdateData(BOOL bSaveAndValidate = TRUE) {
        CDataExchange dx(this, bSaveAndValidate);
        DoDataExchange(&dx);
        return TRUE;
    }

    virtual BOOL PreTranslateMessage(MSG* pMsg) { return FALSE; }

    UINT WindowProc(GX_EVENT* event_ptr) {
        MSG msg;
        if (TranslateGuixEventToWindowsMsg(event_ptr, &msg)) {
            if (PreTranslateMessage(&msg)) return GX_SUCCESS; 
        }

        for (const AFX_MSGMAP* pMessageMap = GetMessageMap(); pMessageMap != nullptr; pMessageMap = pMessageMap->pBaseMap) {
            const AFX_MSGMAP_ENTRY* pEntries = pMessageMap->lpEntries;
            if (!pEntries) continue;

            for (int i = 0; pEntries[i].pfn.pfn_v_v != nullptr; i++) {
                if (pEntries[i].nEventSignal == msg.message || pEntries[i].nEventSignal == event_ptr->gx_event_type) {
                    if (pEntries[i].nEventSignal != GX_EVENT_SIGNAL || pEntries[i].nSenderId == event_ptr->gx_event_sender_id) {
                        
                        if (pEntries[i].nEventSignal == WM_CREATE) {
                            CREATESTRUCT cs = { 0 };
                            cs.cx = m_window.gx_widget_size.gx_rectangle_right - m_window.gx_widget_size.gx_rectangle_left;
                            cs.cy = m_window.gx_widget_size.gx_rectangle_bottom - m_window.gx_widget_size.gx_rectangle_top;
                            
                            int (CDialog::*pfnOnCreate)(LPCREATESTRUCT) = reinterpret_cast<int (CDialog::*)(LPCREATESTRUCT)>(pEntries[i].pfn.pfn_i_cs);
                            if ((this->*pfnOnCreate)(&cs) == -1) {
                                gx_window_close(&m_window);
                            }
                            return GX_SUCCESS;
                        } else {
                            void (CDialog::*pfn)() = pEntries[i].pfn.pfn_v_v;
                            (this->*pfn)(); 
                            return GX_SUCCESS;
                        }
                    }
                }
            }
        }

        if (event_ptr->gx_event_type == GX_EVENT_SIGNAL && event_ptr->gx_event_sender_id == IDOK) {
            OnOK();
            return GX_SUCCESS;
        }
        return gx_window_event_process(&m_window, event_ptr);
    }

protected:
    virtual void DoDataExchange(CDataExchange* pDX) {}
    virtual BOOL OnInitDialog() { return TRUE; }
    virtual int  OnCreate(LPCREATESTRUCT lpCreateStruct) { return 0; }
    
    virtual void OnOK() {
        m_modalResult = IDOK;
        gx_window_close(&m_window);
    }
    virtual void OnCancel() {
        m_modalResult = IDCANCEL;
        gx_window_close(&m_window);
    }

    virtual const AFX_MSGMAP* GetMessageMap() const = 0;
    static const AFX_MSGMAP messageMap;

private:
    USHORT       m_resId;
    GX_WINDOW    m_window;
    INT_PTR      m_modalResult;

    static UINT guix_event_bridge(GX_WINDOW* window, GX_EVENT* event_ptr) {
        CDialog* pDlg = reinterpret_cast<CDialog*>(window->gx_widget_user_data);
        if (pDlg) return pDlg->WindowProc(event_ptr);
        return gx_window_event_process(window, event_ptr);
    }

    bool TranslateGuixEventToWindowsMsg(const GX_EVENT* src, MSG* dst) {
        dst->message = 0; dst->wParam = 0; dst->lParam = 0;
        switch (src->gx_event_type) {
            case GX_EVENT_SHOW:       dst->message = WM_CREATE; return true;
            case GX_EVENT_KEY_DOWN:   dst->message = WM_KEYDOWN; dst->wParam = src->gx_event_payload.gx_event_ushortdata[0]; return true;
            case GX_EVENT_KEY_UP:     dst->message = WM_KEYUP; dst->wParam = src->gx_event_payload.gx_event_ushortdata[0]; return true;
            case GX_EVENT_TIMEOUT:    dst->message = WM_TIMER; dst->wParam = src->gx_event_payload.gx_event_ushortdata[0]; return true;
            case GX_EVENT_PEN_DOWN:   dst->message = WM_LBUTTONDOWN; dst->lParam = MAKELPARAM(src->gx_event_payload.gx_event_pointdata.gx_point_x, src->gx_event_payload.gx_event_pointdata.gx_point_y); return true;
            case GX_EVENT_PEN_UP:     dst->message = WM_LBUTTONUP; dst->lParam = MAKELPARAM(src->gx_event_payload.gx_event_pointdata.gx_point_x, src->gx_event_payload.gx_event_pointdata.gx_point_y); return true;
            case GX_EVENT_PEN_DRAG:   dst->message = WM_MOUSEMOVE; dst->lParam = MAKELPARAM(src->gx_event_payload.gx_event_pointdata.gx_point_x, src->gx_event_payload.gx_event_pointdata.gx_point_y); return true;
            case GX_EVENT_SIGNAL:     dst->message = WM_COMMAND; dst->wParam = MAKEWPARAM(src->gx_event_sender_id, BN_CLICKED); return true;
            default: return false;
        }
    }
};

inline const AFX_MSGMAP CDialog::messageMap = { nullptr, nullptr };
