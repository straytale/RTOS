# RTOS

RTOS 是以 FreeRTOS-Kernel 為基礎的入門範例專案，示範如何在 GCC_POSIX port 上以靜態方式建立任務並啟動排程器。專案以 CMake 建置，適合作為學習 FreeRTOS 任務、延遲與排程概念的起點。

本專案是基於 FreeRTOS 官方範本（`template_configuration` 範例）的練習／範本專案，不是自寫的 RTOS；排程器與核心功能全部來自 FreeRTOS-Kernel，本 repo 只包含範例應用程式與建置設定。

## 功能特色

- FreeRTOS 排程器啟動與週期性範例任務（`vTaskDelay` 延遲迴圈，每 100 ms 印出一行）
- 靜態任務建立（`xTaskCreateStatic`，不依賴 heap 配置建立任務）
- CMake 建置：`GCC_POSIX` port、heap_4、SMP 範例開關（`FREERTOS_SMP_EXAMPLE`，實驗性、未驗證）
- FreeRTOS-Kernel 由 CMake `FetchContent` 於建置時取得並釘住版本（`V11.1.0`），clone 下來即可建置，不需手動準備 kernel 原始碼
- 嚴格編譯警告（kernel target：`-Wall -Wextra -Wpedantic -Werror -Wconversion`；範例程式 target：`-Wall -Wextra -Wpedantic -Werror`）
- Stack overflow hook：偵測到堆疊溢位時印出出事的任務名稱並中止程式
- 任務建立失敗與排程器異常返回皆有診斷輸出與非零結束碼
- （規劃中）多任務通訊示範（queue、semaphore、software timer）與 CI smoke test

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

程式啟動排程器後，範例任務會每 100 ms 印出一行訊息並延遲，持續執行直到以 Ctrl+C 中止。程式不接受命令列參數。

### 輸出範例

以下為實際執行輸出（2026-12-13 於 Linux GCC_POSIX port 以 `timeout 3 ./build/rtos_example` 驗證：先印一行 `Example FreeRTOS Project`，之後約每 100 ms 印一行 `Example FreeRTOS Task`，3 秒內共 28 行，timeout 結束碼 124）：

```
Example FreeRTOS Project
Example FreeRTOS Task
Example FreeRTOS Task
Example FreeRTOS Task
```

第一行由 `main()` 在啟動排程器前印出，之後範例任務每 100 ms 印出一行 `Example FreeRTOS Task`，無限重複。

## 專案結構

| 檔案 | 說明 |
|---|---|
| `main.c` | 範例應用程式：建立靜態任務、啟動排程器、提供 idle/timer 任務的靜態記憶體與 stack overflow hook（源自 FreeRTOS 範本，檔頭保留上游 MIT 版權標示） |
| `CMakeLists.txt` | 建置定義：`freertos_config` 介面函式庫、FetchContent 取得 FreeRTOS-Kernel、編譯警告設定 |
| `config/FreeRTOSConfig.h` | FreeRTOS 應用設定（tick 頻率、優先級數量、堆疊大小、heap 大小、啟用的 API 等），針對 GCC_POSIX port 撰寫 |
| `.vscode/settings.json` | VS Code 設定：CMake 原始碼目錄與 IntelliSense include 路徑，皆使用 `${workspaceFolder}` 相對路徑 |
| `README.md` | 本文件 |
| `LICENSE` | MIT 授權條款 |
| `.gitignore` | 排除 CMake 建置產物與 `*Zone.Identifier` 垃圾檔 |

FreeRTOS-Kernel 的原始碼與標頭檔不在 repo 內，建置時由 FetchContent 下載至 `build/_deps/freertos-kernel-src/`。

## 運作原理

- `main()` 以 `xTaskCreateStatic` 靜態建立範例任務（TCB 與堆疊皆為靜態配置，不經 heap），檢查建立結果後呼叫 `vTaskStartScheduler()` 啟動排程器。
- 範例任務在無限迴圈中印出訊息，再以 `vTaskDelay(pdMS_TO_TICKS(100))` 延遲 100 ms；延遲期間任務進入 Blocked 狀態，CPU 讓給 idle 任務，tick 到期後再被喚醒。
- GCC_POSIX port 在 Linux 主機上模擬 FreeRTOS：每個任務對應一條 pthread，tick 由主機計時器訊號產生，因此可以在沒有嵌入式硬體的情況下練習與除錯排程行為。
- Idle 任務與 software timer 任務的 TCB／堆疊由應用程式以 `vApplicationGetIdleTaskMemory()` 與 `vApplicationGetTimerTaskMemory()` 提供（`configSUPPORT_STATIC_ALLOCATION=1` 的要求）；heap_4 提供動態配置所需的 heap（`configTOTAL_HEAP_SIZE` 128 KB）。
- `configCHECK_FOR_STACK_OVERFLOW=2` 開啟堆疊溢位檢查：任務堆疊填入已知樣式，context switch 時檢查是否被覆寫，溢位時呼叫 hook 印出任務名稱並中止。

## 安全與限制

- 本專案為學習範例：範例任務只印字與延遲，尚未包含任何實際應用邏輯（queue、semaphore、timer 等 API 已在設定中啟用，但範例程式未使用）。
- GCC_POSIX port 是主機模擬而非即時系統：tick 精度與排程時序受 Linux 主機負載影響，不保證即時性，不可用於評估真實硬體的時序行為。
- `printf` 在任務中呼叫僅為範例方便；任務堆疊已放大為 `configMINIMAL_STACK_SIZE` 的 4 倍，但移植到真實硬體時應以 `uxTaskGetStackHighWaterMark()` 實測各任務的實際堆疊用量再調整。
- `config/FreeRTOSConfig.h` 針對 POSIX port 撰寫：移植到 MCU 時需重新檢視 `configCPU_CLOCK_HZ`、堆疊大小、`configTOTAL_HEAP_SIZE`，並補上該 port 需要的中斷優先級設定（POSIX port 不使用，故未包含）。
- SMP 變體（`FREERTOS_SMP_EXAMPLE=ON`）僅保留範本的開關接縫，未實際驗證。
- 首次建置需網路下載 FreeRTOS-Kernel；離線環境請改用 `-DFREERTOS_KERNEL_PATH` 指向本機 kernel 原始碼。
- 本專案目前無自動化測試與 CI（見「測試」一節）。

## 測試

本專案目前沒有自動化測試套件。可用以下手動 smoke test 確認建置與執行正常：

```bash
cmake -S . -B build && cmake --build build
timeout 2s ./build/rtos_example
```

預期行為：2 秒內應看到 `Example FreeRTOS Project` 與多行 `Example FreeRTOS Task` 輸出，之後 `timeout` 會結束程式（結束碼 124 為 timeout 正常行為）。此 smoke test 為手動驗證步驟，尚未納入 CI；2026-12-13 已於 CMake 3.28.3／GCC 13.3.0（Ubuntu 24.04）實測通過（configure 與 build 皆成功、零警告）。

## 授權

本專案以 MIT 授權釋出，詳見 `LICENSE`（Copyright (c) 2026 straytale）。

FreeRTOS-Kernel 本身同為 MIT 授權（Copyright Amazon.com, Inc. and FreeRTOS contributors），建置時由 CMake FetchContent 自官方 repo（https://github.com/FreeRTOS/FreeRTOS-Kernel）取得，其授權條款見該 repo 的 `LICENSE.md`。`main.c` 源自 FreeRTOS 官方範本範例，檔頭保留上游的 MIT 版權與授權標示。
