#!/usr/bin/env bash
set -euo pipefail

REPO="Gurotopia/LoginGurotopiaDev"
DEFAULT_LOCAL_LOGIN_URL="www.growtopia1.com:8443"
GURO_LOGIN_LISTEN="127.0.0.1:8443"

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$ROOT"

SERVER_DATA="$ROOT/server_data.php"
GURO_PID=""
TMP_DIR=""

cleanup() {
  if [ -n "$GURO_PID" ] && kill -0 "$GURO_PID" 2>/dev/null; then
    kill "$GURO_PID" 2>/dev/null || true
    wait "$GURO_PID" 2>/dev/null || true
  fi
  if [ -n "$TMP_DIR" ] && [ -d "$TMP_DIR" ]; then
    rm -rf "$TMP_DIR"
  fi
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

get_login_url() {
  if [ ! -f "$SERVER_DATA" ]; then
    return 0
  fi
  grep -m1 '^loginurl|' "$SERVER_DATA" | cut -d'|' -f2- | tr -d '\r' || true
}

set_login_url() {
  local url="$1"
  if [ ! -f "$SERVER_DATA" ]; then
    cat > "$SERVER_DATA" <<EOF
server|127.0.0.1
port|17091
type|1
type2|1
#maint|Server under maintenance. Please try again later.
loginurl|$url
meta|gurotopia
RTENDMARKERBS1001
EOF
    return 0
  fi

  local tmp
  tmp="$(mktemp)"
  awk -v url="$url" '
    BEGIN { updated = 0 }
    /^loginurl\|/ { print "loginurl|" url; updated = 1; next }
    /^RTENDMARKERBS1001/ && !updated { print "loginurl|" url; updated = 1 }
    { print }
    END { if (!updated) print "loginurl|" url }
  ' "$SERVER_DATA" > "$tmp"
  cat "$tmp" > "$SERVER_DATA"
  rm -f "$tmp"
}

install_guro_login() {
  if [ -f "$ROOT/guro-login" ]; then
    chmod +x "$ROOT/guro-login"
    echo "Using existing GuroLogin in $ROOT (delete it to re-download)."
    return 0
  fi

  local tool
  for tool in curl tar xz; do
    if ! command -v "$tool" >/dev/null 2>&1; then
      echo "Error: '$tool' is required to download and extract GuroLogin." >&2
      return 1
    fi
  done

  local arch
  arch="$(uname -m)"
  case "$arch" in
    x86_64|amd64) ;;
    *)
      echo "Error: no GuroLogin Linux release is available for architecture '$arch' (only linux-amd64)." >&2
      return 1
      ;;
  esac

  local api_url="https://api.github.com/repos/$REPO/releases/latest"
  echo "Looking up the latest GuroLogin release..."
  local release_json
  if ! release_json="$(curl -fsSL -H 'User-Agent: Gurotopia-RunScript' -H 'Accept: application/vnd.github+json' "$api_url")"; then
    echo "Error: could not fetch the latest release from https://github.com/$REPO/releases." >&2
    return 1
  fi

  local tag asset_url
  tag="$(printf '%s' "$release_json" | sed -n 's/.*"tag_name"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p' | head -n 1)"
  asset_url="$(printf '%s' "$release_json" | grep -o 'https://[^"]*linux-amd64\.tar\.xz' | head -n 1 || true)"
  if [ -z "$asset_url" ] && [ -n "$tag" ]; then
    asset_url="https://github.com/$REPO/releases/download/$tag/guro-login-$tag-linux-amd64.tar.xz"
  fi
  if [ -z "$asset_url" ]; then
    echo "Error: no Linux amd64 GuroLogin archive was found in the latest release." >&2
    return 1
  fi

  TMP_DIR="$(mktemp -d "${TMPDIR:-/tmp}/guro-login.XXXXXX")"
  local archive="$TMP_DIR/guro-login.tar.xz"
  echo "Downloading GuroLogin${tag:+ $tag}..."
  if ! curl -fL --retry 3 -o "$archive" "$asset_url"; then
    echo "Error: failed to download GuroLogin from $asset_url." >&2
    return 1
  fi

  echo "Extracting GuroLogin into $ROOT..."
  tar -xJf "$archive" -C "$ROOT"
  rm -rf "$TMP_DIR"
  TMP_DIR=""

  if [ ! -f "$ROOT/guro-login" ]; then
    echo "Error: GuroLogin extraction failed: guro-login was not found." >&2
    return 1
  fi
  chmod +x "$ROOT/guro-login"
  echo "Installed GuroLogin${tag:+ $tag}."
}

if [ -x "$ROOT/main.out" ]; then
  MAIN_BIN="$ROOT/main.out"
elif [ -x "$ROOT/main" ]; then
  MAIN_BIN="$ROOT/main"
else
  echo "Error: Gurotopia binary not found (expected main.out in $ROOT). Build it first with 'make'." >&2
  exit 1
fi

printf '\nSelect a login URL:\n'
printf '  1. LoginGurotopia Dev (recommended for local development)\n'
printf '  2. Self-hosted login URL\n'

choice=""
while true; do
  read -r -p "Select option [1]: " choice || exit 1
  choice="$(printf '%s' "$choice" | sed 's/^[[:space:]]*//;s/[[:space:]]*$//')"
  choice="${choice:-1}"
  if [ "$choice" = "1" ] || [ "$choice" = "2" ]; then
    break
  fi
  echo "Please enter 1 or 2."
done

if [ "$choice" = "1" ]; then
  install_guro_login

  current_login_url="$(get_login_url)"
  if [ "$current_login_url" != "$DEFAULT_LOCAL_LOGIN_URL" ]; then
    set_login_url "$DEFAULT_LOCAL_LOGIN_URL"
    echo "Updated server_data.php loginurl to $DEFAULT_LOCAL_LOGIN_URL"
  else
    echo "server_data.php loginurl is already $DEFAULT_LOCAL_LOGIN_URL"
  fi

  echo "Starting GuroLogin (https://$GURO_LOGIN_LISTEN)..."
  "$ROOT/guro-login" --tls --listen "$GURO_LOGIN_LISTEN" &
  GURO_PID=$!
  sleep 1
  if ! kill -0 "$GURO_PID" 2>/dev/null; then
    wait "$GURO_PID" 2>/dev/null || true
    GURO_PID=""
    echo "Error: GuroLogin exited immediately." >&2
    exit 1
  fi

  echo "Starting Gurotopia..."
  status=0
  "$MAIN_BIN" || status=$?
  exit "$status"
fi

current_login_url="$(get_login_url)"
login_url=""
while true; do
  if [ -n "$current_login_url" ]; then
    read -r -p "Login URL [$current_login_url]: " login_url || exit 1
  else
    read -r -p "Login URL: " login_url || exit 1
  fi
  login_url="$(printf '%s' "$login_url" | sed 's/^[[:space:]]*//;s/[[:space:]]*$//')"
  if [ -z "$login_url" ]; then
    login_url="$current_login_url"
  fi
  if [ -n "$login_url" ]; then
    break
  fi
  echo "Login URL cannot be empty."
done

existing_login_url="$(get_login_url)"
if [ "$existing_login_url" != "$login_url" ]; then
  set_login_url "$login_url"
  echo "Updated server_data.php loginurl to $login_url"
else
  echo "server_data.php loginurl is already $login_url"
fi

echo "Starting Gurotopia..."
status=0
"$MAIN_BIN" || status=$?
exit "$status"
