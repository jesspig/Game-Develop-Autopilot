# Game Develop Autopilot

[![授權](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)
[![最新版本](https://img.shields.io/github/v/release/jesspig/Game-Develop-Autopilot)](https://github.com/jesspig/Game-Develop-Autopilot/releases)
[![建置狀態](https://github.com/jesspig/Game-Develop-Autopilot/actions/workflows/ci.yml/badge.svg)](https://github.com/jesspig/Game-Develop-Autopilot/actions)
[![發佈工作流程](https://github.com/jesspig/Game-Develop-Autopilot/actions/workflows/release.yml/badge.svg)](https://github.com/jesspig/Game-Develop-Autopilot/actions/workflows/release.yml)
![Godot 版本](https://img.shields.io/badge/Godot-4.7%2B-478CBF?logo=godotengine&logoColor=white)
![支援平台](https://img.shields.io/badge/platform-Windows%7CLinux%7CmacOS-lightgrey)
[![CLI](https://img.shields.io/badge/CLI-gda-原生-blue)](docs/wiki/modules/cli.md)

> **讓 AI 代理透過本機引擎工程的通用工具動作協定建置、試玩與除錯。**

[English](README.md) | [简体中文](README.zh-CN.md) | **繁體中文** | [日本語](README.ja.md) | [한국어](README.ko.md)

> 本翻譯以英文版 [README.md](README.md) 為準。

Game Develop Autopilot（GDA）是通用本機工具呼叫協定，提供 **Godot GDExtension 後端**與 **Unity C# 編輯器後端**，透過單一本機 `gda` CLI 將即時專案暴露給 AI 代理。代理直接在引擎層操作——場景與節點、屬性、指令碼、資源、物理、算繪、音訊、導覽，以及執行中的遊戲——而不是只靠模擬點擊介面。無需設定協定或端點：外掛在本機登錄專案，圖形化編輯器開啟期間 CLI 即可發現。沒有橋接程序、沒有 HTTP 服務，也不必把錯誤訊息複製到聊天視窗。

![Demo 001](assets/demo-001.gif)

## 為什麼用 GDA

- **引擎層控制，不依賴脆弱的 UI 自動化。** 透過原生 API 編輯場景與節點、修改屬性、管理資源與指令碼、檢查編輯器狀態。
- **試玩並除錯執行中的遊戲。** 傳送輸入、截圖、執行 GDScript 評估、讀取遊戲程序日誌。
- **零客戶端設定。** 外掛在本機登錄專案，單一本機 `gda` CLI 自動發現；無需設定連接埠、協定、端點或伺服器。
- **預設安全。** 僅迴環/Unix socket、實例權杖認證、逐步確認 `--confirm`、日誌去識別化、匯出期攔截。
- **為代理而設計。** 按三段式先 `gda --help` 看階段入口、`gda discover --instances` 選迴環實例並用 `--backend` 與 `--instance` 固定目標，再用 `gda discover --format json`（或 `gda commands --format json`）取含 `cli_version` 的目前動作目錄（`capabilities.get` 自報 `action × dimension × input_schema`），經 `gda <action> --help` 查 `confirmation` 後按目錄校驗並經 `program.run` 執行；每條指令輸出統一 JSON 信封；內建技能書；支援 Claude Code、Cursor、Codex、OpenCode、Copilot 及任何能執行 CLI 的代理。

## 快速開始

需要受支援的編輯器工作階段：**Godot 4.7+** 圖形化工作階段（Godot 後端），或載入 C# 橋接原始碼的 **Unity Editor**（Unity 後端）。

1. **安裝**——在專案根目錄執行一鍵腳本，自動識別 Godot 或 Unity 專案（亦可用 `--backend` 指定），一次安裝 CLI、後端橋接與專案技能；手動安裝與原始碼建置見 [INSTALL.md](INSTALL.md)。
   - macOS/Linux：

     ```bash
     curl -fsSL https://raw.githubusercontent.com/jesspig/Game-Develop-Autopilot/0.4.3/scripts/install.sh \
       | bash -s -- --version 0.4.3 --project "$PWD"
     ```

   - Windows PowerShell：

     ```powershell
     & ([scriptblock]::Create((irm https://raw.githubusercontent.com/jesspig/Game-Develop-Autopilot/0.4.3/scripts/install.ps1))) `
       -Version 0.4.3 -Project (Get-Location).Path
     ```

   安裝會將 `gda` CLI 放在 `.gda/bin/`、外掛放在 `addons/game-develop-autopilot/`、技能書放在 `.agents/skills/`，全部位於目前 Godot 專案內；不修改 `PATH`，也沒有全域安裝模式。並會在專案 `.gitignore` 加入 GDA 托管區塊；找不到 Godot 專案時停止。詳見 [INSTALL.md](INSTALL.md)。
2. **開啟你的專案**——在圖形化編輯器工作階段中，外掛會登錄專案並啟動本機 IPC 端點（Windows 為迴環 TCP，POSIX 為 Unix socket）。無頭/命令列編輯器工作階段不會提供專案。
3. 開啟場景，按三段式發現目標與目錄：先 `gda --help` 看階段入口，`gda discover --instances` 查看迴環登記並用 `--backend` 與 `--instance` 固定目標，再用 `gda discover --format json` 取動作目錄、`gda <action> --help` 查 `input_schema` 與 `confirmation`，最後按通用形態 `gda <action> --backend NAME --instance ID --<dimension> TARGET --args JSON --confirm` 呼叫；唯讀動作無需 `--confirm`。
4. **提出需求**——例如「建立一個能跑能跳的玩家角色，接著試玩並修正看起來不對的地方」。

## 安全性說明

按目前目錄的 `input_schema` 與 `confirmation` 逐項核對動作、維度、目標與 `--args` 後才加 `--confirm`；`CONFIRMATION_REQUIRED` 且 `request_sent=false` 表示未發送，輸出預設去識別化。結束碼六態 `0/1/2/3/4/130`，目錄錯誤碼 `21` 未知 action、`22` 未知 dimension、`23` 目錄外參數、`24` 目錄或實例代次失配。寫入後另發唯讀請求讀回同一目標；執行中斷前已生效的寫入可能保留，重試前先核對現場。 [安全契約](docs/wiki/security_contract.md)。

## 文件

- [INSTALL.md](INSTALL.md)——安裝、手動 Release 安裝與原始碼建置。
- [docs/wiki/](docs/wiki/index.md)——架構、模組、測試與慣例。
- [CLI 參考](docs/wiki/modules/cli.md)——指令、信封與結束碼。
- [組合指令驗證](docs/wiki/tool_surface_baseline.md)
- [技能書](docs/wiki/modules/skills.md) · [安裝](INSTALL.md#b3--install-skill-books)

## 開發

外掛以 CMake 基於 godot-cpp 建置，CLI 是 CMake 建置的單一 C++17 二進位（`--target gda_cli`）。使用儲存庫 devtools 建置、測試與封裝；見 [docs/wiki/build.md](docs/wiki/build.md) 與 [tests/README.md](tests/README.md)。面向代理的儲存庫規則見 [AGENTS.md](AGENTS.md)。

## 授權

MIT
