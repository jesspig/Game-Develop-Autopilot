# Game Develop Autopilot

[![ライセンス](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)
[![最新リリース](https://img.shields.io/github/v/release/jesspig/Game-Develop-Autopilot)](https://github.com/jesspig/Game-Develop-Autopilot/releases)
[![ビルド](https://github.com/jesspig/Game-Develop-Autopilot/actions/workflows/ci.yml/badge.svg)](https://github.com/jesspig/Game-Develop-Autopilot/actions)
[![リリースワークフロー](https://github.com/jesspig/Game-Develop-Autopilot/actions/workflows/release.yml/badge.svg)](https://github.com/jesspig/Game-Develop-Autopilot/actions/workflows/release.yml)
![Godot](https://img.shields.io/badge/Godot-4.7%2B-478CBF?logo=godotengine&logoColor=white)
![プラットフォーム](https://img.shields.io/badge/platform-Windows%7CLinux%7CmacOS-lightgrey)
[![CLI](https://img.shields.io/badge/CLI-gda-ネイティブ-blue)](docs/wiki/modules/cli.md)

> **AIエージェントがローカルエンジンプロジェクトの汎用ツール呼び出しプロトコルでビルド、プレイテスト、デバッグを行います。**

[English](README.md) | [简体中文](README.zh-CN.md) | [繁體中文](README.zh-TW.md) | **日本語** | [한국어](README.ko.md)

> 本翻訳は英語版 [README.md](README.md) を正とします。

Game Develop Autopilot (GDA) は、**Godot GDExtension バックエンド**と **Unity C# エディターバックエンド**を備えた汎用ローカルツール呼び出しプロトコルで、単一のローカル `gda` CLI を通じて実行中のプロジェクトを AI エージェントに公開します。エージェントは UI のクリックだけに頼らず、エンジンレベルで操作します。シーンとノード、プロパティ、スクリプト、リソース、物理、レンダリング、オーディオ、ナビゲーション、実行中のゲームが対象です。プロトコルやエンドポイントの設定は不要です。プラグインがプロジェクトをローカルに登録し、グラフィカルなエディターを開いている間、CLI がそれを検出します。ブリッジプロセスも HTTP サーバーもなく、エラーをチャット欄にコピー＆ペーストする必要もありません。

![デモ 001](assets/demo-001.gif)

## GDA を選ぶ理由

- **エンジンレベル制御。脆い UI 自動化に依存しません。** ネイティブ API でシーンとノードの編集、プロパティ変更、リソースとスクリプトの管理、エディター状態の検査を行います。
- **実行中のゲームをプレイテストしてデバッグ。** 入力送信、スクリーンショット、GDScript 評価、ゲームプロセスのログ読み取りが可能です。
- **クライアント設定はゼロ。** プラグインがプロジェクトをローカルに登録し、単一のローカル `gda` CLI が検出します。ポート、プロトコル、エンドポイント、サーバーの設定は不要です。
- **既定で安全。** ループバック/Unix ソケットのみ、インスタンスごとのトークン認証、ステップごとの `--confirm`、ログのマスク、エクスポート中のガード。
- **エージェント向け。** 三段式で `gda --help` から入口を確認し、`gda discover --instances` でループバックのインスタンスを選んで `--backend` と `--instance` で対象を固定します。次に `gda discover --format json`（または `gda commands --format json`）で `cli_version` 付きの現在のアクションカタログ（`capabilities.get` が自報する `action × dimension × input_schema`）を取得し、`gda <action> --help` で `confirmation` を確認してからカタログ検証の上 `program.run` で実行します。結果は統一 JSON エンベロープです。同梱のスキルブックがあり、Claude Code、Cursor、Codex、OpenCode、Copilot など CLI を実行できるエージェントに対応します。

## クイックスタート

**Godot 4.7+** のグラフィカルセッション（Godot バックエンド）、または C# ブリッジを読み込んだ **Unity Editor**（Unity バックエンド）が必要です。

1. **インストール** — プロジェクトのルートでワンクリックスクリプトを実行します。Godot または Unity を自動判別し（`--backend` も指定可）、CLI、バックエンドブリッジ、スキルブックを一括導入します。手動インストールとソースビルドは [INSTALL.md](INSTALL.md) を参照してください。
   - macOS/Linux:

     ```bash
     curl -fsSL https://raw.githubusercontent.com/jesspig/Game-Develop-Autopilot/0.4.3/scripts/install.sh \
       | bash -s -- --version 0.4.3 --project "$PWD"
     ```

   - Windows PowerShell:

     ```powershell
     & ([scriptblock]::Create((irm https://raw.githubusercontent.com/jesspig/Game-Develop-Autopilot/0.4.3/scripts/install.ps1))) `
       -Version 0.4.3 -Project (Get-Location).Path
     ```

   インストールでは `gda` CLI を `.gda/bin/`、プラグインを `addons/game-develop-autopilot/`、スキルブックを `.agents/skills/` に配置します。すべて対象 Godot プロジェクト内で、`PATH` は変更せず、グローバルインストールもありません。プロジェクトの `.gitignore` に GDA 管理ブロックを追加します。Godot プロジェクトが見つからない場合は停止します。詳細は [INSTALL.md](INSTALL.md)。
2. **プロジェクトを開く** — グラフィカルなエディターセッションでは、プラグインがプロジェクトを登録し、ローカル IPC エンドポイント（Windows はループバック TCP、POSIX は Unix ソケット）を起動します。ヘッドレス／コマンドラインのエディターセッションではプロジェクトは公開されません。
3. シーンを開き、三段式で対象とカタログを確認します。`gda --help` で入口を見て `gda discover --instances` の登録から `--backend` と `--instance` を選び、`gda discover --format json` でアクションカタログ、`gda <action> --help` で `input_schema` と `confirmation` を確認してから、`gda <action> --backend NAME --instance ID --<dimension> TARGET --args JSON --confirm` の共通形で呼び出します。読み取り専用アクションには `--confirm` は不要です。
4. **何かを作ってもらう** — 例：「走ってジャンプできるプレイヤーキャラクターを作って、プレイテストして、おかしいところを直して」。

## 安全上の注意

現在のカタログの `input_schema` と `confirmation` に照らしてアクション、ディメンション、対象、`--args` を確認してから `--confirm` を付けます。`CONFIRMATION_REQUIRED` と `request_sent=false` は未送信を意味し、出力は既定でマスクされます。終了コードは六態 `0/1/2/3/4/130`、カタログエラーは `21` 未知 action、`22` 未知 dimension、`23` カタログ外引数、`24` カタログまたはインスタンスの世代不一致です。書き込み後は同一対象を読み取り専用で再確認し、既に生效した書き込みが残る可能性があるため再試行前に現状を確認します。 [セキュリティ契約](docs/wiki/security_contract.md)を参照してください。

## ドキュメント

- [INSTALL.md](INSTALL.md) — インストール、手動リリースインストール、ソースビルド。
- [docs/wiki/](docs/wiki/index.md) — アーキテクチャ、モジュール、テスト、規約。
- [CLI リファレンス](docs/wiki/modules/cli.md) — コマンド、エンベロープ、終了コード。
- [コマンドの組み立てと検証](docs/wiki/tool_surface_baseline.md)
- [スキルブック](docs/wiki/modules/skills.md) · [インストール](INSTALL.md#b3--install-skill-books)

## 開発

プラグインは godot-cpp に対して CMake でビルドし、CLI は CMake でビルドする単一の C++17 バイナリです（`--target gda_cli`）。リポジトリの devtools でビルド、テスト、パッケージングを行います。[docs/wiki/build.md](docs/wiki/build.md) と [tests/README.md](tests/README.md) を参照してください。エージェント向けのリポジトリルールは [AGENTS.md](AGENTS.md) にあります。

## ライセンス

MIT
