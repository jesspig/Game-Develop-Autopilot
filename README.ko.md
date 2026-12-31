# Game Develop Autopilot

[![라이선스](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)
[![최신 릴리스](https://img.shields.io/github/v/release/jesspig/Game-Develop-Autopilot)](https://github.com/jesspig/Game-Develop-Autopilot/releases)
[![빌드](https://github.com/jesspig/Game-Develop-Autopilot/actions/workflows/ci.yml/badge.svg)](https://github.com/jesspig/Game-Develop-Autopilot/actions)
[![릴리스 워크플로](https://github.com/jesspig/Game-Develop-Autopilot/actions/workflows/release.yml/badge.svg)](https://github.com/jesspig/Game-Develop-Autopilot/actions/workflows/release.yml)
![Godot](https://img.shields.io/badge/Godot-4.7%2B-478CBF?logo=godotengine&logoColor=white)
![플랫폼](https://img.shields.io/badge/platform-Windows%7CLinux%7CmacOS-lightgrey)
[![CLI](https://img.shields.io/badge/CLI-gda-네이티브-blue)](docs/wiki/modules/cli.md)

> **AI 에이전트가 로컬 엔진 프로젝트의 범용 도구 호출 프로토콜로 빌드, 플레이테스트, 디버깅을 수행하게 하세요.**

[English](README.md) | [简体中文](README.zh-CN.md) | [繁體中文](README.zh-TW.md) | [日本語](README.ja.md) | **한국어**

> 이 번역은 영문 [README.md](README.md)를 기준으로 합니다.

Game Develop Autopilot(GDA)은 **Godot GDExtension 백엔드**와 **Unity C# 에디터 백엔드**를 갖춘 범용 로컬 도구 호출 프로토콜이며, 단일 로컬 `gda` CLI를 통해 실행 중인 프로젝트를 AI 에이전트에 노출합니다. 에이전트는 UI 클릭에만 의존하지 않고 엔진 수준에서 작업합니다. 씬과 노드, 속성, 스크립트, 리소스, 물리, 렌더링, 오디오, 내비게이션, 실행 중인 게임이 대상입니다. 프로토콜이나 엔드포인트를 설정할 필요가 없습니다. 플러그인이 프로젝트를 로컬에 등록하고, 그래픽 에디터를 열어 둔 동안 CLI가 이를 발견합니다. 브리지 프로세스도, HTTP 서버도 없으며 오류를 채팅창에 복사해 붙여넣을 필요도 없습니다.

![Demo 001](assets/demo-001.gif)

## GDA를 쓰는 이유

- **엔진 수준 제어. 취약한 UI 자동화에 의존하지 않습니다.** 네이티브 API로 씬과 노드 편집, 속성 변경, 리소스와 스크립트 관리, 에디터 상태 점검을 수행합니다.
- **실행 중인 게임을 플레이테스트하고 디버그.** 입력 전송, 스크린샷, GDScript 평가, 게임 프로세스 로그 읽기가 가능합니다.
- **클라이언트 설정 제로.** 플러그인이 프로젝트를 로컬에 등록하고 단일 로컬 `gda` CLI가 발견합니다. 포트, 프로토콜, 엔드포인트, 서버를 설정할 필요가 없습니다.
- **기본이 안전.** 루프백/Unix 소켓 전용, 인스턴스별 토큰 인증, 단계별 `--confirm`, 로그 마스킹, 내보내기 중 가드.
- **에이전트 중심.** 3단계로 `gda --help`에서 진입점을 보고 `gda discover --instances`로 루프백 인스턴스를 골라 `--backend`와 `--instance`로 대상을 고정합니다. 이어 `gda discover --format json`(또는 `gda commands --format json`)으로 `cli_version`이 포함된 현재 동작 카탈로그(`capabilities.get`이 자체 보고한 `action × dimension × input_schema`)를 얻고, `gda <action> --help`로 `confirmation`을 확인한 뒤 카탈로그 검증을 거쳐 `program.run`으로 실행합니다. 결과는 통일 JSON 봉투입니다. 내장 스킬북이 있으며 Claude Code, Cursor, Codex, OpenCode, Copilot 등 CLI를 실행할 수 있는 에이전트를 지원합니다.

## 빠른 시작

**Godot 4.7+** 그래픽 세션(Godot 백엔드) 또는 C# 브리지를 로드한 **Unity Editor**(Unity 백엔드)가 필요합니다.

1. **설치** — 프로젝트 루트에서 원클릭 스크립트를 실행합니다. Godot 또는 Unity를 자동 감지하고(`--backend` 지정 가능) CLI, 백엔드 브리지, 스킬북을 함께 설치합니다. 수동 설치 및 소스 빌드는 [INSTALL.md](INSTALL.md)를 참조하세요.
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

   설치는 `gda` CLI를 `.gda/bin/`, 플러그인을 `addons/game-develop-autopilot/`, 스킬북을 `.agents/skills/`에 배치합니다. 모두 대상 Godot 프로젝트 안에 있으며 `PATH`를 변경하지 않고 전역 설치도 없습니다. 프로젝트 `.gitignore`에 GDA 관리 블록을 추가하며, Godot 프로젝트를 찾지 못하면 중지합니다. 자세한 내용은 [INSTALL.md](INSTALL.md)를 참고하세요.
2. **프로젝트 열기** — 그래픽 에디터 세션에서는 플러그인이 프로젝트를 등록하고 로컬 IPC 엔드포인트(Windows는 루프백 TCP, POSIX는 Unix 소켓)를 시작합니다. 헤드리스/커맨드라인 에디터 세션에서는 프로젝트가 노출되지 않습니다.
3. 씬을 열고 3단계로 대상과 카탈로그를 확인하세요. `gda --help`로 진입점을 보고 `gda discover --instances`의 등록에서 `--backend`와 `--instance`를 선택한 뒤 `gda discover --format json`으로 동작 카탈로그, `gda <action> --help`로 `input_schema`와 `confirmation`을 확인하고, `gda <action> --backend NAME --instance ID --<dimension> TARGET --args JSON --confirm` 공통 형태로 호출합니다. 읽기 전용 동작에는 `--confirm`이 필요하지 않습니다.
4. **요청하기** — 예: “달리고 점프할 수 있는 플레이어 캐릭터를 만들고, 플레이테스트한 뒤 이상해 보이는 부분을 고쳐 줘.”

## 안전 참고 사항

현재 카탈로그의 `input_schema`와 `confirmation`에 비추어 동작, 차원, 대상, `--args`를 검토한 뒤 `--confirm`을 붙이세요. `CONFIRMATION_REQUIRED`와 `request_sent=false`는 미전송을 뜻하며 출력은 기본으로 마스킹됩니다. 종료 코드는 `0/1/2/3/4/130` 여섯 상태, 카탈로그 오류는 `21` 알 수 없는 action, `22` 알 수 없는 dimension, `23` 카탈로그 외 인자, `24` 카탈로그 또는 인스턴스 세대 불일치입니다. 쓰기 후 같은 대상을 읽기 전용으로 다시 확인하고, 이미 적용된 쓰기가 남을 수 있으므로 재시도 전에 현 상태를 확인하세요. [보안 계약](docs/wiki/security_contract.md)을 참고하세요.

## 문서

- [INSTALL.md](INSTALL.md) — 설치, 수동 릴리스 설치, 소스 빌드.
- [docs/wiki/](docs/wiki/index.md) — 아키텍처, 모듈, 테스트, 규칙.
- [CLI 레퍼런스](docs/wiki/modules/cli.md) — 명령, 봉투, 종료 코드.
- [조합 명령 검증](docs/wiki/tool_surface_baseline.md)
- [스킬북](docs/wiki/modules/skills.md) · [설치](INSTALL.md#b3--install-skill-books)

## 개발

플러그인은 godot-cpp를 대상으로 CMake로 빌드하고, CLI는 CMake로 빌드하는 단일 C++17 바이너리입니다(`--target gda_cli`). 저장소 devtools로 빌드, 테스트, 패키징을 수행합니다. [docs/wiki/build.md](docs/wiki/build.md)와 [tests/README.md](tests/README.md)를 참고하세요. 에이전트용 저장소 규칙은 [AGENTS.md](AGENTS.md)에 있습니다.

## 라이선스

MIT
