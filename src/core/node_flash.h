#pragma once
// USB-CDC <-> companion UART bridge so esptool can flash a classic-ESP32 Node through the host S3.
// Compiled only when BT_COMPANION_NODE_BOOT_PIN and BT_COMPANION_NODE_EN_PIN are both wired
// (not 255) and this is not April's Speaker. Otherwise all no-ops; nodeflash_supported() is false.
//
// April (7 Dec 2026): this feature is removed. The Feather link is on the Node's UART2 (IO16/17),
// but the ESP32 ROM loader only listens on UART0 (IO1/3), there is no EN net, and there is no
// space on the PCB for a UART0 header. Flash the Node off-board over its own USB.
// /set?nodeflash=1 is not handled on April. See docs/APRILS_SPEAKER.md "Flashing the Node".
void nodeflash_boot();      // first thing in setup(): on a supported board, releases IO0/EN; may run the bridge and not return
void nodeflash_request();   // set the RTC flag and reboot into the bridge (no-op if not supported)
bool nodeflash_supported();
