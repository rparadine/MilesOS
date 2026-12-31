# MilesOS

MilesOS is a hobby operating system for 64-bit PCs, written from scratch in C
and assembly. This project is very young and in a very early stage of development. While I would love to see this operating system become somewhat of a well rounded project, my main goals are really to learn more about computer architecture and operating systems.

## Build it

You need Linux (WSL2 works). On Ubuntu 24.04:

```sh
sudo apt install build-essential bison flex texinfo curl xz-utils \
                 libgmp-dev libmpfr-dev libmpc-dev \
                 nasm xorriso qemu-system-x86 ovmf gdb
tools/build-toolchain.sh
make
make test
```

## Run it

```sh
make run        # BIOS firmware
make run-uefi   # UEFI firmware
```

Add `BOOT=usb` to start from a simulated USB stick instead of a CD.
Press Ctrl+A then X to quit QEMU. `make help` lists every target.

QEMU is much faster with KVM. If `make run` uses `-accel tcg`, add yourself to
the `kvm` group with `sudo usermod -aG kvm $USER`, then log in again. On WSL,
run `wsl --shutdown` from Windows instead.

## Boot it on a real PC

MilesOS runs entirely from the USB stick or CD. It has no disk drivers yet, so
it cannot change anything on the PC's own disks.

You need:

- A PC with a 64-bit Intel or AMD processor. BIOS and UEFI both work.
- A USB stick, or a blank CD or DVD and a drive that can burn it. Any size will
  do, because the image is only about 5 MB.

### 1. Build the image

```sh
make iso CONFIG=release
```

This creates `build/release/milesos.iso`. The same file works for USB and CD.

On WSL, copy it to where Windows programs can easily find it, with your Windows
user name in place of `NAME`:

```sh
cp build/release/milesos.iso /mnt/c/Users/NAME/Downloads/
```

### 2. Make a bootable USB stick or CD

#### USB stick, on Windows

**This erases everything on the stick.**

1. Plug in the stick and start [Rufus](https://rufus.ie/).
2. Under **Device**, choose the stick. Check its size and name to be sure.
3. Click **SELECT** and open `milesos.iso`.
4. Click **START**. If Rufus asks how to write the image, choose
   **DD Image mode**, even though it recommends the other one.
5. When it has finished, eject the stick. If Windows offers to format it, say no.

#### USB stick, on Linux

**This erases everything on the drive you name, so a wrong name can erase your
PC's own disk.**

1. Run `lsblk`, plug in the stick, then run `lsblk` again. The new entry is the
   stick, for example `sdb`. Use that name in place of `sdX` below, without a
   number at the end.
2. If `lsblk` shows a mount point for any part of the stick, unmount it with
   `sudo umount /dev/sdX1`, using that part's name.
3. Write the image:

   ```sh
   sudo dd if=build/release/milesos.iso of=/dev/sdX bs=4M conv=fsync status=progress
   ```

4. Check the copy. No output means it is good:

   ```sh
   sudo cmp -n "$(stat -c %s build/release/milesos.iso)" build/release/milesos.iso /dev/sdX
   ```

#### CD or DVD, on Windows

1. Insert a blank disc.

2. Right-click `milesos.iso` and choose **Burn disc image**. On Windows 11 it may
   be under **Show more options**. Do not copy the file onto the disc like an
   ordinary file, because that disc will not boot.
3. Tick **Verify disc after burning**, then click **Burn**.

#### CD or DVD, on Linux

Insert a blank disc and run this. The drive is usually `/dev/sr0`. If the disc is
rewritable, anything already on it is erased.

```sh
xorriso -as cdrecord -v dev=/dev/sr0 blank=as_needed padsize=300k build/release/milesos.iso
```

### 3. Prepare the PC

Secure Boot has to be off, because MilesOS is not signed. Older PCs without
Secure Boot can skip this step.

1. **If the PC runs Windows, save its BitLocker recovery key first.** Windows may
   ask for it at the next start, and without it you can lose access to your files.
   Encryption can be on without you having set it up. To see the key, run
   `manage-bde -protectors -get C:` in a terminal opened as administrator, and
   keep a copy somewhere other than that PC.
2. Shut down fully. On Windows, hold Shift while you click **Shut down**.
3. Turn the PC on and open its firmware settings, often with F2 or Delete.
4. Turn off **Secure Boot**, usually found under Security or Boot. Change nothing
   else, then save and exit.

### 4. Boot it

1. Insert the stick or disc and turn the PC on. Press the key for the one-time
   boot menu straight away, often F8, F11, F12 or Esc.
2. Choose the stick or disc. If it is listed twice, pick the one marked UEFI on a
   modern PC.
3. In the MilesOS menu, choose an entry with the arrow keys and Enter. The first
   one starts by itself after 3 seconds.

| Entry | What it does |
|---|---|
| MilesOS | Starts normally |
| MilesOS with debug messages | Shows more detail, including the memory map |
| Test the error screen | Stops on purpose, to check that errors can be read |
| Test a CPU exception | Uses a bad pointer on purpose, to check that the CPU reports it |

It worked if the last line says `nothing left to do, halting`. That is all
MilesOS does so far, and it does not react to the keyboard yet. To leave, hold the
power button until the PC turns off, then remove the stick or disc.

Turn Secure Boot back on when you have finished testing.

### If it does not work

| Problem | Try this |
|---|---|
| The stick or disc is not in the boot menu | Use another USB port, write it again, and check that Secure Boot is off |
| A message mentions Secure Boot or a security violation | Secure Boot is still on |
| The PC starts Windows as usual | Press the boot menu key earlier, or choose Restart in Windows instead of Shut down |
| The screen stays black, or the PC restarts | Choose "MilesOS with debug messages" and photograph the last thing it shows |
| It says that the CPU lacks `nx` | Turn on "Execute Disable", "NX" or "No-Execute" in the firmware settings, if it is there |
| It stops at a line marked `[panic]` or `[error]` | Photograph the screen. The message says what went wrong |

To use the stick for files again, open Rufus, choose the stick, set **Boot
selection** to **Non bootable** and click **START**. This erases MilesOS from it.

## Debug it

Run `make debug` in one terminal and `make gdb` in another. QEMU waits, paused,
until GDB tells it to continue. Interrupts are logged to `build/qemu.log`.

An error screen shows addresses. To find the line of source code for one, run:

```sh
make addr2line ADDR=0xffffffff80001234
```

Use the same `CONFIG` as the kernel that failed, so add `CONFIG=release` if you
followed the guide for a real PC. Do this before you change or rebuild anything,
because the addresses only fit that exact kernel. For several addresses at once,
use `ADDR="0x... 0x..."`.


Coding conventions are in [docs/style.md](docs/style.md).

## License

MilesOS is released under the [MIT License](LICENSE).

Code from other projects keeps its own license:

| Part | License |
|---|---|
| [Limine](third_party/limine/) bootloader | [BSD-2-Clause](third_party/limine/LICENSE), with parts under [other licenses](third_party/limine/3RDPARTY.md) |
| `limine.h` | 0BSD, included in [the file](third_party/limine/limine.h) |
| [Terminus Font](third_party/terminus/) | [SIL Open Font License 1.1](third_party/terminus/LICENSE) |
| [GCC patch](tools/patches/) | GPL-3.0-or-later, the same as GCC |

The disk image carries the MilesOS, Limine and Terminus Font license texts in its
`licenses` folder.
