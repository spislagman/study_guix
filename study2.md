```markdown
# MFC to GUIX 移植・ラッパーレイヤー アーキテクチャ設計書

## 1. 概要と目的

本設計書は、既存の MFC / Win32 GDI ベースで構築されたアプリケーション資産（ビジネスロジック・描画処理）を、Azure RTOS GUIX 環境へ最小限のコード修正で移植するための**互換ラッパーレイヤー（Wrapper Layer）**の構造および設計方針を定義するものである。

### 1.1 基本方針
1. **既存ロジックの非破壊化**: 呼び出し側のコードスタイルや描画パイプライン（`LoadImage` -> `SelectObject` -> `BitBlt` / `TransparentBlt` 等）を変更せず、裏側の API 呼び出しのみを GUIX ネイティブ構造へ透過的にマッピングする。
2. **16bpp ダイレクトメモリ転送**: GUIX の高レベル描画パスを通さず、`GX_PIXELMAP` のピクセルバッファ（`uint16_t*`）に対する直接メモリ操作（`memcpy` / クロマキー判定）を行い、組み込み環境において要求されるレスポンス性能を確保する。
3. **堅牢なハンドル抽象化**: Win32 の `HWND` を単純なウィジェットポインタとせず、Zオーダー用特殊定数（`HWND_TOP` / `HWND_TOPMOST`）や非描画用メッセージ窓口を吸収可能な抽象構造体として定義し、メモリ破壊やクラッシュを防ぐ。

---

## 2. 全体アーキテクチャ概要

ラッパーレイヤーは既存アプリケーションコードと GUIX フレームワークの間に位置し、Win32/MFC API の吸収、GDI 状態保持、およびフレームバッファへのダイレクト描画を担う。


```

+-------------------------------------------------------+
|              既存アプリケーションコード                  |
|   (MFC Window / Dialog / GDI Drawing Logic / CButton) |
+-------------------------------------------------------+
│ (Win32 / MFC API Call)
▼
+-------------------------------------------------------+
|                GUIX - MFC ラッパー層                  |
|  - CWnd / CDialog Wrapper                             |
|  - Message Map (WM_TIMER, WM_LBUTTONDOWN, etc.)       |
|  - GDI Object Manager (HBITMAP, HFONT, HPEN, HBRUSH)  |
|  - HDC Manager (Offscreen Canvas / 16bpp Direct Access)|
|  - Resource ID Converter (FileName -> GX_RESOURCE_ID) |
+-------------------------------------------------------+
│ (Direct 16bpp Memory Transfer)
▼
+-------------------------------------------------------+
|         GUIX Canvas Buffer / Frame Buffer             |
|              (uint16_t* Pixel Array)                  |
+-------------------------------------------------------+

```

---

## 3. コンポーネント詳細設計

### 3.1 `HWND` 抽象化構造設計
Win32 における `HWND` は画面部品（ウィジェット）の不透明ハンドルであると同時に、Zオーダー制御用の特殊フラグやメッセージ受信用窓口としても機能するため、以下のように抽象構造体として定義する。

```cpp
enum HWND_TYPE {
    HWND_TYPE_WIDGET,       // 通常の GUIX ウィジェット
    HWND_TYPE_SPECIAL,      // HWND_TOP / HWND_TOPMOST 等の特殊識別値
    HWND_TYPE_MESSAGE_ONLY  // 描画を持たないメッセージ受信用窓口
};

struct HWND__ {
    HWND_TYPE type;
    GX_WIDGET* pWidget;     // 通常ウィジェット時の GUIX ポインタ
    uintptr_t specialId;    // 特殊値バインディング ID
    uint32_t   extendedFlags;// WRAPPER_STATUS_ALWAYS_ON_TOP 等のラッパー独自状態
};

typedef struct HWND__* HWND;

// 特殊ハンドルの定数定義（不正メモリアクセス防止用インスタンス）
static struct HWND__ g_hwndTop     = { HWND_TYPE_SPECIAL, nullptr, 0, 0 };
static struct HWND__ g_hwndTopMost = { HWND_TYPE_SPECIAL, nullptr, 1, 0 };

#define HWND_TOP     (&g_hwndTop)
#define HWND_TOPMOST (&g_hwndTopMost)

```

### 3.2 ウィンドウおよびメッセージハンドリング層 (`CWnd`, `CDialog`)

* **基本構造**: すべての画面部品（`CButton`, `CDialog` 等）は `CWnd` を継承し、メンバ変数 `HWND m_hWnd` を共通で保持する。
* **ウィンドウ操作**: `SetWindowPos` 呼び出し時、`hWndInsertAfter` が `HWND_TOP` または `HWND_TOPMOST` であるかを判定し、`gx_widget_front_move` や最前面フラグ（`extendedFlags`）の設定へ分岐制御する。
* **メッセージバインディング**: GUIX のイベントキュー（`GX_EVENT`）から送出される各種イベント（`WM_TIMER`, `WM_LBUTTONDOWN` 等）を補足し、該当する `CWnd` のメッセージマップへ配送する。

### 3.3 GDI オブジェクト抽象化層 (`CGdiObject`)

すべての GDI オブジェクトは基底クラス `CGdiObject` から派生し、型ごとにポリモーフィズムおよびオーバーロードに対応する。

```
[CGdiObject] (Abstract Base Class)
   ├── CEmulatedBitmap (GX_PIXELMAP* / GX_RESOURCE_ID 保持)
   ├── CEmulatedFont   (GX_FONT* / GX_RESOURCE_ID 保持)
   ├── CEmulatedPen    (GX_COLOR, 線幅 保持)
   └── CEmulatedBrush  (GX_COLOR 保持)

```

* **リソース変換パイプライン**:
1. `LoadImage("icon.bmp", ...)` 呼び出し。
2. 内部テーブルによりファイル名から GUIX Studio 生成の `GX_RESOURCE_ID`（例: `GX_PIXELMAP_ID_ICON`）へ変換。
3. `gx_context_pixelmap_get` を実行し、`GX_PIXELMAP*` を保持した `CEmulatedBitmap` (`HBITMAP`) インスタンスを動的生成して返却。



### 3.4 コンテキストおよび 16bpp ダイレクトグラフィックス層 (`HDC`)

`HDC` 構造体（`HDC__`）は、画面コンテキストまたはオフスクリーン用 `GX_CANVAS` のバッファ情報を保持するとともに、`SelectObject` で設定された全 GDI オブジェクト（`HBITMAP`, `HFONT`, `HPEN`, `HBRUSH`）の現在の選択状態を維持する。

#### A. `BitBlt` (16bpp 高速ブロック転送)

* **処理仕様**: ソース側の `GX_PIXELMAP` から `uint16_t*` ピクセルアレイを取得し、転送先バッファへ `memcpy` で行単位一括コピー（1ピクセル＝2バイト）。
* **計算式**: `copyBytesPerRow = copyWidth * sizeof(uint16_t)`

#### B. `TransparentBlt` (16bpp クロマキー直接判定)

* **処理仕様**: 16bitカラーコード（`crTransparent`）と比較し、非透過ピクセルのみを転送先の `uint16_t*` アドレスへ直接書き込み。

---

## 4. データフロー設計 (16bpp 描画パイプライン)

```
[App Code]            [SelectObject]           [BitBlt / TransparentBlt]     [Frame Buffer (uint16_t*)]
    │                        │                            │                             │
    │ 1. SelectObject(hBmp)  │                            │                             │
    ├───────────────────────>│                            │                             │
    │                        │-- Store HBITMAP to HDC --> │                             │
    │                                                     │                             │
    │ 2. BitBlt / TransparentBlt                          │                             │
    ├────────────────────────────────────────────────────>│                             │
    │                                                     │ 3. Fetch uint16_t* Array    │
    │                                                     │    (pPixelmap->data)        │
    │                                                     │                             │
    │                                                     │ 4. Direct memcpy /          │
    │                                                     │    16bit Pixel Copy         │
    │                                                     │────────────────────────────>│

```

---

## 5. 移行リスク分析と GO サイン（品質ゲート）判定基準

本ラッパー方式による移植を進めるにあたり、想定される技術的リスクと本番採用（GOサイン）に至るクリア条件を定義する。

### 5.1 想定リスクと対策

| リスク項目 | 発生要因 | 影響度 | 対策方針 |
| --- | --- | --- | --- |
| **① メモリ破壊・クラッシュ** | 16bpp メモリ操作時の領域外アクセス / GDI 解放漏れ | **高** | 描画領域の事前バウンズチェックの徹底、およびデストラクタでの漏れなきメモリ解放。 |
| **② Z順序・表示不整合** | `HWND_TOP` / `HWND_TOPMOST` やモーダル表示の挙動差異 | **中〜高** | `HWND__` 抽象構造体の導入と `gx_widget_front_move` によるツリー末尾の動的維持。 |
| **③ イベント取りこぼし** | Windows メッセージポンプと GUIX イベントキューの差異 | **中** | イベント配送処理におけるタスク優先度とキュー容量の最適化。 |
| **④ レスポンス低下** | オフスクリーンキャンバス動的生成のオーバーヘッド | **中** | 16bpp メモリダイレクト操作（`memcpy`）による描画パスの最短化。 |

### 5.2 GO サイン（品質ゲート）判定基準

以下の 4 項目をすべて満たした段階で、本ラッパーレイヤーの移植判定を「GO（本番採用）」とする。

1. **Gate 1: 静的完全性（API 網羅）**
既存コードで使用されている全 Win32/MFC API がビルドエラーなくラッパー層で吸収され、`HWND_TOP` 等が安全に処理されていること。
2. **Gate 2: 動的健全性（メモリ・境界ガード）**
ロングラン連続駆動試験（数時間〜数日）においてメモリリークが発生せず、クリッピング領域外描画時もクラッシュしないガード処理が機能していること。
3. **Gate 3: 表示・操作の完全再現**
アイコン画像の透過描画（`TransparentBlt`）に表示異常がなく、ダイアログ表示時の背後操作抑止や Z順序が正しく制御されていること。
4. **Gate 4: パフォーマンス基準クリア**
画面描画およびボタン押下時のレスポンス性能が、従来システムと同等以上を達成していること。

```

```