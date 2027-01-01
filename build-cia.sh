#!/usr/bin/env bash
# Builds PhoneOS3DS.3dsx and PhoneOS3DS.cia inside the devkitpro/devkitarm Docker image.
# Local use:  docker run --rm -v "$PWD":/src -w /src devkitpro/devkitarm bash build-cia.sh
set -euo pipefail
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
export DEVKITARM=${DEVKITARM:-$DEVKITPRO/devkitARM}
export PATH="$DEVKITPRO/tools/bin:$DEVKITARM/bin:$PATH"

dkp-pacman -Sy --noconfirm 3ds-dev
apt-get update -qq
apt-get install -y -qq curl unzip jq ca-certificates

AUTH=()
if [ -n "${GITHUB_TOKEN:-}" ]; then AUTH=(-H "Authorization: Bearer $GITHUB_TOKEN"); fi

# fetch <repo> <tag-prefix> <asset-regex>  -> prints the download URL
fetch() {
  local url
  url=$(
    curl -fsSL "${AUTH[@]}" "https://api.github.com/repos/$1/releases?per_page=50" |
      jq -r --arg p "$2" --arg r "$3" \
        '([.[] | select(.tag_name | startswith($p))][0].assets // [])[] |
         select(.name | test($r)) |
         .browser_download_url' |
      head -1
  )
  if [[ -z "$url" ]]; then
    echo "Could not find a release asset for $1 matching '$3'" >&2
    return 1
  fi
  printf '%s\n' "$url"
}

mkdir -p /tmp/tools && cd /tmp/tools
curl -fsSL "$(fetch 3DSGuy/Project_CTR makerom- 'ubuntu.*x86_64')" -o makerom.zip
unzip -oq makerom.zip
install -m755 "$(find . -type f -name makerom | head -1)" /usr/local/bin/makerom
curl -fsSL "$(fetch carstene1ns/3ds-bannertool '' 'linux\.tar\.gz$')" -o bannertool.tar.gz
tar -xzf bannertool.tar.gz
install -m755 "$(find . -type f -name bannertool | head -1)" /usr/local/bin/bannertool
cd - >/dev/null

make clean
make
make cia
ls -l PhoneOS3DS.3dsx PhoneOS3DS.cia
