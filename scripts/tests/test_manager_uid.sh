#!/usr/bin/env bash
# Stub test: manager UID extraction from `dumpsys package` output.
# No device needed. Sources scripts/root.sh for the real uid_from_dumpsys helper
# (the source guard makes root.sh expose helpers only and skip the chain).
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
# shellcheck source=../root.sh
. "$HERE/../root.sh"

fails=0
check() {
  local name="$1" got="$2" want="$3"

  if [ "$got" = "$want" ]; then
    echo "ok - $name"
  else
    echo "FAIL - $name: got='$got' want='$want'" >&2
    fails=$((fails + 1))
  fi
}

# dumpsys prints sharedUser (uid 1000) before the package's own userId.
# The old `sed ... | head -1` picked 1000; we must pick the app uid.
check "sharedUser before app uid" "$(printf '%s\n' \
  'Package [me.weishu.kernelsu] (abc):' \
  '  sharedUser=SharedUserSetting{xyz android.uid.system/1000}' \
  '  userId=1000' \
  '  User 0: installed=true userId=10203' | uid_from_dumpsys)" 10203

# Only a non-app uid -> nothing (caller dies instead of writing 1000).
check "no app uid" "$(printf '%s\n' '  userId=1000' | uid_from_dumpsys)" ""

# Single normal app uid.
check "single app uid" "$(printf '%s\n' '  userId=10239' | uid_from_dumpsys)" 10239

# Out-of-range values (system uid and an impossible uid) are skipped.
check "range filter" "$(printf '%s\n' \
  '  userId=9999' \
  '  userId=100000' \
  '  userId=10208' | uid_from_dumpsys)" 10208

# Multiple app uids: keep dumpsys order (first app uid wins).
check "first app uid wins" "$(printf '%s\n' \
  '  userId=10203' \
  '  userId=10208' | uid_from_dumpsys)" 10203

if [ "$fails" -ne 0 ]; then
  echo "$fails test(s) failed" >&2
  exit 1
fi
echo "all manager-uid tests passed"
