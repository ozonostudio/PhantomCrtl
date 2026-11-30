# PhantomCtrl for Switch Lite

This fork of [KazekiKitten's PhantomCtrl](https://github.com/KazekiKitten/PhantomCrtl) adds HID and HDLS diagnostics and documents a controller setup that worked on a Switch Lite running firmware 22.5.0 with Atmosphère 1.11.2 in emuMMC. In Mario Kart 8 Deluxe local multiplayer, the built-in controls were player 1 and one wireless controller was player 2. The same setup worked on a repeat test.

## Controller setup

1. With the PhantomCtrl module stopped, connect the wireless controller and return to HOME.
2. Start PhantomCtrl from the Ultrahand Sysmodules menu and check that its overlay shows `Enabled: ON` and `Attached`.
3. Open Mario Kart 8 Deluxe directly and select local multiplayer.

The Switch **Change Grip/Order** screen can remove the virtual controller if PhantomCtrl is running. This behavior was also observed with the original release. If the virtual controller disappears, return to HOME with the wireless controller connected and restart the module from Sysmodules. The overlay also offers one HDLS reattachment attempt when switching Enabled from OFF to ON after a confirmed detach. The successful play tests used a fresh start of the module.

## Build the diagnostic version

The build was verified on Apple Silicon with devkitA64 GCC 16.1.0, libnx 4.12.0 and switch-tools 1.13.1. Install [devkitPro pacman](https://github.com/devkitPro/pacman/releases/latest) and run this on macOS:

```sh
sudo dkp-pacman -Syu switch-dev devkita64-gcc switch-curl switch-zlib switch-mbedtls
```

From the root of the checkout, in a directory whose path contains no spaces:

```sh
export DEVKITPRO=/opt/devkitpro
export PATH="$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH"
git clone https://github.com/ppkantorski/libultrahand.git overlay/lib/libultrahand
git -C overlay/lib/libultrahand checkout f58503071976881ec8c9c4097a7681fe2343a747
make dist MAKE="$(command -v make)"
```

The `dist/` directory contains:

- `atmosphere/contents/0100000000504843/exefs.nsp`
- `atmosphere/contents/0100000000504843/toolbox.json`
- `switch/.overlays/PhantomCtrl.ovl`

## Install and restore

- Shut down the console and back up the existing module directory, overlay and `config/phantomctrl/` directory on the microSD card. Copy the module and overlay together to the paths above. Keep your existing `toolbox.json` if it uses Program ID `0100000000504843`.
- For manual startup, back up and remove the module's `atmosphere/contents/0100000000504843/flags/boot2.flag` if present. If Sysmodules does not list PhantomCtrl, copy its `toolbox.json` to `atmosphere/contents/PhantomCtrl-manager/toolbox.json`. This registers the existing Program ID with the manager.
- To roll back, stop the module, shut down and restore the backed-up files and original boot flag. For a fresh installation, remove the module directory and overlay you copied, plus the manager entry if you created it.

PhantomCtrl writes its diagnostics to `config/phantomctrl/debug.log` and publishes the current state in `config/phantomctrl/status.ini`. The overlay labels occupied player slots as **Observed slots**. The count can include the virtual controller. See the [diagnostic notes in Spanish](DIAGNOSTICO.md) for the test evidence and troubleshooting steps.

PhantomCtrl is licensed under [AGPL-3.0](LICENSE). The original project and author are credited above.
