# RTOS

RTOS 是以 FreeRTOS-Kernel 為基礎的入門範例專案，示範如何在 GCC_POSIX port 上建立多任務應用：producer／consumer 以 queue 傳遞資料，搭配 counting semaphore、mutex 與 event group 完成同步與統計。專案以 CMake 建置，適合作為學習 FreeRTOS 任務、佇列與同步機制的起點。

本專案是基於 FreeRTOS 官方範本（`template_configuration` 範例）的練習／範本專案，不是自寫的 RTOS；排程器與核心功能全部來自 FreeRTOS-Kernel，本 repo 只包含範例應用程式與建置設定。

## 功能特色

- FreeRTOS 排程器啟動與三個應用任務（producer、consumer、monitor）協作的多任務示範
- Producer／consumer 資料傳遞：producer 以固定週期（`vTaskDelayUntil`，每 50 ms）產生 20 筆讀數送入 queue，consumer 接收、檢查序號並累加 checksum
- 四種同步機制各司其職：queue 傳資料、counting semaphore 計數空位（bounded buffer）、mutex 保護共享統計（具優先級繼承）、event group 通知 monitor 批次與完成事件
- 自我驗證的有限示範：monitor 核對 produced == consumed、checksum 與錯誤計數，成功印出 `DEMO COMPLETE` 並以結束碼 0 結束程式，失敗印出 `DEMO FAILED` 並以非零結束碼結束，可直接作為 CI smoke test
- GitHub Actions CI（`.github/workflows/ci.yml`）：push／pull request 時於 ubuntu-latest 建置並執行 smoke test，斷言輸出含 `DEMO COMPLETE produced=20 consumed=20` 與正確 checksum，失敗即 workflow 失敗
- 靜態建立所有 kernel 物件（任務、queue、mutex、semaphore、event group 皆用 Static 版本，不依賴 heap 配置）
- CMake 建置：`GCC_POSIX` port、heap_4、SMP 範例開關（`FREERTOS_SMP_EXAMPLE`，實驗性、未驗證）
- FreeRTOS-Kernel 由 CMake `FetchContent` 於建置時取得並釘住版本（`V11.1.0`），clone 下來即可建置，不需手動準備 kernel 原始碼
- 嚴格編譯警告（kernel 與範例程式 target 皆為 `-Wall -Wextra -Wpedantic -Werror -Wconversion`）
- Stack overflow hook：偵測到堆疊溢位時印出出事的任務名稱並中止程式
- 任務與同步物件建立失敗、排程器異常返回皆有診斷輸出與非零結束碼；monitor 等待逾時亦以 `DEMO FAILED` 結束，不會無限掛住

## 前置需求

- 作業系統：Linux（POSIX port 為主機模擬 port；Windows 使用者請在 WSL2 的 Ubuntu 環境中建置，原生 Windows 不支援此 port）
- 編譯器：GCC 或 Clang（支援 C11；kernel target 以 C90 標準編譯）
- CMake 3.20 以上
- Git 與網路連線：首次建置時 `FetchContent` 會從 GitHub 下載 FreeRTOS-Kernel（`https://github.com/FreeRTOS/FreeRTOS-Kernel.git`，tag `V11.1.0`）；若已有本機 kernel 原始碼，可用 `-DFREERTOS_KERNEL_PATH=<路徑>` 改用本機版本、免下載
- POSIX threads（pthread）：Linux glibc 內建，無需另外安裝
- 無需 root 權限；不需任何實體硬體

## 建置 / 安裝

```bash
cmake -S . -B build
cmake --build build
```

建置流程說明：

1. CMake 先定義 `freertos_config` 介面函式庫，指向 `config/FreeRTOSConfig.h`。
2. `FetchContent` 下載釘版的 FreeRTOS-Kernel（`V11.1.0`，shallow clone）到 `build/_deps/`，並以 `FREERTOS_PORT=GCC_POSIX`、`FREERTOS_HEAP=4` 建置 `freertos_kernel` target。
3. 範例程式 `main.c` 連結 `freertos_kernel` 與 pthread，產出執行檔 `build/rtos_example`。

可調整的 CMake 選項：

| 選項 | 預設值 | 說明 |
|---|---|---|
| `FREERTOS_KERNEL_PATH` | （未設定） | 設定後改用本機的 FreeRTOS-Kernel 原始碼，不經 FetchContent 下載 |
| `FREERTOS_PORT` | `GCC_POSIX` | FreeRTOS port 名稱；改用其他 port 時需一併提供對應的 `FreeRTOSConfig.h` 與 toolchain |
| `FREERTOS_HEAP` | `4` | Heap 實作編號（1–5） |
| `FREERTOS_SMP_EXAMPLE` | `OFF` | `ON` 時以 `configNUMBER_OF_CORES=2` 建置 SMP 變體（實驗性，未驗證） |

## 使用方式

```bash
./build/rtos_example
```

程式啟動排程器後執行有限的多任務示範：producer 每 50 ms 產生一筆讀數（序號 0–19，值為 `seq * 37 + 11`）送入 queue，consumer 處理並累加 checksum，monitor 每 5 筆印出階段統計，全部處理完後印出 `DEMO COMPLETE` 統計行並自行結束（結束碼 0；驗證失敗為非零）。全程約 1 秒，不需手動中止。程式不接受命令列參數。

### 任務與同步架構

| 任務 | 優先權 | 職責 | 使用的同步機制 |
|---|---|---|---|
| `producer` | 2 | 每 50 ms（`vTaskDelayUntil`）產生一筆讀數，共 20 筆；送完後刪除自己 | counting semaphore 取得空位、queue 送出、mutex 更新統計 |
| `consumer` | 3 | 從 queue 接收讀數、檢查序號順序、累加 checksum；每 5 筆與完成時設定 event bit；處理完後刪除自己 | queue 接收、counting semaphore 歸還空位、mutex 更新統計、event group 設定位元 |
| `monitor` | 1 | 等待 event group 的批次／完成位元，印出階段統計；完成時核對 produced、consumed、checksum 與錯誤計數，印出 `DEMO COMPLETE`（或 `DEMO FAILED`）並結束程式 | event group 等待、mutex 讀取統計快照 |

四種同步機制的分工：queue 負責「傳資料」（按值複製結構、空時阻塞接收者）；counting semaphore 負責「計數資源」（空位數量，無持有者、無優先級繼承）；mutex 負責「互斥保護共享資料」（有持有者、具優先級繼承，避免優先級反轉）；event group 負責「等待具名條件」（批次就緒／全部完成，可等任一位元或全部位元）。`main.c` 檔頭註解有更完整的對照說明。

### 輸出範例

以下為實際執行輸出節錄（2026-12-13 於 Linux GCC_POSIX port 實測，結束碼 0；producer 與 consumer 的行序會因排程略有交錯，但統計行與 `DEMO COMPLETE` 行固定）：

```
RTOS multi-task demo: producer/consumer with queue, counting semaphore, mutex and event group
[producer] sent seq=0 value=11 tick=1
[consumer] processed seq=0 value=11 checksum=11
...
[monitor] batch: produced=5 consumed=5 checksum=425
...
[monitor] batch: produced=20 consumed=20 checksum=7250
DEMO COMPLETE produced=20 consumed=20 checksum=7250 expected_checksum=7250 order_errors=0 send_failures=0
```

`checksum=7250` 為 20 筆讀數值（`seq * 37 + 11`，seq 0–19）的總和，由程式以同一公式計算預期值再核對，不是寫死的常數。

## 專案結構

| 檔案 | 說明 |
|---|---|
| `main.c` | 範例應用程式：producer／consumer／monitor 三任務多任務示範（queue、counting semaphore、mutex、event group）、自我驗證與結束邏輯、idle/timer 任務靜態記憶體與 stack overflow hook（源自 FreeRTOS 範本，檔頭保留上游 MIT 版權標示） |
| `CMakeLists.txt` | 建置定義：`freertos_config` 介面函式庫、FetchContent 取得 FreeRTOS-Kernel、編譯警告設定 |
| `config/FreeRTOSConfig.h` | FreeRTOS 應用設定（tick 頻率、優先級數量、堆疊大小、heap 大小、啟用的同步原語與 API 等），針對 GCC_POSIX port 撰寫 |
| `.github/workflows/ci.yml` | GitHub Actions CI：建置後執行 smoke test 並以 grep 斷言 `DEMO COMPLETE` 與 checksum 輸出 |
| `.vscode/settings.json` | VS Code 設定：CMake 原始碼目錄與 IntelliSense include 路徑，皆使用 `${workspaceFolder}` 相對路徑 |
| `README.md` | 本文件 |
| `LICENSE` | MIT 授權條款 |
| `.gitignore` | 排除 CMake 建置產物與 `*Zone.Identifier` 垃圾檔 |

FreeRTOS-Kernel 的原始碼與標頭檔不在 repo 內，建置時由 FetchContent 下載至 `build/_deps/freertos-kernel-src/`。

## 運作原理

- `main()` 以靜態版本 API 建立 queue（長度 5）、counting semaphore（初始空位 5）、mutex、event group 與三個任務，逐一檢查建立結果後呼叫 `vTaskStartScheduler()` 啟動排程器；所有 kernel 物件皆不經 heap 配置。
- Producer 先以 counting semaphore 取得空位（bounded buffer 計數），再把讀數送入 queue，並在 mutex 保護下更新 `produced` 統計；以 `vTaskDelayUntil` 維持 50 ms 固定週期，送完 20 筆後刪除自己。
- Consumer 阻塞等待 queue，收到讀數後歸還空位 semaphore，在 mutex 保護下檢查序號、累加 checksum 與 `consumed`；每滿 5 筆設定 event group 的批次位元，滿 20 筆設定完成位元。
- Monitor 以 `xEventGroupWaitBits` 等待批次／完成位元（等待有逾時，連續逾時視為卡住並以 `DEMO FAILED` 結束），在 mutex 保護下複製統計快照後印出；完成時核對 produced == consumed == 20、checksum 等於公式預期值、錯誤計數為 0，印出 `DEMO COMPLETE` 後呼叫 `exit()` 結束程序。POSIX port 的任務是 pthread，故 `exit()` 可結束整個程序；移植到 bare-metal port 時需改用該平台的結束方式（例如停止其他任務後由測試框架檢查統計）。
- GCC_POSIX port 在 Linux 主機上模擬 FreeRTOS：每個任務對應一條 pthread，tick 由主機計時器訊號產生，因此可以在沒有嵌入式硬體的情況下練習與除錯排程行為。
- Idle 任務與 software timer 任務的 TCB／堆疊由應用程式以 `vApplicationGetIdleTaskMemory()` 與 `vApplicationGetTimerTaskMemory()` 提供（`configSUPPORT_STATIC_ALLOCATION=1` 的要求）；heap_4 提供動態配置所需的 heap（`configTOTAL_HEAP_SIZE` 128 KB）。
- `configCHECK_FOR_STACK_OVERFLOW=2` 開啟堆疊溢位檢查：任務堆疊填入已知樣式，context switch 時檢查是否被覆寫，溢位時呼叫 hook 印出任務名稱並中止。

## 安全與限制

- 本專案為學習範例：示範涵蓋 queue、counting semaphore、mutex 與 event group 的基本用法，但讀數是公式產生的假資料，未包含實際感測器輸入、錯誤復原策略或 software timer 應用；設定中另啟用的 queue sets、task notifications、stream buffers 尚未被範例使用。
- 示範以 `exit()` 結束程序是 POSIX port 的作法；bare-metal 環境沒有「程序」概念，移植時需改寫 monitor 的結束邏輯。
- GCC_POSIX port 是主機模擬而非即時系統：tick 精度與排程時序受 Linux 主機負載影響，不保證即時性，不可用於評估真實硬體的時序行為。
- `printf` 在任務中呼叫僅為範例方便；任務堆疊已放大為 `configMINIMAL_STACK_SIZE` 的 4 倍，但移植到真實硬體時應以 `uxTaskGetStackHighWaterMark()` 實測各任務的實際堆疊用量再調整。
- `config/FreeRTOSConfig.h` 針對 POSIX port 撰寫：移植到 MCU 時需重新檢視 `configCPU_CLOCK_HZ`、堆疊大小、`configTOTAL_HEAP_SIZE`，並補上該 port 需要的中斷優先級設定（POSIX port 不使用，故未包含）。
- SMP 變體（`FREERTOS_SMP_EXAMPLE=ON`）僅保留範本的開關接縫，未實際驗證；多任務示範亦未在 SMP 下驗證。
- 首次建置需網路下載 FreeRTOS-Kernel；離線環境請改用 `-DFREERTOS_KERNEL_PATH` 指向本機 kernel 原始碼。
- 長時間穩定性（例如連續運行數小時的資源洩漏）未驗證：示範本身為約 1 秒的有限流程。

## 測試

本專案的自動化測試是 CI smoke test（`.github/workflows/ci.yml`）：push 或 pull request 時，GitHub Actions 於 ubuntu-latest 安裝 cmake／gcc、建置專案，並在 `timeout 15s` 下執行示範程式，以 grep 斷言輸出含 `DEMO COMPLETE produced=20 consumed=20`、正確 checksum 與零錯誤計數；示範程式本身亦會自我驗證並以結束碼反映結果（`pipefail` 確保非零結束碼使 workflow 失敗）。

本機等效驗證（與 CI 相同步驟）：

```bash
cmake -S . -B build && cmake --build build
set -o pipefail
timeout 15s ./build/rtos_example | tee smoke.log
grep -q "DEMO COMPLETE produced=20 consumed=20" smoke.log
grep -q "checksum=7250 expected_checksum=7250" smoke.log
grep -q "order_errors=0 send_failures=0" smoke.log
```

預期行為：程式約 1 秒內自行結束（結束碼 0），輸出含四行 `[monitor] batch:` 階段統計與一行 `DEMO COMPLETE ...`。2026-12-13 已於 CMake 3.28.3／GCC 13.3.0（Ubuntu 24.04）以本機等效指令實測通過：configure 與 build 零警告（`-Wall -Wextra -Wpedantic -Werror -Wconversion`）、連續 5 次執行皆輸出 `DEMO COMPLETE` 且結束碼 0；另以竄改預期 checksum 的變體驗證失敗路徑會印出 `DEMO FAILED` 並以非零結束碼結束。CI workflow 本身尚未在 GitHub 上實際執行（YAML 已以解析器驗證語法，步驟與本機等效指令一致）。SMP 變體與長時間穩定性未驗證。

## 授權

本專案以 MIT 授權釋出，詳見 `LICENSE`（Copyright (c) 2026 straytale）。

FreeRTOS-Kernel 本身同為 MIT 授權（Copyright Amazon.com, Inc. and FreeRTOS contributors），建置時由 CMake FetchContent 自官方 repo（https://github.com/FreeRTOS/FreeRTOS-Kernel）取得，其授權條款見該 repo 的 `LICENSE.md`。`main.c` 源自 FreeRTOS 官方範本範例，檔頭保留上游的 MIT 版權與授權標示。
