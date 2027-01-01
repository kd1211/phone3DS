#!/usr/bin/env bash
# Packages PhoneOS3DS.elf into PhoneOS3DS.cia. Runs on a normal Ubuntu host (makerom needs a recent glibc).
set -euo pipefail
mkdir -p "$HOME/bin" build /tmp/tools
export PATH="$HOME/bin:$PATH"

AUTH=()
if [ -n "${GITHUB_TOKEN:-}" ]; then AUTH=(-H "Authorization: Bearer $GITHUB_TOKEN"); fi

# fetch <repo> <tag-prefix> <asset-regex> -> prints the download URL
fetch() {
  curl -fsSL "${AUTH[@]}" "https://api.github.com/repos/$1/releases?per_page=50" |
    jq -r --arg p "$2" --arg r "$3" \
      '([.[] | select(.tag_name | startswith($p))][0].assets // [])[] | select(.name | test($r)) | .browser_download_url' |
    head -1
}

cd /tmp/tools
curl -fsSL "$(fetch 3DSGuy/Project_CTR makerom- 'ubuntu.*x86_64')" -o makerom.zip
unzip -oq makerom.zip
install -m755 "$(find . -type f -name makerom | head -1)" "$HOME/bin/makerom"
curl -fsSL "$(fetch carstene1ns/3ds-bannertool '' 'linux\.tar\.gz$')" -o bannertool.tar.gz
tar -xzf bannertool.tar.gz
install -m755 "$(find . -type f -name bannertool | head -1)" "$HOME/bin/bannertool"
cd - >/dev/null

bannertool makebanner -i meta/banner.png -a meta/audio.wav -o build/banner.bnr
bannertool makesmdh -s "PhoneOS" -l "Turn your 3DS into a phone" -p "Kdyouno" -i meta/icon.png -o build/icon.icn
makerom -f cia -o PhoneOS3DS.cia -elf PhoneOS3DS.elf -rsf meta/app.rsf -icon build/icon.icn -banner build/banner.bnr -exefslogo -target t
ls -l PhoneOS3DS.cia
