#!/bin/bash
# Runs test_install.ps1 on real Windows, in the VM of the Vagrantfile here (vagrant and VirtualBox; the first start
# downloads 13 GB). The VM is stopped afterwards unless KEEP_VM=1; `vagrant destroy` in this folder deletes it.
#
#   tools/test/windows-vm/run.sh           the installer's test, with stand-ins for Steam and GOG
#   tools/test/windows-vm/run.sh --gog     installs the GOG game in the VM first (4 GB), from its installer in EU4_GOG_DIR
#                                          (default ~/personal/games/EU4_GOG)
set -euo pipefail
cd "$(dirname "$0")"
REPO=$(cd ../../.. && pwd)
GOG_DIR="${EU4_GOG_DIR:-$HOME/personal/games/EU4_GOG}" VM=eu4cp-windows
B="$HOME/personal/games/eu4cp_update_test_win.build" # the packages of update_win_test.sh
for version in 0.1.0 0.2.0; do
  zip="$B/$version/eu4cp-windows-x86_64.zip"
  if [ ! -f "$zip" ] || [ -n "$(cd "$REPO" && find src localisation gfx CMakeLists.txt -newer "$zip" -print -quit)" ]; then
    DIST="$B/$version" EU4CP_TEST_VERSION="$version" "$REPO/tools/release/package.sh" windows > /dev/null
  fi
done
STAGE=$(mktemp -d) && [ -d "$STAGE" ] || exit 1
trap 'rm -rf "${STAGE:?}"; [ -n "${KEEP_VM:-}" ] || vagrant halt > /dev/null 2>&1 || true' EXIT
chmod 755 "$STAGE"; mkdir "$STAGE/run"
cp "$REPO/install.ps1" test_install.ps1 "$GOG_DIR/windows/eu4.exe" "$STAGE/"
cp -R "$B/0.1.0" "$STAGE/old"; cp -R "$B/0.2.0" "$STAGE/new"
python3 -m zipfile -e "$STAGE/new/eu4cp-windows-x86_64.zip" "$STAGE/new/files"

if [[ $(vagrant status --machine-readable) != *,state,running* ]]; then
  # Without room for the VM, Linux kills it and other programs with it.
  free=$(awk '/^MemAvailable/ {print int($2 / 1024)}' /proc/meminfo)
  [ "$free" -ge 6144 ] || { echo "$free MB of memory free; the VM needs 6144: close some programs first" >&2; exit 2; }
  vagrant up --provider virtualbox
fi
lend() { # name, folder: read-only, until the VM stops; Windows has it as Y: after `net use Y: \\vboxsvr\name`
  VBoxManage sharedfolder remove $VM --name "$1" --transient 2> /dev/null || true
  VBoxManage sharedfolder add $VM --name "$1" --hostpath "$2" --readonly --transient
}
windows() { vagrant winrm --shell powershell --command "$1"; }
lend stage "$STAGE"
windows 'if (Test-Path C:\eu4cp) { Remove-Item C:\eu4cp -Recurse -Force }; net use Y: \\vboxsvr\stage | Out-Null; Copy-Item Y:\ C:\eu4cp -Recurse; net use Y: /delete | Out-Null'
VBoxManage sharedfolder remove $VM --name stage --transient
if [ "${1:-}" = --gog ]; then
  lend gog "$GOG_DIR"
  windows 'net use Y: \\vboxsvr\gog | Out-Null
    $setup = Get-ChildItem Y:\setup_europa_universalis_iv_*.exe | Select-Object -First 1
    $p = Start-Process $setup.FullName "/VERYSILENT","/SUPPRESSMSGBOXES","/NORESTART" -Wait -PassThru
    "GOG installer: exit code $($p.ExitCode)"; net use Y: /delete | Out-Null'
  VBoxManage sharedfolder remove $VM --name gog --transient
fi
windows 'powershell -NoProfile -ExecutionPolicy Bypass -File C:\eu4cp\test_install.ps1; exit $LASTEXITCODE'
