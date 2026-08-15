# C++ 可編排連點器

原生桌面連點器，提供系統匣常駐、全域熱鍵、多設定檔、JSON 設定與可編輯動作序列。

## 功能

- 滑鼠移動、左/中/右/X1/X2 點擊、按下/放開與滾輪。
- 鍵盤按下、放開、點按、組合鍵與 UTF-8 文字輸入。
- 動作重複、一次執行、指定次數、無限循環、固定/隨機延遲。
- 螢幕絕對座標、相對位移、游標座標擷取與按鍵擷取。
- 全域啟停、暫停/繼續、緊急中止熱鍵。
- 系統匣背景執行、單一執行個體、開機啟動選項。
- `config.json` 可攜式保存，設定檔可匯入/匯出。

動作屬性的「後延遲」與執行模式的「循環延遲」可輸入單一數值或範圍，例如 `100-250`；按鍵動作的修飾鍵欄位接受 `Ctrl+Alt`、`Shift` 等格式。

## 建置

需求：C++20 編譯器、CMake 3.25 以上與 Windows SDK。JSON 函式庫由 CMake FetchContent 下載。

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

執行檔位於 `build/Release/autoclicker.exe`。第一次啟動會在執行檔旁建立 `config.json`。

## 預設熱鍵

| 功能 | 熱鍵 |
|---|---|
| 啟動/停止 | Ctrl+Alt+F6 |
| 暫停/繼續 | Ctrl+Alt+F7 |
| 緊急中止 | Ctrl+Alt+F8 |

熱鍵可在主視窗修改，格式例如 `Ctrl+Alt+F6`、`Shift+F9`、`VK_112`。

## 設定檔格式

```json
{
  "schema_version": 1,
  "active_profile": "default",
  "global_hotkeys": {
    "start_stop": { "modifiers": 3, "virtual_key": 117 },
    "pause_resume": { "modifiers": 3, "virtual_key": 118 },
    "panic_stop": { "modifiers": 3, "virtual_key": 119 }
  },
  "profiles": [
    {
      "id": "default",
      "name": "Default",
      "run_policy": { "mode": "once", "count": 1, "loop_delay": { "min_ms": 0, "max_ms": 0 } },
      "actions": [
        { "type": "mouse_button", "button": "left", "action": "click", "repeat_count": 1,
          "delay_after": { "min_ms": 100, "max_ms": 100 } }
      ]
    }
  ]
}
```

輸入事件送往目前桌面作用中的視窗；停止和緊急中止會釋放引擎追蹤的按鍵與滑鼠按鍵狀態。

## v2：F01-F100

v2 將平面動作升級為 `ActionGraph`，每個節點有穩定 `NodeId`、前後延遲、錯誤政策、逾時、重試與巢狀子節點。設定檔在執行開始時複製快照，因此編輯不會改寫目前執行中的流程。核心服務包含 `GraphEngine`、`TriggerBus`、`ScheduleService`、`TargetResolver`、`ConditionEvaluator`、`VariableStore`、`RunJournal`、`EventLog` 與 `VisionProvider`。

100 項功能由 `src/core/feature_catalog.h` 固定列出，設定檔 `features` 會自動補齊 F01-F100；主視窗的「F01-F100 功能」按鈕可查看目錄，命令列可切換每項功能。對應範圍如下：

- **F01-F20 流程編排**：多擊、間隔、拖曳、持續時間、線性/緩入緩出/Bezier 曲線、螢幕/視窗/Client/游標錨點、虛擬桌面、組合鍵、Scan Code/Extended Key 參數、剪貼簿/Unicode/媒體鍵、群組、迴圈、分支、隨機分支、變數、表達式、模板與 Undo/Redo。
- **F21-F40 觸發與排程**：多組熱鍵、Toggle/Hold/One-shot/DoubleTap/Sequence、滑鼠觸發、倒數、單次/每日/每週/間隔排程、日期排除、視窗/程序/剪貼簿/游標/像素/閒置事件、Debounce/Cooldown 與 Ignore/Queue/Restart/Parallel 政策。
- **F41-F60 目標與辨識**：視窗選取及標題/Class/程序篩選、附加/重新取得、視窗狀態操作、Always-on-top、Client 座標與輸入路由、GDI 截圖、失敗截圖、顏色取樣/平均/範圍、單/多模板比對、等待圖片/文字/狀態/焦點與 Dry-run 欄位。
- **F61-F80 資料與可靠性**：標籤、搜尋欄位、繼承、環境變體、節點匯入匯出、v1→v2 遷移、版本備份/還原/差異、自動保存欄位、Journal、驗證、熱鍵矩陣欄位、延遲模板、固定種子、Fake/Simulation、逾時、Retry/Backoff 與 Stop/Skip/Continue/Branch。
- **F81-F100 UI 與整合**：Dock/Theme/模式/工具列欄位、拖放/批次/剪貼簿/右鍵編輯欄位、JSON 即時格式、時間軸、進度、篩選日誌、統計、CSV/JSON 匯出、通知/音效、系統匣切換、CLI 控制、診斷與可攜式套件。

## v2 JSON 與命令列

`config.json` 會使用 `schema_version: 2`。既有 v1 檔案第一次由 v2 store 讀取時會轉換成單一 root sequence、保留舊熱鍵/循環/事件順序，並建立 `.v1-backup-*.json`；每次 v2 原子保存前另建立 `.backup-*.json`。未知頂層資料可放在 `extensions`。

```powershell
build\Release\autoclicker.exe --list-features --config build\Release\config.json
build\Release\autoclicker.exe --validate --config build\Release\config.json
build\Release\autoclicker.exe --diagnose --config build\Release\config.json
build\Release\autoclicker.exe --feature F76 --enable --set seed=1234 --config build\Release\config.json
build\Release\autoclicker.exe --simulate --profile default --duration-ms 1000 --seed 1234
build\Release\autoclicker.exe --package portable-package --config build\Release\config.json
build\Release\autoclicker.exe --restore config.json.backup-TIMESTAMP.json
build\Release\autoclicker.exe --stop
```

`--start`/`--simulate` 顯示 Run ID、估算時間軸與完成狀態；`--stop` 會將停止要求送到已在系統匣執行的主視窗。`Win32GraphEnvironment` 使用原生 `SendInput`、GDI、視窗 API、DPI-aware 虛擬桌面座標，輸出日誌與截圖到設定檔旁的資料夾。
