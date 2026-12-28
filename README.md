<p align="center"><img src="docs/images/icon.png" width="128" alt="neoME icon"></p>

<h1 align="center">neoME</h1>

<p align="center">Windows Millennium Edition programs on your Apple Silicon Mac, without a virtual PC.</p>

neoME is a fork of [Neo98](https://github.com/horvath456/neo98) by Andreas Horvath. Neo98 runs Windows 98 programs on its own implementation of the Windows core; neoME puts Windows Me on that same core. Nearly all of the code here is Neo98's.

**This is a prototype, and it is not meant to be merged into Neo98.** [TODO.md](TODO.md) says why, what works and what is left to do.

## State

- Windows Me (4.90.3000, English retail) starts: desktop, Start menu, taskbar, Paint, and the welcome video in Media Player 7.
- The setup assistant installs Windows Me from an image of your CD, without questions; that took 32 minutes on an M1 Max. It accepts the English full version. A product key is needed.
- There is no download yet; build it from source.
- A Windows 98 drive does not belong in neoME: it tells every program that it is Windows 4.90. Use Neo98 for that.
- The Linux version has not been built or tried.

neoME keeps to its own folders, so it can be installed beside Neo98:

| | |
|---|---|
| Windows drive | `~/neoME` |
| Settings | `~/Library/Application Support/neoME` |
| Logs and crash reports | `~/Library/Logs/neoME` |

## Building from source

You need a Mac with Apple Silicon (M1 or newer) and macOS 15 or later, the Xcode Command Line Tools (`xcode-select --install`) and a few packages from [Homebrew](https://brew.sh):

```sh
brew install llvm lld cmake ninja pkg-config sdl2 qemu mtools cabextract tesseract
python3 neo98.py app
```

This builds `build/neoME.app`. The first build fetches and compiles a few dependencies, so give it some time.

## Names

What you see is called neoME. Inside, the names of Neo98 stay: `neo98.py`, the `NEO98_*` variables, `src/win98_*`, driver files and hardware identifiers. That keeps it easy to take over changes from Neo98.

The documents in [docs](docs) and [ARCHITECTURE.md](ARCHITECTURE.md) are Neo98's. They describe the shared core and Windows 98.

## License

neoME is free software under the GNU General Public License, version 2 or (at your option) any later version, like Neo98. See [COPYING](COPYING). [THIRD_PARTY.md](THIRD_PARTY.md) lists the other open source projects inside.

neoME contains no Microsoft software. You need your own Windows Me and its product key. neoME is an independent project and isn't affiliated with Microsoft, which owns the Windows trademark.
