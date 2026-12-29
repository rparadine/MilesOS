# Limine

The bootloader, as prebuilt binaries, and the header for its boot protocol.
These files are unmodified. Do not edit them; replace them with a newer release.

| Files | Source |
|---|---|
| `limine.h` | [limine-protocol](https://github.com/limine-bootloader/limine-protocol), commit `877c2d4c50e170575f8b8e7fbf7b8fa89b1dc157` (license in the file) |
| Everything else | [Limine 12.12.0](https://github.com/limine-bootloader/limine/releases/tag/v12.12.0), `limine-binary.tar.gz` |

SHA-256 of `limine-binary.tar.gz`:
`c79f417dbda8f431c6907f1306da83205fe4200130d7d5011786d290e860ff40`

`limine.c` and `limine-bios-hdd.h` build the tool that makes USB sticks bootable
on BIOS machines. Files for other processor types were left out.
