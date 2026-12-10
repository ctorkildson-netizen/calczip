# calczip

Zip tools for the ClockworkPi PicoCalc's shell: `unzip` and `zip`.

Needs an RP2350 board (Pico 2, Pico 2 W, Pico Plus 2 W) with [Blair Leduc's shell](https://github.com/BlairLeduc/picocalc-shell) on the card.

## Installing

Copy `unzip.uf2` and `zip.uf2` to `/pico2-apps/` on the card.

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

## zip

    zip NAME.zip FILE...        packs the files (* and ? choose several)
    zip -r NAME.zip FOLDER      packs the folder, and the folders in it
    zip -o NAME.zip FILE...     replaces NAME.zip without asking
    zip                         lets you choose a file or folder from a list

`.zip` is added to the name if it has no ending of its own. In the shell's DOS flavour the options are `/R` and `/O`.

- zip makes a new zip each time. One that's already there is replaced only when you say so.
- The zip is written beside its final name and put in its place once it's whole.
- Names in the zip are as you typed them from the current folder, with any leading `/` dropped, and each file keeps its date. Folders are kept too, empty ones included.
- In the list, Enter packs the file chosen into `NAME.zip` beside it, and Z packs the highlighted file or folder.
- Brk stops between files, and no zip is left behind.

A program the shell runs can't leave its output on the shell's screen, so both wait for a key before going back.

## Building

    git clone --recursive https://github.com/ctorkildson-netizen/calczip
    cd calczip
    cmake -S . -B build -G Ninja -DPICO_SDK_PATH=/path/to/pico-sdk
    ninja -C build

## Thanks and licences

calczip is MIT licensed. It uses [miniz](https://github.com/richgel999/miniz) (MIT) to read and write the zip files, Blair Leduc's [picocalc-text-starter](https://github.com/BlairLeduc/picocalc-text-starter) drivers (MIT) and his shell's program interface (`picocalc_shell.h`, MIT), and the card setup and file picker from [picocalc-extras](https://github.com/ctorkildson-netizen/picocalc-extras).
