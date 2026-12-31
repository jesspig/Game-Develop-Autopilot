#!/usr/bin/env bash
set -euo pipefail

VERSION=""
BACKEND=""
NO_SKILLS=0
ARCHIVE=""
PROJECT=""
PROJECT_SOURCE=""
SKILLS_MODE=""
NO_PLUGIN=0
NO_VERIFY=0
DRY_RUN=0
GITHUB_BASE="${GDA_GITHUB_BASE:-https://github.com/jesspig/Game-Develop-Autopilot/releases}"
GDA_SKILLS=(gda-bootstrap gda-command-composition gda-project-authoring gda-project-restructure gda-runtime-verification gda-safe-operations)
GITIGNORE_BEGIN="# >>> GDA managed (project install) >>>"
GITIGNORE_END="# <<< GDA managed (project install) <<<"

usage() {
  printf 'usage: install.sh [--version V] [--archive PATH] [--project DIR] [--backend godot|unity]\n'
  printf '                  [--skills | --skills-project | --no-skills] [--no-plugin]\n'
  printf '                  [--skip-checksum] [--dry-run]\n'
  printf '\n'
  printf '  --project DIR       project root (contains project.godot or ProjectSettings/ProjectVersion.txt); auto-detected from cwd\n'
  printf '  --backend NAME      godot or unity; auto-detected from project markers when omitted\n'
  printf '  --skills            alias for --skills-project; project skills are installed by default\n'
  printf '  --skills-project    no-op alias: project skills are installed by default\n'
  printf '  --no-skills         skip project skill books\n'
  printf '  --skip-checksum     deprecated; checksum verification is mandatory and unverified assets are never installed\n'
}
fail() {
  printf 'error: %s\n' "$*" >&2
  exit 2
}
run() {
  if [ "$DRY_RUN" -eq 1 ]; then
    printf '[dry-run] %s\n' "$*"
  else
    "$@"
  fi
}

write_project_marker() {
  local plugin_ready="$1" skills_ready="$2"
  if [ -z "$PROJECT" ]; then return 0; fi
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

ensure_gitignore_block() {
  local file="$PROJECT/.gitignore" tmp text line begin=0 end=0 order=0
  local -a body=()
  if [ -e "$file" ] && [ ! -f "$file" ]; then
    fail "cannot update $file: not a regular file"
  fi
  if [ -f "$file" ]; then
    text="$(cat "$file")"
  else
    text=""
  fi
  while IFS= read -r line || [ -n "$line" ]; do
    if [ "$line" = "$GITIGNORE_BEGIN" ]; then
      begin=$((begin + 1))
      [ "$end" -eq 0 ] || fail "corrupt GDA managed block in $file: end marker before begin marker"
      order=1
      continue
    fi
    if [ "$line" = "$GITIGNORE_END" ]; then
      end=$((end + 1))
      [ "$begin" -gt 0 ] || fail "corrupt GDA managed block in $file: end marker without begin marker"
      order=0
      continue
    fi
    if [ "$order" -eq 0 ]; then body+=("$line"); fi
  done <<<"$text"
  if [ "$begin" -ne "$end" ] || [ "$begin" -gt 1 ]; then
    fail "corrupt GDA managed block in $file: expected one matched begin/end pair, found $begin/$end"
  fi
  while [ "${#body[@]}" -gt 0 ] && [ -z "${body[${#body[@]}-1]}" ]; do unset 'body[${#body[@]}-1]'; done
  tmp="${file}.gda-install-tmp-${BASHPID}"
  {
    if [ "${#body[@]}" -gt 0 ]; then
      printf '%s\n' "${body[@]}"
    fi
    printf '%s\n' "$GITIGNORE_BEGIN"
    printf '/.gda/\n'
    if [ "$BACKEND" = "unity" ]; then
      printf '/Assets/GdaUnityBridge/\n'
      printf '/Assets/.gda-install-*/\n'
      printf '/Assets/.game-develop-autopilot.old-*/\n'
    else
      printf '/addons/game-develop-autopilot/\n'
      printf '/addons/.gda-install-*/\n'
      printf '/addons/.game-develop-autopilot.old-*/\n'
    fi
    if [ "$NO_SKILLS" -eq 0 ]; then
      for skill in "${GDA_SKILLS[@]}"; do
        if [ -f "$PROJECT/.agents/skills/$skill/SKILL.md" ]; then
          printf '/.agents/skills/%s/\n' "$skill"
        fi
      done
    fi
    printf '%s\n' "$GITIGNORE_END"
  } > "$tmp"
  mv -f "$tmp" "$file"
}

while [ "$#" -gt 0 ]; do
  case "$1" in
    --version|--archive|--project|--backend)
      if [ "$#" -lt 2 ] || [ -z "$2" ]; then fail "$1 requires a value"; fi
      case "$2" in --*) fail "$1 requires a value" ;; esac
      case "$1" in
        --version) VERSION="$2" ;;
        --archive) ARCHIVE="$2" ;;
        --project) PROJECT="$2" ;;
        --backend)
          case "$2" in godot|unity) BACKEND="$2" ;; *) fail "invalid backend: $2 (expected godot or unity)" ;; esac
          ;;
      esac
      shift 2 ;;
    --skills|--skills-project) SKILLS_MODE="project"; shift ;;
    --no-skills) NO_SKILLS=1; shift ;;
    --no-plugin) NO_PLUGIN=1; shift ;;
    --skip-checksum) NO_VERIFY=1; printf 'warning: --skip-checksum is deprecated and has no effect; checksum verification is mandatory\n' >&2; shift ;;
    --dry-run) DRY_RUN=1; shift ;;
    --help|-h) usage; exit 0 ;;
    --*scope*|--*prefix*|--*path*)
      fail "global or PATH installation options are no longer supported: $1" ;;
    *) fail "unknown option: $1" ;;
  esac
done
if [ "$NO_SKILLS" -eq 1 ] && [ -n "$SKILLS_MODE" ]; then
  fail "--no-skills cannot be combined with --skills-project"
fi
if [ -n "$BACKEND" ] && [ "$BACKEND" != "godot" ] && [ "$BACKEND" != "unity" ]; then
  fail "invalid backend: $BACKEND (expected godot or unity)"
fi
if [ "$NO_SKILLS" -eq 0 ]; then SKILLS_MODE="project"; fi

normalize_dir() {
  ( cd "$1" 2>/dev/null && pwd )
}
detect_project_backend() {
  local dir="$1" godot=0 unity=0
  if [ -f "$dir/project.godot" ]; then godot=1; fi
  if [ -f "$dir/ProjectSettings/ProjectVersion.txt" ]; then unity=1; fi
  if [ "$BACKEND" = "godot" ]; then
    [ "$godot" -eq 1 ] && printf 'godot\n'
    return 0
  fi
  if [ "$BACKEND" = "unity" ]; then
    [ "$unity" -eq 1 ] && printf 'unity\n'
    return 0
  fi
  if [ "$godot" -eq 1 ] && [ "$unity" -eq 1 ]; then return 2; fi
  if [ "$godot" -eq 1 ]; then printf 'godot\n'; return 0; fi
  if [ "$unity" -eq 1 ]; then printf 'unity\n'; return 0; fi
  return 1
}

find_project_root() {
  local dir="$1" parent found rc
  while :; do
    if found="$(detect_project_backend "$dir")"; then
      if [ -n "$found" ]; then BACKEND="$found"; printf '%s\n' "$dir"; return 0; fi
    else
      rc=$?
      if [ "$rc" -eq 2 ]; then
        fail "ambiguous project root at $dir (both Godot and Unity markers); pass --backend godot|unity"
      fi
    fi
    parent="$(dirname "$dir")"
    if [ "$parent" = "$dir" ]; then return 1; fi
    dir="$parent"
  done
}

if [ -n "${GDA_PROJECT:-}" ] && [ -z "$PROJECT" ]; then PROJECT="$GDA_PROJECT"; fi
if [ -n "$PROJECT" ]; then
  project_input="$PROJECT"
  PROJECT="$(normalize_dir "$PROJECT" || true)"
  if [ -z "$PROJECT" ]; then fail "project directory not found: $project_input"; fi
  if DETECTED="$(detect_project_backend "$PROJECT")"; then
    if [ -z "$DETECTED" ] && [ -n "$BACKEND" ]; then
      OTHER="$(BACKEND="" detect_project_backend "$PROJECT" || true)"
      if [ -n "$OTHER" ] && [ "$OTHER" != "$BACKEND" ]; then
        fail "--backend $BACKEND does not match project markers ($OTHER): $project_input"
      fi
    fi
    if [ -z "$DETECTED" ]; then
      fail "not a Godot or Unity project (project.godot and ProjectSettings/ProjectVersion.txt missing): $project_input"
    fi
  else
    rc=$?
    if [ "$rc" -eq 2 ]; then fail "ambiguous project root at $project_input; pass --backend godot|unity"; fi
    fail "not a Godot or Unity project (project.godot and ProjectSettings/ProjectVersion.txt missing): $project_input"
  fi
  BACKEND="$DETECTED"
  PROJECT_SOURCE="explicit"
else
  if [ -f "$PWD/project.godot" ] || [ -f "$PWD/ProjectSettings/ProjectVersion.txt" ]; then
    PROJECT="$PWD"
    PROJECT_SOURCE="cwd"
    if ! DETECTED="$(detect_project_backend "$PROJECT")"; then
      fail "ambiguous project root at $PROJECT; pass --backend godot|unity"
    fi
    BACKEND="$DETECTED"
  elif PROJECT="$(find_project_root "$PWD")"; then
    PROJECT_SOURCE="parent"
  else
    PROJECT=""
  fi
fi
if [ -z "$PROJECT" ]; then
  fail "no Godot or Unity project found; run inside a project or pass --project <dir>. No files were changed."
fi
DATA_ROOT="$PROJECT/.gda"
PREFIX="$DATA_ROOT/bin"

resolve_latest() {
  local tag
  tag="$(curl -fsSL --connect-timeout 15 \
    "https://api.github.com/repos/jesspig/Game-Develop-Autopilot/releases/latest" \
    | sed -n 's/.*"tag_name": *"\([^"]*\)".*/\1/p' | head -n1)"
  if [ -z "$tag" ]; then fail "cannot resolve the latest release; pass --version <version>"; fi
  printf '%s\n' "$tag"
}
if [ -z "$VERSION" ]; then VERSION="${GDA_VERSION:-}"; fi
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
if ! [[ "$VERSION" =~ ^[0-9]+\.[0-9]+\.[0-9]+(-[A-Za-z0-9.-]+)?$ ]]; then
  fail "invalid version: $VERSION"
fi


validate_entry_name() {
  local archive="$1" entry="$2"
  case "$entry" in
    /*|*\\*|[A-Za-z]:*) fail "unsafe archive entry in ${archive##*/}: $entry" ;;
  esac
  case "/$entry/" in
    */../*) fail "unsafe archive entry in ${archive##*/}: $entry" ;;
  esac
}

validate_archive_entries() {
  local archive="$1" listing="" format="" winroot="${SYSTEMROOT:-${SystemRoot:-}}"
  if command -v unzip >/dev/null 2>&1; then
    listing="$(unzip -Z -v "$archive")" || fail "cannot list ${archive##*/}"
    format="zipinfo"
  elif command -v bsdtar >/dev/null 2>&1; then
    listing="$(bsdtar -tvf "$archive")" || fail "cannot list ${archive##*/}"
    format="tar"
  elif [ -n "$winroot" ] && command -v cygpath >/dev/null 2>&1 && [ -x "$(cygpath -u "$winroot")/System32/tar.exe" ]; then
    listing="$("$(cygpath -u "$winroot")/System32/tar.exe" -tvf "$(cygpath -w "$archive")")" || fail "cannot list ${archive##*/}"
    format="tar"
  elif tar --version 2>/dev/null | grep -qi bsdtar; then
    listing="$(tar -tvf "$archive")" || fail "cannot list ${archive##*/}"
    format="tar"
  else
    fail "cannot inspect entries of ${archive##*/}: install unzip or bsdtar and retry"
  fi

  local line="" entry="" attrs="" octal="" mode="" perms=""
  local in_entry=0 expect_name=0
  if [ "$format" = "zipinfo" ]; then
    while IFS= read -r line; do
      case "$line" in
        *"Central directory entry #"*) in_entry=1; expect_name=1; entry=""; continue ;;
      esac
      if [ "$in_entry" -eq 0 ]; then continue; fi
      if [ "$expect_name" -eq 1 ]; then
        case "$line" in
          ""|"---"*) continue ;;
        esac
        entry="${line#"${line%%[![:space:]]*}"}"
        entry="${entry%"${entry##*[![:space:]]}"}"
        expect_name=0
        [ -n "$entry" ] || continue
        validate_entry_name "$archive" "$entry"
        continue
      fi
      case "$line" in
        *"apparent file type: symbolic"*)
          fail "unsafe archive entry (symbolic link) in ${archive##*/}: $entry" ;;
        *"Unix file attributes ("*" octal): "*)
          octal="${line#*Unix file attributes (}"
          octal="${octal%% octal*}"
          if [[ ! "$octal" =~ ^[0-7]+$ ]]; then
            fail "cannot inspect Unix attributes of ${archive##*/}: $entry"
          fi
          mode=$((8#$octal))
          if (( (mode & 0120000) == 0120000 )); then
            fail "unsafe archive entry (symbolic link) in ${archive##*/}: $entry"
          fi
          attrs="${line#* octal): }"
          attrs="${attrs#"${attrs%%[![:space:]]*}"}"
          case "$attrs" in
            l*) fail "unsafe archive entry (symbolic link) in ${archive##*/}: $entry" ;;
          esac ;;
        *"MS-DOS file attributes ("*" hex)"*)
          octal="${line#*MS-DOS file attributes (}"
          octal="${octal%% hex*}"
          if [[ "$octal" =~ ^[0-9a-fA-F]+$ ]] && (( (0x$octal & 0x400) != 0 )); then
            fail "unsafe archive entry (reparse point) in ${archive##*/}: $entry"
          fi ;;
      esac
    done <<EOF
$listing
EOF
  else
    while IFS= read -r line; do
      [ -n "$line" ] || continue
      read -r perms _ _ _ _ _ _ _ entry <<<"$line"
      case "$perms" in
        l*|h*) fail "unsafe archive entry (symbolic link) in ${archive##*/}: $entry" ;;
      esac
      case "$entry" in
        *" -> "*) fail "unsafe archive entry (symbolic link) in ${archive##*/}: $entry" ;;
      esac
      [ -n "$entry" ] || fail "cannot inspect entries of ${archive##*/}"
      validate_entry_name "$archive" "$entry"
    done <<EOF
$listing
EOF
  fi
}

extract_zip() {
  local archive="$1" dest="$2" winroot="${SYSTEMROOT:-${SystemRoot:-}}"
  validate_archive_entries "$archive"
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
        *) fail "unsupported Linux arch: $arch; this release currently supports only x86_64" ;;
      esac
      if ldd --version 2>&1 | grep -qi musl; then echo "linux-x64-musl tar.gz"; else echo "linux-x64 tar.gz"; fi
      ;;
    MINGW*|MSYS*|CYGWIN*) echo "windows-x64 zip" ;;
    *) fail "unsupported OS: $os" ;;
  esac
}
PLATFORM_INFO="$(detect_platform)" || exit 2
read -r PLATFORM EXT <<<"$PLATFORM_INFO"
ASSET="gda-${VERSION}-${PLATFORM}.${EXT}"
CACHE_DIR="${DATA_ROOT}/cache/cli/${VERSION}/${PLATFORM}"

verify_checksum() {
  local file="$1" sums="$2" name="${3:-$ASSET}" expected actual
  if [ ! -f "$sums" ]; then fail "checksum file missing: $sums"; fi
  expected="$(awk -v name="$name" '$2 == name { print $1; exit }' "$sums" || true)"
  if [ -z "$expected" ]; then
    if [ "$NO_VERIFY" -eq 1 ]; then fail "$name is not listed in $sums; --skip-checksum cannot install an unverified archive"; fi
    fail "$name is not listed in $sums"
  fi
  if command -v sha256sum >/dev/null 2>&1; then actual="$(sha256sum "$file" | awk '{print $1}')"
  else actual="$(shasum -a 256 "$file" | awk '{print $1}')"; fi
  if [ "$expected" != "$actual" ]; then fail "checksum mismatch for $name"; fi
}

write_update_manifest() {
  local asset_path="$1" manifest_dir="${DATA_ROOT}/cache/manifests" digest size fetched_at
  if command -v sha256sum >/dev/null 2>&1; then digest="$(sha256sum "$asset_path" | awk '{print $1}')"
  else digest="$(shasum -a 256 "$asset_path" | awk '{print $1}')"; fi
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
  if [ "$DRY_RUN" -eq 1 ]; then printf '[dry-run] curl -fsSL %s -o %s\n' "$url" "$dest"; return 0; fi
  curl -fsSL --retry 2 --connect-timeout 15 "$url" -o "$dest"
}

if [ -n "$ARCHIVE" ]; then
  if [ -d "$ARCHIVE" ]; then SRC="$ARCHIVE/$ASSET"; SUMS="$ARCHIVE/sha256sums.txt";
  else SRC="$ARCHIVE"; SUMS="$(dirname "$ARCHIVE")/sha256sums.txt"; fi
  if [ ! -f "$SRC" ]; then fail "archive not found: $SRC"; fi
  run mkdir -p "$CACHE_DIR"
  run cp "$SRC" "$CACHE_DIR/$ASSET"
  if [ "$DRY_RUN" -eq 0 ]; then verify_checksum "$CACHE_DIR/$ASSET" "$SUMS"; write_update_manifest "$CACHE_DIR/$ASSET"; fi
else
  ASSET_TAG=""
  for tag in "v${VERSION}" "${VERSION}"; do
    if fetch "${GITHUB_BASE}/download/${tag}/${ASSET}" "$CACHE_DIR/$ASSET"; then ASSET_TAG="$tag"; break; fi
  done
  if [ -z "$ASSET_TAG" ]; then fail "download failed for gda ${VERSION} (${PLATFORM}); use --archive with a local release asset"; fi
  SUMS_URL="${GITHUB_BASE}/download/${ASSET_TAG}/sha256sums.txt"
  SUMS="$CACHE_DIR/sha256sums.txt"
  if fetch "$SUMS_URL" "$SUMS"; then
    if [ "$DRY_RUN" -eq 0 ]; then verify_checksum "$CACHE_DIR/$ASSET" "$CACHE_DIR/sha256sums.txt"; write_update_manifest "$CACHE_DIR/$ASSET"; fi
  else
    fail "cannot download $SUMS_URL; checksum manifest is required"
  fi
fi

EXTRACT_SOURCE="$CACHE_DIR/$ASSET"
VERIFIED_COPY=""
if [ "$DRY_RUN" -eq 0 ]; then
  VERIFIED_COPY="$CACHE_DIR/.verified-$ASSET.$$"
  run cp "$CACHE_DIR/$ASSET" "$VERIFIED_COPY"
  verify_checksum "$VERIFIED_COPY" "$SUMS"
  EXTRACT_SOURCE="$VERIFIED_COPY"
fi

if [ "$DRY_RUN" -eq 1 ]; then
  TARGET_LABEL="$PREFIX/gda"
  if [ "$EXT" = "zip" ]; then TARGET_LABEL="$PREFIX/gda.exe"; fi
  printf '[dry-run] install gda %s to %s\n' "$VERSION" "$TARGET_LABEL"
  if [ "$NO_PLUGIN" -eq 0 ]; then
    if [ "$BACKEND" = "unity" ]; then
      printf '[dry-run] verify addons.zip and extract Unity bridge to %s/Assets/GdaUnityBridge\n' "$PROJECT"
    else
      printf '[dry-run] verify addons.zip and extract to %s/addons/game-develop-autopilot\n' "$PROJECT"
    fi
  else printf '[dry-run] plugin skipped\n'; fi
  if [ "$SKILLS_MODE" = "project" ]; then
    printf '[dry-run] copy skills/ to %s/.agents/skills\n' "$PROJECT"
  else printf '[dry-run] skills skipped\n'; fi
  printf '[dry-run] initialize project installation at %s/.gda\n' "$PROJECT"
  exit 0
fi

mkdir -p "$DATA_ROOT" || fail "cannot prepare $DATA_ROOT"
LOCK_DIR="$DATA_ROOT/.install.lock"
if ! mkdir "$LOCK_DIR" 2>/dev/null; then
  fail "another install is already running for $PROJECT (lock: $LOCK_DIR)"
fi
LOCK_CREATED=1
UNPACK=""
PLUGIN_UNPACK=""
SKILLS_UNPACK=""
cleanup_install() {
  for dir in "$UNPACK" "$PLUGIN_UNPACK" "$SKILLS_UNPACK"; do
    if [ -n "$dir" ] && [ -d "$dir" ] && [ ! -L "$dir" ]; then rm -rf "$dir" 2>/dev/null || true; fi
  done
  if [ "${LOCK_CREATED:-0}" -eq 1 ]; then rmdir "$LOCK_DIR" 2>/dev/null || true; fi
}
trap cleanup_install EXIT
mkdir -p "$CACHE_DIR" || fail "cannot prepare $CACHE_DIR"
UNPACK="$(mktemp -d "${CACHE_DIR}/unpacked.XXXXXXXX")" || fail "cannot create unpack directory"
validate_archive_entries "$EXTRACT_SOURCE"
if [ "$EXT" = "zip" ]; then extract_zip "$EXTRACT_SOURCE" "$UNPACK"; else run tar -xzf "$EXTRACT_SOURCE" -C "$UNPACK"; fi
if [ "$DRY_RUN" -eq 0 ]; then rm -f "$VERIFIED_COPY"; fi
BIN=""
for candidate in "$UNPACK/gda" "$UNPACK/gda.exe" "$UNPACK/bin/gda" "$UNPACK/bin/gda.exe"; do
  if [ -f "$candidate" ]; then BIN="$candidate"; break; fi
done
if [ -z "$BIN" ]; then fail "no gda binary in $UNPACK"; fi

case "$EXT" in zip) TARGET="$PREFIX/gda.exe" ;; *) TARGET="$PREFIX/gda" ;; esac

install_cli_binary() {
  run mkdir -p "$PREFIX"
  TMP="${TARGET}.new-$$"
  BACKUP=""
  run cp "$BIN" "$TMP"
  run chmod +x "$TMP"
  if [ -f "$TARGET" ]; then BACKUP="${TARGET}.old-$(date +%s)-$$"; run mv "$TARGET" "$BACKUP"; fi
  if ! mv "$TMP" "$TARGET"; then
    rm -f "$TMP"
    [ -n "$BACKUP" ] || fail "failed to install new binary; no previous installation"
    if ! mv "$BACKUP" "$TARGET"; then fail "failed to install new binary; restore failed, backup retained at $BACKUP"; fi
    fail "failed to install new binary; previous version was restored"
  fi
  printf 'installed gda %s to %s\n' "$VERSION" "$TARGET"
  printf 'project: %s (%s)\n' "$PROJECT" "$PROJECT_SOURCE"
}

SKILLS_SOURCE=""
SKILLS_DIR="$PROJECT/.agents/skills"
if [ "$SKILLS_MODE" = "project" ]; then
  SELF="${BASH_SOURCE[0]:-$0}"
  case "$SELF" in
    *install.sh) SCRIPT_DIR="$(cd "$(dirname "$SELF")" 2>/dev/null && pwd)" ;;
    *) SCRIPT_DIR="" ;;
  esac
  if [ -f "$SUMS" ] && grep -q '  skills\.zip$' "$SUMS"; then
    SKILLS_ZIP="$CACHE_DIR/skills.zip"
    if [ -d "$ARCHIVE" ] && [ -f "$ARCHIVE/skills.zip" ]; then run cp "$ARCHIVE/skills.zip" "$SKILLS_ZIP"
    elif [ -n "$ARCHIVE" ]; then fail "skills.zip not found in --archive: $ARCHIVE"
    else fetch "${GITHUB_BASE}/download/${ASSET_TAG}/skills.zip" "$SKILLS_ZIP"; fi
    verify_checksum "$SKILLS_ZIP" "$SUMS" "skills.zip"
    SKILLS_UNPACK="$(mktemp -d "${CACHE_DIR}/skills-unpacked.XXXXXXXX")" || fail "cannot create skills unpack directory"
    extract_zip "$SKILLS_ZIP" "$SKILLS_UNPACK"
    SKILLS_SOURCE="$SKILLS_UNPACK/skills"
  else
    if [ -d "$UNPACK/skills" ] && [ -f "$UNPACK/skills/gda-bootstrap/SKILL.md" ]; then SKILLS_SOURCE="$UNPACK/skills"; fi
    if [ ! -f "$SKILLS_SOURCE/gda-bootstrap/SKILL.md" ] && [ -n "$SCRIPT_DIR" ]; then
      SKILLS_SOURCE="$SCRIPT_DIR/../skills"
    fi
  fi
  if [ ! -f "$SKILLS_SOURCE/gda-bootstrap/SKILL.md" ]; then
    fail "skill books are not available at $SKILLS_SOURCE; run the installer from a source tree that contains skills/"
  fi
fi

PLUGIN_READY=false
if [ "$NO_PLUGIN" -eq 0 ]; then
  PLUGIN_ZIP="$CACHE_DIR/addons.zip"
  if [ -d "$ARCHIVE" ] && [ -f "$ARCHIVE/addons.zip" ]; then run cp "$ARCHIVE/addons.zip" "$PLUGIN_ZIP"
  elif [ -n "$ARCHIVE" ]; then fail "addons.zip not found in --archive: $ARCHIVE"
  else fetch "${GITHUB_BASE}/download/${ASSET_TAG}/addons.zip" "$PLUGIN_ZIP"; fi
  verify_checksum "$PLUGIN_ZIP" "$SUMS" "addons.zip"
  PLUGIN_UNPACK="$(mktemp -d "${CACHE_DIR}/addons-unpacked.XXXXXXXX")" || fail "cannot create plugin unpack directory"
  extract_zip "$PLUGIN_ZIP" "$PLUGIN_UNPACK"
  if [ "$BACKEND" = "unity" ]; then
    UNITY_SOURCE="$PLUGIN_UNPACK/unity/GdaUnityBridge"
    if [ ! -f "$UNITY_SOURCE/Protocol/GcpServer.cs" ] || [ ! -f "$UNITY_SOURCE/Editor/GdaUnityBootstrap.cs" ]; then
      fail "addons.zip did not contain unity/GdaUnityBridge/Protocol and Editor sources"
    fi
    run mkdir -p "$PROJECT/Assets"
    UNITY_TARGET="$PROJECT/Assets/GdaUnityBridge"
    STAGE="$(mktemp -d "$PROJECT/Assets/.gda-install.XXXXXXXX")"
    if ! cp -R "$UNITY_SOURCE" "$STAGE/bridge" || [ ! -f "$STAGE/bridge/Protocol/GcpServer.cs" ]; then
      rm -rf "$STAGE"
      fail "failed to stage Unity bridge; target unchanged"
    fi
    UNITY_BACKUP=""
    if [ -d "$UNITY_TARGET" ]; then
      UNITY_BACKUP="$PROJECT/Assets/.game-develop-autopilot.old-$(date +%s)-${STAGE##*.}"
      mv "$UNITY_TARGET" "$UNITY_BACKUP"
    fi
    if ! mv "$STAGE/bridge" "$UNITY_TARGET"; then
      rm -rf "$STAGE"
      [ -n "$UNITY_BACKUP" ] || fail "failed to install Unity bridge; no previous installation"
      if [ -e "$UNITY_TARGET" ] || ! mv "$UNITY_BACKUP" "$UNITY_TARGET"; then
        fail "failed to install Unity bridge; restore failed, backup retained at $UNITY_BACKUP"
      fi
      fail "failed to install Unity bridge; previous version was restored"
    fi
    rmdir "$STAGE"
    PLUGIN_READY=true
    printf 'installed Unity bridge to %s\n' "$UNITY_TARGET"
  else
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
  PLUGIN_READY=true
  printf 'installed plugin to %s\n' "$ADDON_TARGET"
  fi
else
  printf 'plugin: skipped (--no-plugin)\n'
fi

SKILLS_READY=false
if [ "$SKILLS_MODE" = "project" ]; then
  run mkdir -p "$SKILLS_DIR"
  for book in "$SKILLS_SOURCE"/*; do
    [ -d "$book" ] || continue
    run cp -R "$book" "$SKILLS_DIR/"
  done
  if [ ! -f "$SKILLS_DIR/gda-bootstrap/SKILL.md" ]; then
    fail "skills install did not produce $SKILLS_DIR/gda-bootstrap/SKILL.md"
  fi
  SKILLS_READY=true
  printf 'installed skills to %s\n' "$SKILLS_DIR"
else
  printf 'skills: skipped\n'
fi

install_cli_binary
write_project_marker "$PLUGIN_READY" "$SKILLS_READY"
ensure_gitignore_block
printf 'updated GDA managed block in %s/.gitignore\n' "$PROJECT"
printf 'initialized project installation at %s\n' "$DATA_ROOT"
printf 'next: %s --version\n' "$TARGET"
printf 'next: %s commands --format json\n' "$TARGET"
printf 'next: %s discover --instances\n' "$TARGET"