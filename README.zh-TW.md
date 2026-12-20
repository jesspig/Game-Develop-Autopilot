# Game Develop Autopilot

[![授權](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)
[![最新版本](https://img.shields.io/github/v/release/jesspig/Game-Develop-Autopilot)](https://github.com/jesspig/Game-Develop-Autopilot/releases)
[![建置狀態](https://github.com/jesspig/Game-Develop-Autopilot/actions/workflows/ci.yml/badge.svg)](https://github.com/jesspig/Game-Develop-Autopilot/actions)
[![發佈工作流程](https://github.com/jesspig/Game-Develop-Autopilot/actions/workflows/release.yml/badge.svg)](https://github.com/jesspig/Game-Develop-Autopilot/actions/workflows/release.yml)
![Godot 版本](https://img.shields.io/badge/Godot-4.7%2B-478CBF?logo=godotengine&logoColor=white)
![支援平台](https://img.shields.io/badge/platform-Windows%7CLinux%7CmacOS-lightgrey)
[![CLI](https://img.shields.io/badge/CLI-gda-原生-blue)](docs/wiki/modules/cli.md)

> **讓 AI 代理在編輯器內部建置、試玩與除錯你的 Godot 遊戲。**

[English](README.md) | [简体中文](README.zh-CN.md) | **繁體中文** | [日本語](README.ja.md) | [한국어](README.ko.md)

> 本翻譯以英文版 [README.md](README.md) 為準。

Game Develop Autopilot（GDA）是執行於 Godot 編輯器內的 **GDExtension 外掛**，透過單一本機 `gda` CLI 將即時專案暴露給 AI 代理。代理直接在引擎層操作——場景與節點、屬性、指令碼、資源、物理、算繪、音訊、導覽，以及執行中的遊戲——而不是只靠模擬點擊介面。無需設定協定或端點：外掛在本機登錄專案，圖形化編輯器開啟期間 CLI 即可發現。沒有橋接程序、沒有 HTTP 服務，也不必把錯誤訊息複製到聊天視窗。

![Demo 001](assets/demo-001.gif)

## 為什麼用 GDA

- **引擎層控制，不依賴脆弱的 UI 自動化。** 透過原生 API 編輯場景與節點、修改屬性、管理資源與指令碼、檢查編輯器狀態。
- **試玩並除錯執行中的遊戲。** 傳送輸入、截圖、執行 GDScript 評估、讀取遊戲程序日誌。
- **零客戶端設定。** 外掛在本機登錄專案，單一本機 `gda` CLI 自動發現；無需設定連接埠、協定、端點或伺服器。
- **預設安全。** 僅迴環/Unix socket、實例權杖認證、逐步確認 `--confirm`、日誌去識別化、匯出期攔截。
- **為代理而設計。** 用 `gda commands --format json` 讀取現場命令面、用 `gda driver status` 查看預設後端，並以 `gda get --scene . --property name` 這類組合指令操作；每條指令輸出 JSON 信封；內建技能書；支援 Claude Code、Cursor、Codex、OpenCode、Copilot 及任何能執行 CLI 的代理。

## 快速開始

需要 **Godot 4.7+**，並使用圖形化編輯器工作階段。

1. **安裝**——在 Godot 專案根目錄執行一鍵腳本，或依 [INSTALL.md](INSTALL.md) 採手動 Release 安裝與原始碼建置途徑。
   - macOS/Linux：

     ```bash
     curl -fsSL https://raw.githubusercontent.com/jesspig/Game-Develop-Autopilot/0.4.2/scripts/install.sh \
       | bash -s -- --version 0.4.2 --project "$PWD"
     ```

   - Windows PowerShell：

     ```powershell
     & ([scriptblock]::Create((irm https://raw.githubusercontent.com/jesspig/Game-Develop-Autopilot/0.4.2/scripts/install.ps1))) `
       -Version 0.4.2 -Project (Get-Location).Path
     ```

   安裝會將 `gda` CLI 放在 `.gda/bin/`、外掛放在 `addons/game-develop-autopilot/`、技能書放在 `.agents/skills/`，全部位於目前 Godot 專案內；不修改 `PATH`，也沒有全域安裝模式。並會在專案 `.gitignore` 加入 GDA 托管區塊；找不到 Godot 專案時停止。詳見 [INSTALL.md](INSTALL.md)。
2. **開啟你的專案**——在圖形化編輯器工作階段中，外掛會登錄專案並啟動本機 IPC 端點（Windows 為迴環 TCP，POSIX 為 Unix socket）。無頭/命令列編輯器工作階段不會提供專案。
3. 開啟場景，執行 `gda get --scene --help` 查看用法，再用 `gda get --scene . --property name` 讀取根節點名稱。
4. **提出需求**——例如「建立一個能跑能跳的玩家角色，接著試玩並修正看起來不對的地方」。

## 安全性說明

組合操作中，通常只有 `get`、`list`、`tree` 可以免確認。指定 `--resource` 或 `--managed` 時，讀取也要加 `--confirm`。使用 `--batch` 時逐步確認。 [安全契約](docs/wiki/security_contract.md)。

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
