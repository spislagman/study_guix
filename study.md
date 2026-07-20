# GUIX-MFC ブリッジレイヤー実装ドキュメント

本ドキュメントは、既存のMFC（Microsoft Foundation Classes）資産をThreadX/GUIX環境へスムーズに移植するためのブリッジレイヤーの実装仕様です。

## 1. 対応Windowsメッセージマクロ
以下のメッセージコードに対するメッセージマップマクロおよび関数シグネチャを拡張しました。

| メッセージコード | 対応マクロ | 対応ハンドラ関数シグネチャ |
| :--- | :--- | :--- |
| `WM_CREATE` (0x0001) | `ON_WM_CREATE()` | `int OnCreate(LPCREATESTRUCT lpCreateStruct)` |
| `WM_TIMER` (0x0113) | `ON_WM_TIMER()` | `void OnTimer(UINT_PTR nIDEvent)` |
| `WM_MOUSEMOVE` (0x0200) | `ON_WM_MOUSEMOVE()` | `void OnMouseMove(UINT nFlags, CPoint point)` |
| `WM_LBUTTONDOWN` (0x0201) | `ON_WM_LBUTTONDOWN()` | `void OnLButtonDown(UINT nFlags, CPoint point)` |
| `WM_LBUTTONUP` (0x0202) | `ON_WM_LBUTTONUP()` | `void OnLButtonUp(UINT nFlags, CPoint point)` |

## 2. 追加API
- `BOOL CWnd::SetWindowPos(const CWnd* pWndInsertAfter, int x, int y, int cx, int cy, UINT nFlags)`
  - 位置移動（`SWP_NOMOVE`）、サイズ変更（`SWP_NOSIZE`）、Zオーダー（`SWP_NOZORDER`）、表示状態変更（`SWP_SHOWWINDOW` / `SWP_HIDEWINDOW`）の主要フラグに対応し、GUIXのネイティブAPIへとマッピングします。