# calczip

Zip tools for the ClockworkPi PicoCalc's shell. For now that's `unzip`; `zip` is to come.

Needs an RP2350 board (Pico 2, Pico 2 W, Pico Plus 2 W) with [Blair Leduc's shell](https://github.com/BlairLeduc/picocalc-shell) on the card.

## Installing

Copy `unzip.uf2` to `/pico2-apps/` on the card.

## unzip

    unzip NAME.zip              unpacks it into the current folder
    unzip NAME.zip -d FOLDER    unpacks it into FOLDER, made if it isn't there
    unzip -l NAME.zip           lists what's in it
    unzip -o NAME.zip           replaces files without asking
    unzip                       lets you choose a zip from a list

`.zip` can be left off the name. In the shell's DOS flavour the options are `/L`, `/O` and `/D`.

`unzip` on its own, or started from the loader's menu, shows a list of the zip files in the current folder (or the card's top folder): Enter unpacks the one chosen beside itself, L lists what's in it, Esc goes back.

- Folders in the zip are made as they're met.
- A file that's already there is replaced only when you say so: `y`, `n`, `a` for all the rest, or `q` to stop.
- Each file is written beside its final name first and put in its place once it's whole, so a full card or a damaged zip never spoils the file it was to replace.
- Names that would climb out of the folder (`../`, or a leading `/`) are skipped.
- Files with a password, and files packed with anything but the usual deflate (or not packed at all), are skipped with a message.
- Brk stops between files.

A program the shell runs can't leave its output on the shell's screen, so unzip waits for a key before going back.

## Building

    git clone --recursive https://github.com/ctorkildson-netizen/calczip
    cd calczip
    cmake -S . -B build -G Ninja -DPICO_SDK_PATH=/path/to/pico-sdk
    ninja -C build

## Thanks and licences

calczip is MIT licensed. It uses [miniz](https://github.com/richgel999/miniz) (MIT) for the zip files, Blair Leduc's [picocalc-text-starter](https://github.com/BlairLeduc/picocalc-text-starter) drivers (MIT) and his shell's program interface (`picocalc_shell.h`, MIT), and the card setup from [picocalc-extras](https://github.com/ctorkildson-netizen/picocalc-extras).
