# Install EliOS on an iPad Air

For the **iPad Air (2013), Wi-Fi, model A1474**, with iOS 12.5.8. EliOS is tested on no other model.

> **EliOS has never run on a real iPad yet.** Everything below step 3 was rehearsed on a virtual one only. You may lose what is on the
> iPad: back it up first. Orchard's own Linux works on this model, but starting it failed for some people (step 2).

**Every start from off needs a computer and a cable.** Switched off or with an empty battery, the iPad starts iOS until a computer starts EliOS
again. Sleep and "Restart" don't need one.

## What you need

- The iPad, charged above 60 %, its passcode, and the password of its Apple Account.
- A computer with Linux (x86-64 or ARM) or a Mac. Reports are best for Intel computers. Nobody has reported a result from an AMD one yet.
- A **USB-A to Lightning cable in a USB-A port**. Apple's USB-C to Lightning cable failed in every report. A USB 2.0 hub helps some computers.
- A Mac or Windows PC that could restore iOS if something goes wrong.
- About 10 GB free on the iPad: 8 GB for EliOS is recommended, 2.5 GB is the least.

You don't need to build anything. The parts come from three places:

| Part | From |
|---|---|
| EliOS itself, 318 MB | [the releases of this repository](https://github.com/elilew4509/EliOS/releases) |
| The `orchard` program, the Linux kernel, the boot loader | [Orchard Linux](https://github.com/OrchardLinux); `orchard` downloads the last two |
| Firmware for Wi-Fi, Bluetooth and so on | Apple; `orchard` downloads it. It may not be passed on, so it isn't here |

## 1. Prepare

1. On the iPad: Settings, General, About must say **A1474** and **12.5.8**. (Tap the model number once if it begins with M.)
2. Back it up to a computer or iCloud, and check that the backup is listed.
3. On the computer, install Orchard:

       curl -fsSL https://github.com/OrchardLinux/tools/releases/latest/download/install.sh | sh
       orchard doctor

   `orchard doctor` says what is missing, and `orchard setup NAME` gets it.

## 2. Try it without changing anything

This starts a small Linux from the iPad's memory. It writes nothing to its storage. It needs Git and Podman, and the first time it builds a
kernel, which takes a while.

    git clone https://github.com/OrchardLinux/orchard && cd orchard
    orchard run examples/hardware-check
    orchard shell

Connect the iPad, unlock it and tap Trust. `orchard` shows which buttons to hold for DFU mode.

If it doesn't start: another USB port, the hub, or pull the cable out of the iPad and put it back right after "Checkmate!". Then another
computer. **Don't go on until this works.** To get back to iOS, hold Power and Home for about 10 seconds.

## 3. Install

**This makes iOS smaller and writes to the iPad.** iOS and its data are meant to stay, but only the backup is certain.

    orchard install https://github.com/elilew4509/EliOS/releases/latest/download/index.toml --split 8 --ssh

- It shows each step and asks before it erases the space after iOS. Read what it lists before you type `yes`.
- **Don't choose "Use the whole iPad instead"**: that removes iOS.
- `--ssh` lets this computer sign in to EliOS over the cable, with a key. Without it nobody can look for the fault if the screen stays black.
- To make room, it runs a helper inside iOS. It may ask for an Apple Account for that; the password goes to Apple only.
- The password that you choose here (8 characters or more) is the one of the EliOS user `tablet`. A PIN for the screen is set later, in Settings.

With the files downloaded by hand, all in one folder:

    sha256sum -c SHA256SUMS
    orchard install index.toml --split 8 --ssh

## 4. Start it

The first start follows by itself. Later, each time the iPad was off:

    orchard launch

First check that iOS still starts without the computer: switch the iPad off and on. Then start EliOS and go through
[device day](device-day.md), section 4: it lists what only a real iPad can answer.

## When something goes wrong

| What | Do |
|---|---|
| The iPad hangs or the screen is black | Hold Power and Home for about 10 seconds; iOS starts |
| It shows a cable and a computer (recovery mode) | `orchard recovery auto-boot on` |
| EliOS starts, but shows no home screen | `orchard shell` on the computer, then `cat /run/elios.log` |
| iOS doesn't start any more | Restore it with Finder on a Mac or Apple Devices on Windows. **This erases the iPad**; then put the backup back |

More about the hardware and the ways back: [hardware assessment](hardware-assessment.md).

## Build it yourself instead

The README's "Try it" has the steps; `tools/release` makes the files in `out/release`. Then `orchard install out/release/index.toml`.
Updates over the cable (`tools/update`) work only from a computer with the signing key that the installed release was built with.
The key of the published release isn't in this repository, so with your own changes, install your own release.

## Licenses and source code

EliOS is GPL-2.0-or-later ([LICENSE](../LICENSE)). Each release is built from the commit that its description names. It also contains
unchanged packages of Alpine Linux under their own licenses. `PACKAGES.tsv` in the release lists each one with its version,
license and the commit of its build recipe
in [Alpine's aports](https://gitlab.alpinelinux.org/alpine/aports), which names the source code.
