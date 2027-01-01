# PhoneOS 3DS

Turns a Nintendo 3DS into a phone-style device. The top screen is the "phone display" (status bar, big clock, widgets). The bottom screen is the touch UI (app grid, dock, home pill).

## What's inside
- Lock screen with slide-to-unlock (or press A)
- Home screen with 8 apps and a 4-app dock
- Status bar: clock, Wi-Fi bars, battery
- Phone (keypad, save to contacts, simulated call), Contacts, Notes (3DS keyboard, saved to SD)
- Clock + stopwatch, Calculator, Files (browse the SD card), Paint, Snake, Torch, About/Info
- Settings: accent color, 5 wallpapers, 12/24-hour clock, seconds, Exit

Note: a 3DS has no cellular modem, so "Call" only shows a simulated ringing screen.

## Controls
- Touch everything on the bottom screen
- B or the home pill = go home, SELECT = lock, START (on home/lock) = exit
- Data is saved in `sdmc:/3ds/PhoneOS/`

## Get the .cia (easiest: GitHub builds it for you)
1. Create a new GitHub repository and upload every file in this folder, keeping the folder structure. The hidden folder `.github/workflows/build.yml` must be included. On the GitHub website you can make it with Add file > Create new file, typing `.github/workflows/build.yml` as the name.
2. Open the Actions tab, run "Build CIA", then download the `PhoneOS3DS` artifact: it contains `PhoneOS3DS.cia` and `PhoneOS3DS.3dsx`.

## Or build locally
Compile with Docker (makes PhoneOS3DS.elf and .3dsx):
    docker run --rm -v "$PWD":/src -w /src devkitpro/devkitarm bash -c "dkp-pacman -Sy --noconfirm 3ds-dev && make"
then run `bash package-cia.sh` on a recent Ubuntu/Debian host to make the .cia.

With devkitPro installed (3ds-dev package), plus `makerom` and `bannertool` on PATH:
    make        # PhoneOS3DS.3dsx (run from the Homebrew Launcher)
    make cia    # PhoneOS3DS.cia  (install with FBI)

## Status
The C source was syntax-checked against stub headers only. It has not been compiled against the real libctru or run on hardware or an emulator. If the build prints an error, send it to me and I'll fix it.
