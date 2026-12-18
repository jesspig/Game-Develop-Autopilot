#!/usr/bin/env bash
set -euo pipefail

VERSION=""
PREFIX=""
PREFIX_EXPLICIT=0
SCOPE=""
NO_SKILLS=0
ARCHIVE=""
PROJECT=""
PROJECT_SOURCE=""
PROJECT_EXPLICIT=0
SKILLS_MODE=""
ZH=0
NO_PATH=0
NO_PLUGIN=0
NO_VERIFY=0
DRY_RUN=0
GITHUB_BASE="${GDA_GITHUB_BASE:-https://github.com/jesspig/Game-Develop-Autopilot/releases}"

usage() {
  printf 'usage: install.sh [--version V] [--prefix DIR] [--archive PATH] [--project DIR]\n'
  printf '                  [--scope project|global] [--skills | --skills-project | --no-skills]\n'
  printf '                  [--no-path] [--no-plugin] [--skip-checksum] [--dry-run]\n'
  printf '\n'
  printf '  --scope MODE        project (default) installs CLI, plugin, skills and data in the project\n'
  printf '                      global installs CLI to the user directory; skills remain explicit\n'
  printf '  --skip-checksum     deprecated; checksum verification is mandatory and unverified assets are never installed\n'
  printf '  --project DIR       Godot project root (contains project.godot); auto-detected from cwd\n'
  printf '  --skills            install skill books globally to ~/.agents/skills\n'
  printf '  --skills-project    install skill books into <project>/.agents/skills\n'
  printf '  --no-skills         skip skill books (project installs them locally by default)\n'
}
fail() {
  printf 'error: %s\n' "$*" >&2
  exit 2
}

write_project_marker() {
  local plugin_ready="$1" skills_ready="$2"
  [ "$SCOPE" = "project" ] || return 0
  if [ ! -f "$DATA_ROOT/.gitignore" ]; then printf '*\n' > "$DATA_ROOT/.gitignore"; fi
  if [ ! -f "$DATA_ROOT/.gdignore" ]; then : > "$DATA_ROOT/.gdignore"; fi
  local marker_tmp="$DATA_ROOT/install.json.tmp-${BASHPID}"
  cat > "$marker_tmp" <<EOF
{
  "schema_version": 1,
  "scope": "project",
  "version": "${VERSION}",
  "components": {
    "cli": true,
    "plugin": ${plugin_ready},
    "skills": ${skills_ready}
  }
}
EOF
  mv -f "$marker_tmp" "$DATA_ROOT/install.json"
}

while [ "$#" -gt 0 ]; do
  case "$1" in
    --version) VERSION="$2"; shift 2 ;;
    --prefix) PREFIX="$2"; PREFIX_EXPLICIT=1; shift 2 ;;
    --scope) SCOPE="$2"; shift 2 ;;
    --no-skills) NO_SKILLS=1; shift ;;
    --archive) ARCHIVE="$2"; shift 2 ;;
    --project) PROJECT="$2"; PROJECT_EXPLICIT=1; shift 2 ;;
    --skills)
      [ "$SKILLS_MODE" = "project" ] && fail "--skills and --skills-project are mutually exclusive"
      SKILLS_MODE="global"
      shift
      ;;
    --skills-project)
      [ "$SKILLS_MODE" = "global" ] && fail "--skills and --skills-project are mutually exclusive"
      SKILLS_MODE="project"
      shift
      ;;
    --no-path) NO_PATH=1; shift ;;
    --no-plugin) NO_PLUGIN=1; shift ;;
    --skip-checksum) NO_VERIFY=1; shift ;;
    --dry-run) DRY_RUN=1; shift ;;
    --help|-h) usage; exit 0 ;;
    *) fail "unknown option: $1" ;;
  esac
done

if [ "$NO_SKILLS" -eq 1 ] && [ -n "$SKILLS_MODE" ]; then
  fail "--no-skills cannot be combined with --skills or --skills-project"
fi
case "$SCOPE" in
  "") if [ "$PREFIX_EXPLICIT" -eq 1 ]; then SCOPE="global"; else SCOPE="project"; fi ;;
  project|global) ;;
  *) fail "--scope must be project or global" ;;
esac
if [ "$SCOPE" = "project" ] && [ "$PREFIX_EXPLICIT" -eq 1 ]; then
  fail "--prefix cannot be combined with --scope project"
fi
run() {
  if [ "$DRY_RUN" -eq 1 ]; then
    printf '[dry-run] %s\n' "$*"
  else
    "$@"
  fi
}

extract_zip() {
  local archive="$1" dest="$2" winroot="${SYSTEMROOT:-${SystemRoot:-}}"
  if command -v unzip >/dev/null 2>&1; then
    run unzip -q -o "$archive" -d "$dest"
  elif command -v bsdtar >/dev/null 2>&1; then
    run bsdtar -xf "$archive" -C "$dest"
  elif [ -n "$winroot" ] && command -v cygpath >/dev/null 2>&1 && [ -x "$(cygpath -u "$winroot")/System32/tar.exe" ]; then
    run "$(cygpath -u "$winroot")/System32/tar.exe" -xf "$(cygpath -w "$archive")" -C "$(cygpath -w "$dest")"
  elif tar --version 2>/dev/null | grep -qi bsdtar; then
    run tar -xf "$archive" -C "$dest"
  else
    fail "cannot extract ${archive##*/}: install unzip or bsdtar and retry"
  fi
}

resolve_latest() {
  local tag
  tag="$(curl -fsSL --connect-timeout 15 \
    "https://api.github.com/repos/jesspig/Game-Develop-Autopilot/releases/latest" \
    | sed -n 's/.*"tag_name": *"\([^"]*\)".*/\1/p' | head -n1)"
  if [ -z "$tag" ]; then
    fail "cannot resolve the latest release; pass --version <version>"
  fi
  printf '%s\n' "$tag"
}

normalize_dir() {
  ( cd "$1" 2>/dev/null && pwd )
}

find_project_root() {
  local dir="$1"
  while :; do
    if [ -f "$dir/project.godot" ]; then
      printf '%s\n' "$dir"
      return 0
    fi
    local parent
    parent="$(dirname "$dir")"
    if [ "$parent" = "$dir" ]; then
      return 1
    fi
    dir="$parent"
  done
}

if [ -z "$PROJECT" ] && [ -n "${GDA_PROJECT:-}" ]; then
  PROJECT="$GDA_PROJECT"
  PROJECT_EXPLICIT=1
fi

if [ "$SCOPE" = "project" ] && [ -z "$PROJECT" ] && [ "$PROJECT_EXPLICIT" -eq 0 ]; then
  if [ -f "$PWD/project.godot" ]; then
    PROJECT="$PWD"
    PROJECT_SOURCE="cwd"
  elif PROJECT="$(find_project_root "$PWD")"; then
    PROJECT_SOURCE="parent"
  else
    PROJECT=""
  fi
fi
if [ "$SCOPE" = "project" ] && [ -z "$PROJECT" ]; then
  if [ -n "${GDA_PROJECT:-}" ]; then
    fail "not a Godot project (project.godot missing): $GDA_PROJECT"
  fi
  fail "no Godot project found; run inside a project, pass --project <dir>, or explicitly choose --scope global. No files were changed."
fi
if [ "$PROJECT_EXPLICIT" -eq 1 ]; then
  PROJECT_INPUT="$PROJECT"
  PROJECT="$(normalize_dir "$PROJECT" || true)"
  if [ -z "$PROJECT" ] || [ ! -f "$PROJECT/project.godot" ]; then
    fail "not a Godot project (project.godot missing): $PROJECT_INPUT"
  fi
  PROJECT_SOURCE="explicit"
elif [ "$NO_PLUGIN" -eq 0 ] || [ "$SKILLS_MODE" = "project" ]; then
  if [ -f "$PWD/project.godot" ]; then
    PROJECT="$PWD"
    PROJECT_SOURCE="cwd"
  elif PROJECT="$(find_project_root "$PWD")"; then
    PROJECT_SOURCE="parent"
  else
    PROJECT=""
  fi
fi

if [ "$SKILLS_MODE" = "project" ] && [ -z "$PROJECT" ]; then
  fail "--skills-project requires a Godot project; pass --project <dir>"
fi
if [ "$SCOPE" = "project" ]; then
  DATA_ROOT="$PROJECT/.gda"
  PREFIX="$DATA_ROOT/bin"
  if [ -z "$SKILLS_MODE" ] && [ "$NO_SKILLS" -eq 0 ]; then
    SKILLS_MODE="project"
  fi
else
  DATA_ROOT="$HOME/.game-develop-autopilot"
  if [ -z "$PREFIX" ]; then PREFIX="$DATA_ROOT/bin"; fi
fi
if [ -z "$VERSION" ]; then
  VERSION="${GDA_VERSION:-}"
fi
if [ -z "$VERSION" ]; then
  if [ -n "$ARCHIVE" ]; then
    if [ -d "$ARCHIVE" ] && [ -f "$ARCHIVE/VERSION" ]; then
      VERSION="$(tr -d ' \t\r\n' < "$ARCHIVE/VERSION")"
    else
      fail "a version is required with --archive (--version or GDA_VERSION)"
    fi
  else
    VERSION="$(resolve_latest)"
  fi
fi
VERSION="${VERSION#v}"

detect_platform() {
  os="${GDA_TEST_UNAME_S:-$(uname -s)}"
  arch="${GDA_TEST_UNAME_M:-$(uname -m)}"
  case "$os" in
    Darwin)
      case "$arch" in
        arm64) echo "macos-arm64 tar.gz" ;;
        x86_64) echo "macos-x64 tar.gz" ;;
        *) fail "unsupported macOS arch: $arch; supported: arm64, x86_64" ;;
      esac
      ;;
    Linux)
      case "$arch" in
        x86_64) ;;
        *) fail "unsupported Linux arch: $arch; this release currently supports only x86_64; ARM64 Linux assets are not published yet" ;;
      esac
      if ldd --version 2>&1 | grep -qi musl; then
        echo "linux-x64-musl tar.gz"
      else
        echo "linux-x64 tar.gz"
      fi
      ;;
    MINGW*|MSYS*|CYGWIN*)
      echo "windows-x64 zip"
      ;;
    *)
      fail "unsupported OS: $os"
      ;;
  esac
}

PLATFORM_INFO="$(detect_platform)" || exit 2
read -r PLATFORM EXT <<<"$PLATFORM_INFO"
ASSET="gda-${VERSION}-${PLATFORM}.${EXT}"
CACHE_DIR="${DATA_ROOT}/cache/cli/${VERSION}/${PLATFORM}"

verify_checksum() {
  local file="$1" sums="$2" name="${3:-$ASSET}" expected actual
  if [ ! -f "$sums" ]; then
    fail "checksum file missing: $sums"
  fi
  expected="$(grep "  ${name}$" "$sums" | awk '{print $1}' || true)"
  if [ -z "$expected" ]; then
    if [ "$NO_VERIFY" -eq 1 ]; then
      fail "$name is not listed in $sums; --skip-checksum cannot install an unverified archive"
    fi
    fail "$name is not listed in $sums"
  fi
  if command -v sha256sum >/dev/null 2>&1; then
    actual="$(sha256sum "$file" | awk '{print $1}')"
  else
    actual="$(shasum -a 256 "$file" | awk '{print $1}')"
  fi
  if [ "$expected" != "$actual" ]; then
    fail "checksum mismatch for $name"
  fi
}

write_update_manifest() {
  local asset_path="$1" manifest_dir="${DATA_ROOT}/cache/manifests"
  local digest size fetched_at
  if command -v sha256sum >/dev/null 2>&1; then
    digest="$(sha256sum "$asset_path" | awk '{print $1}')"
  else
    digest="$(shasum -a 256 "$asset_path" | awk '{print $1}')"
  fi
  size="$(wc -c < "$asset_path" | tr -d ' ')"
  fetched_at="$(date -u +%Y-%m-%dT%H:%M:%SZ)"
  mkdir -p "$manifest_dir" || return 0
  local tmp="${manifest_dir}/cli-${VERSION}.json.$$"
  cat > "$tmp" <<EOF
{
  "artifact": "cli",
  "version": "${VERSION}",
  "source": "github",
  "asset": "${ASSET}",
  "sha256": "${digest}",
  "size": ${size},
  "platform": "${PLATFORM}",
  "lang": "",
  "fetched_at": "${fetched_at}",
  "builtin": false
}
EOF
  mv -f "$tmp" "${manifest_dir}/cli-${VERSION}.json"
}

fetch() {
  local url="$1" dest="$2"
  run mkdir -p "$(dirname "$dest")"
  if [ "$DRY_RUN" -eq 1 ]; then
    printf '[dry-run] curl -fsSL %s -o %s\n' "$url" "$dest"
    return 0
  fi
  curl -fsSL --retry 2 --connect-timeout 15 "$url" -o "$dest"
}

if [ -n "$ARCHIVE" ]; then
  if [ -d "$ARCHIVE" ]; then
    SRC="$ARCHIVE/$ASSET"
    SUMS="$ARCHIVE/sha256sums.txt"
  else
    SRC="$ARCHIVE"
    SUMS="$(dirname "$ARCHIVE")/sha256sums.txt"
  fi
  if [ ! -f "$SRC" ]; then
    fail "archive not found: $SRC"
  fi
  run mkdir -p "$CACHE_DIR"
  run cp "$SRC" "$CACHE_DIR/$ASSET"
  if [ "$DRY_RUN" -eq 0 ]; then
    verify_checksum "$CACHE_DIR/$ASSET" "$SUMS"
    write_update_manifest "$CACHE_DIR/$ASSET"
  fi
else
  ASSET_TAG=""
  for tag in "v${VERSION}" "${VERSION}"; do
    if fetch "${GITHUB_BASE}/download/${tag}/${ASSET}" "$CACHE_DIR/$ASSET"; then
      ASSET_TAG="$tag"
      break
    fi
  done
  if [ -z "$ASSET_TAG" ]; then
    fail "download failed for gda ${VERSION} (${PLATFORM}); use --archive with a local release asset"
  fi
  SUMS_URL="${GITHUB_BASE}/download/${ASSET_TAG}/sha256sums.txt"
  SUMS="$CACHE_DIR/sha256sums.txt"
  if fetch "$SUMS_URL" "$SUMS"; then
    if [ "$DRY_RUN" -eq 0 ]; then
      verify_checksum "$CACHE_DIR/$ASSET" "$CACHE_DIR/sha256sums.txt"
      write_update_manifest "$CACHE_DIR/$ASSET"
    fi
  else
    fail "cannot download $SUMS_URL; checksum manifest is required"
  fi
fi

if [ "$DRY_RUN" -eq 1 ]; then
  TARGET_LABEL="$PREFIX/gda"
  if [ "$EXT" = "zip" ]; then TARGET_LABEL="$PREFIX/gda.exe"; fi
  printf '[dry-run] install gda %s to %s\n' "$VERSION" "$TARGET_LABEL"
  if [ -n "$PROJECT" ] && [ "$NO_PLUGIN" -eq 0 ]; then
    printf '[dry-run] verify addons.zip and extract to %s/addons/game-develop-autopilot\n' "$PROJECT"
  else
    printf '[dry-run] plugin skipped\n'
  fi
  if [ "$SKILLS_MODE" = "global" ]; then
    printf '[dry-run] copy skills/ to %s/.agents/skills\n' "$HOME"
  elif [ "$SKILLS_MODE" = "project" ]; then
    printf '[dry-run] copy skills/ to %s/.agents/skills\n' "$PROJECT"
  else
    printf '[dry-run] skills skipped\n'
  fi
  if [ "$SCOPE" = "project" ]; then
    printf '[dry-run] initialize project installation at %s/.gda\n' "$PROJECT"
  fi
  exit 0
fi

UNPACK="${CACHE_DIR}/unpacked"
run rm -rf "$UNPACK"
run mkdir -p "$UNPACK"
if [ "$EXT" = "zip" ]; then
  extract_zip "$CACHE_DIR/$ASSET" "$UNPACK"
else
  run tar -xzf "$CACHE_DIR/$ASSET" -C "$UNPACK"
fi

BIN=""
for candidate in "$UNPACK/gda" "$UNPACK/gda.exe" "$UNPACK/bin/gda" "$UNPACK/bin/gda.exe"; do
  if [ -f "$candidate" ]; then BIN="$candidate"; break; fi
done
if [ -z "$BIN" ]; then
  fail "no gda binary in $UNPACK"
fi

run mkdir -p "$PREFIX"
case "$EXT" in
  zip) TARGET="$PREFIX/gda.exe" ;;
  *) TARGET="$PREFIX/gda" ;;
esac
TMP="${TARGET}.new-$$"
BACKUP=""
run cp "$BIN" "$TMP"
run chmod +x "$TMP"
if [ -f "$TARGET" ]; then
  BACKUP="${TARGET}.old-$(date +%s)-$$"
  run mv "$TARGET" "$BACKUP"
fi
if ! mv "$TMP" "$TARGET"; then
  rm -f "$TMP"
  [ -n "$BACKUP" ] || fail "failed to install new binary; no previous installation"
  if ! mv "$BACKUP" "$TARGET"; then
    fail "failed to install new binary; restore failed, backup retained at $BACKUP"
  fi
  fail "failed to install new binary; previous version was restored"
fi

if [ "$NO_PATH" -eq 0 ] && [ "$SCOPE" != "project" ]; then
  case "${SHELL:-}" in
    *zsh*) PROFILE="$HOME/.zshrc" ;;
    *bash*) PROFILE="$HOME/.bashrc" ;;
    *) PROFILE="$HOME/.profile" ;;
  esac
  PATH_MARKER="# >>> game-develop-autopilot cli >>>"
  PATH_END_MARKER="# <<< game-develop-autopilot cli <<<"
  PATH_LINE="export PATH=\"$PREFIX:\$PATH\""
  if [ -f "$PROFILE" ] && grep -Fq "$PATH_MARKER" "$PROFILE" && grep -Fq "$PATH_LINE" "$PROFILE"; then
    printf 'PATH entry already present in %s\n' "$PROFILE"
  elif [ -f "$PROFILE" ] && grep -Fq "$PREFIX" "$PROFILE"; then
    printf 'PATH entry already referenced in %s; leaving it unchanged\n' "$PROFILE"
  elif [ "$DRY_RUN" -eq 1 ]; then
    printf '[dry-run] append PATH block to %s\n' "$PROFILE"
  else
    {
      printf '\n%s\n%s\n%s\n' "$PATH_MARKER" "$PATH_LINE" "$PATH_END_MARKER"
    } >> "$PROFILE"
    printf 'updated PATH in %s\n' "$PROFILE"
  fi
fi

printf 'installed gda %s to %s\n' "$VERSION" "$TARGET"
if [ "$SCOPE" = "project" ]; then
  write_project_marker false false
  printf 'initialized project installation at %s\n' "$DATA_ROOT"
fi
if [ -n "$PROJECT" ]; then
  printf 'project: %s (%s)\n' "$PROJECT" "$PROJECT_SOURCE"
fi

if [ -n "$PROJECT" ] && [ "$NO_PLUGIN" -eq 0 ]; then
  PLUGIN_ZIP="$CACHE_DIR/addons.zip"
  if [ -d "$ARCHIVE" ] && [ -f "$ARCHIVE/addons.zip" ]; then
    run cp "$ARCHIVE/addons.zip" "$PLUGIN_ZIP"
  elif [ -n "$ARCHIVE" ]; then
    fail "addons.zip not found in --archive: $ARCHIVE"
  else
    fetch "${GITHUB_BASE}/download/${ASSET_TAG}/addons.zip" "$PLUGIN_ZIP"
  fi
  verify_checksum "$PLUGIN_ZIP" "$SUMS" "addons.zip"
  PLUGIN_UNPACK="$CACHE_DIR/addons-unpacked"
  run rm -rf "$PLUGIN_UNPACK"
  run mkdir -p "$PLUGIN_UNPACK"
  extract_zip "$PLUGIN_ZIP" "$PLUGIN_UNPACK"
  ADDON_SOURCE="$PLUGIN_UNPACK/addons/game-develop-autopilot"
  if [ ! -f "$ADDON_SOURCE/game-develop-autopilot.gdextension" ]; then
    fail "addons.zip did not contain addons/game-develop-autopilot/game-develop-autopilot.gdextension"
  fi
  run mkdir -p "$PROJECT/addons"
  ADDON_TARGET="$PROJECT/addons/game-develop-autopilot"
  STAGE="$(mktemp -d "$PROJECT/addons/.gda-install.XXXXXXXX")"
  if ! cp -R "$ADDON_SOURCE" "$STAGE/plugin" || [ ! -f "$STAGE/plugin/game-develop-autopilot.gdextension" ]; then
    rm -rf "$STAGE"
    fail "failed to stage plugin; target unchanged"
  fi
  ADDON_BACKUP=""
  if [ -d "$ADDON_TARGET" ]; then
    ADDON_BACKUP="$PROJECT/addons/.game-develop-autopilot.old-$(date +%s)-${STAGE##*.}"
    mv "$ADDON_TARGET" "$ADDON_BACKUP"
  fi
  if ! mv "$STAGE/plugin" "$ADDON_TARGET"; then
    rm -rf "$STAGE"
    [ -n "$ADDON_BACKUP" ] || fail "failed to install plugin; no previous installation"
    if [ -e "$ADDON_TARGET" ] || ! mv "$ADDON_BACKUP" "$ADDON_TARGET"; then
      fail "failed to install plugin; restore failed, backup retained at $ADDON_BACKUP"
    fi
    fail "failed to install plugin; previous version was restored"
  fi
  rmdir "$STAGE"
  printf 'installed plugin to %s\n' "$ADDON_TARGET"
elif [ -n "$PROJECT" ]; then
  printf 'plugin: skipped (--no-plugin)\n'
else
  printf 'plugin: skipped (no project.godot found; pass --project <dir>)\n'
fi

if [ -n "$SKILLS_MODE" ]; then
  if [ "$SKILLS_MODE" = "project" ]; then
    SKILLS_DIR="$PROJECT/.agents/skills"
  else
    SKILLS_DIR="$HOME/.agents/skills"
  fi
  case "$0" in
    *install.sh) SCRIPT_DIR="$(cd "$(dirname "$0")" 2>/dev/null && pwd)" ;;
    *) SCRIPT_DIR="" ;;
  esac
  SKILLS_SOURCE=""
  if [ -n "$SCRIPT_DIR" ]; then SKILLS_SOURCE="$SCRIPT_DIR/../skills"; fi
  if [ -d "$UNPACK/skills" ] && [ -f "$UNPACK/skills/gda-bootstrap/SKILL.md" ]; then
    SKILLS_SOURCE="$UNPACK/skills"
  fi
  if [ ! -f "$SKILLS_SOURCE/gda-bootstrap/SKILL.md" ]; then
    if [ -n "$ARCHIVE" ] || [ -z "${ASSET_TAG:-}" ]; then
      fail "skill books are not available at $SKILLS_SOURCE; run the installer from a source tree that contains skills/"
    fi
    SKILLS_ZIP="$CACHE_DIR/skills.zip"
    fetch "${GITHUB_BASE}/download/${ASSET_TAG}/skills.zip" "$SKILLS_ZIP"
    if [ "$DRY_RUN" -eq 0 ]; then verify_checksum "$SKILLS_ZIP" "$SUMS" "skills.zip"; fi
    SKILLS_UNPACK="$CACHE_DIR/skills-unpacked"
    rm -rf "$SKILLS_UNPACK"
    mkdir -p "$SKILLS_UNPACK"
    extract_zip "$SKILLS_ZIP" "$SKILLS_UNPACK"
    SKILLS_SOURCE="$SKILLS_UNPACK/skills"
  fi
  if [ ! -f "$SKILLS_SOURCE/gda-bootstrap/SKILL.md" ]; then
    fail "skill books are not available at $SKILLS_SOURCE"
  fi
  run mkdir -p "$SKILLS_DIR"
  for book in "$SKILLS_SOURCE"/*; do
    [ -d "$book" ] || continue
    run cp -R "$book" "$SKILLS_DIR/"
  done
  if [ ! -f "$SKILLS_DIR/gda-bootstrap/SKILL.md" ]; then
    fail "skills install did not produce $SKILLS_DIR/gda-bootstrap/SKILL.md"
  fi
  printf 'installed skills to %s\n' "$SKILLS_DIR"
else
  printf 'skills: skipped\n'
fi

if [ "$SCOPE" = "project" ]; then
  if [ "$NO_PLUGIN" -eq 0 ]; then PLUGIN_READY=true; else PLUGIN_READY=false; fi
  if [ -n "$SKILLS_MODE" ]; then SKILLS_READY=true; else SKILLS_READY=false; fi
  write_project_marker "$PLUGIN_READY" "$SKILLS_READY"
fi

printf 'next: %s --version\n' "$TARGET"
printf 'next: %s commands --format json\n' "$TARGET"
printf 'next: %s driver status\n' "$TARGET"