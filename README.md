<p align="center"><img src="docs/images/icon.png" width="128" alt="Neo2000 icon"></p>

<h1 align="center">Neo2000</h1>

<p align="center">Windows 2000 Professional programs on your Apple Silicon Mac, without a virtual PC.</p>

Neo2000 is a fork of [Neo98](https://github.com/horvath456/neo98) by Andreas Horvath. Neo98 runs Windows 98 programs on its own implementation of the Windows core; Neo2000 puts Windows 2000 on that same core. Nearly all of the code here is Neo98's.

**WIP: work in progress, not fully working yet.** **This is a prototype, and it is not meant to be merged into Neo98.** [TODO.md](TODO.md) says why, what works and what is left to do.

## State

- The installer script puts Windows 2000 Professional on a drive from an image of the original CD. No product key is needed.
- It starts to the desktop: Start menu, folder windows, Windows NT Explorer, Control Panel, Command Prompt, WordPad, Paint and Minesweeper.
- The app and its setup assistant have not been built or tried for 4.0 yet.
- Sound, printing and the services of Windows NT do not work yet.
- There is no download yet; build it from source.
- A drive of Windows 98 or Me does not belong in Neo2000. Use Neo98 for Windows 98.
- The Linux version has not been built or tried.

Neo2000 keeps to its own folders, so it can be installed beside Neo98:

| | |
|---|---|
| Windows drive | `~/Neo2000` |
| Settings | `~/Library/Application Support/Neo2000` |
| Logs and crash reports | `~/Library/Logs/Neo2000` |

## Building from source

You need a Mac with Apple Silicon (M1 or newer) and macOS 15 or later, the Xcode Command Line Tools (`xcode-select --install`) and a few packages from [Homebrew](https://brew.sh):

```sh
brew install llvm lld cmake ninja pkg-config sdl2 qemu mtools cabextract tesseract
python3 neo98.py app
```

This builds `build/Neo2000.app`. The first build fetches and compiles a few dependencies, so give it some time.

## Names

What you see is called Neo2000. Inside, the names of Neo98 stay: `neo98.py`, the `NEO98_*` variables, `src/win98_*`, driver files and hardware identifiers. That keeps it easy to take over changes from Neo98.

The documents in [docs](docs) and [ARCHITECTURE.md](ARCHITECTURE.md) are Neo98's. They describe the shared core and Windows 98.

## License

Neo2000 is free software under the GNU General Public License, version 2 or (at your option) any later version, like Neo98. See [COPYING](COPYING). [THIRD_PARTY.md](THIRD_PARTY.md) lists the other open source projects inside.

Neo2000 contains no Microsoft software. You need your own Windows 2000 Professional CD. Neo2000 is an independent project and isn't affiliated with Microsoft, which owns the Windows trademark.
