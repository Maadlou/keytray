<div align="center">
  <a href="https://keytray.maadlou.com"><img src="docs/media/icon.png" alt="" width="116" height="116"></a>
  <h1>Keytray</h1>
  <p>A Mac and Windows app for the Work Louder x Figma Creator Micro.<br>Click a key on a 3D picture of your pad, choose what it does, and put it on the pad.</p>

[![Check](https://github.com/Maadlou/keytray/actions/workflows/check.yml/badge.svg)](https://github.com/Maadlou/keytray/actions/workflows/check.yml)
[![License: AGPL v3](https://img.shields.io/badge/license-AGPL--3.0-ffc800)](LICENSE)
[![MCP server](https://img.shields.io/badge/MCP-server-7dd3fc)](#connect-an-agent)

[Website](https://keytray.maadlou.com) · [Download](#download) · [Build it](#build-it) · [Connect an agent](#connect-an-agent) · [Documentation](#documentation)

</div>

![The Keys tab, with the pad in 3D and a list of actions](docs/media/keys.png)

## What it does

- **Keys and dials:** press a shortcut, open an app, file or website, type text, control media, run a macOS Shortcut, or do several steps in a row.
- **Profiles:** keys can change with the app in front.
- **Key overlay:** shows what every key does on top of your other apps.
- **Caps:** try your keycaps in 3D, then follow a guide to swap the real ones.
- **Lights:** change the edge, key and layer lights.
- **Agents:** an MCP server lets an AI read the pad and suggest changes. They wait for your yes unless you turn that off.

![The Caps tab, with the bag of caps under the pad](docs/media/caps.png)

## Why only the Creator Micro V1?

I built Keytray for the Work Louder x Figma Creator Micro V1. It's the only model I own. I don't have a V2 to test with, but I expect adding support would be straightforward if I could get my hands on one.

If you have a V2 and want to help test it or [contribute code](CONTRIBUTING.md), I'd love to hear from you. [Open an issue](https://github.com/Maadlou/keytray/issues/new?template=feature-request.yml) and let me know how you'd like to help.

## Before you start

- Keytray supports the Creator Micro V1 (USB `574C:E6E3`). The Mac app needs macOS 15 or later.
- The Windows build is experimental. It needs 64-bit Windows 10 or 11 on an x64 PC. So far, the Windows tests use a simulated pad.
- **Keep your fingers off the roller while you plug the pad in.** Holding it down erases the pad's keys.
- Keytray backs up the pad before it first writes to it. It never updates or replaces the firmware.
- Shortcuts, media keys and layer switches are stored on the pad, so they work on any computer. Everything else needs Keytray running.
- On a Mac, keys that type text, run steps or change with the app need Accessibility permission. Keytray asks for it in Agent, Settings.
- Windows reads Command as the Windows key. Keytray offers to convert the Command shortcuts it recognises. Review the changes before choosing **Put on pad**. If you have automatic updates to the pad turned on, accepting the offer writes the changes right away.
- Windows blocks Keytray from sending keystrokes to apps running as administrator. macOS Shortcuts only work on a Mac.

## Download

For Macs with Apple silicon: [disk image](https://github.com/Maadlou/keytray/releases/latest/download/Keytray-macOS-arm64.dmg) or [ZIP](https://github.com/Maadlou/keytray/releases/latest/download/Keytray-macOS-arm64.zip). Open it and drag Keytray into Applications.

The app isn't notarized by Apple, so macOS blocks it the first time. Open System Settings, Privacy & Security, and choose **Open Anyway**.

For Windows, [build the ZIP](#windows) from source. The current public release is Mac only.

## Build it

### macOS

You need Xcode's command line tools and [Blood](https://github.com/anomalyco/blood) 0.0.28, in `~/.local/blood` or on your `PATH`.

```sh
git clone https://github.com/Maadlou/keytray.git
cd keytray
scripts/bundle.sh
cp -R build/Keytray.app /Applications/
open /Applications/Keytray.app
```

### Windows

Install [Blood 0.0.28](https://github.com/anomalyco/blood/releases/tag/v0.0.28), PowerShell 7, LLVM and Visual Studio's C++ build tools with the Windows SDK. Make sure `blood`, `clang` and `lld-link` are on your PATH. In an **x64 Native Tools Command Prompt**, run these commands from the repo folder.

```bat
blood pkg fetch
pwsh -File scripts\win\bundle.ps1 -Package
```

Extract `build\release\Keytray-Windows-x64.zip` and keep the `assets` folder next to `keytray.exe`. The app is unsigned, so SmartScreen may show a warning. To try it without writing to the pad, run these commands in PowerShell from the extracted Keytray folder.

```powershell
$env:KEYTRAY_PAD = 'read'
.\keytray.exe
```

## Connect an agent

Keep Keytray open. On a Mac, run this in Terminal for Claude Code.

```sh
claude mcp add --scope user keytray -- /Applications/Keytray.app/Contents/MacOS/keytray --mcp
```

On Windows, run this in PowerShell from the extracted Keytray folder.

```powershell
claude mcp add --scope user keytray -- (Resolve-Path .\keytray.exe).Path --mcp
```

For another MCP client, give it the full path to the executable and the argument `--mcp`. Start a new chat and ask for what you want, such as "set up my Creator Micro for Figma".

## Documentation

| Guide | Covers |
| --- | --- |
| [Architecture](docs/architecture.md) | How the app, the pad and the agent server fit together |
| [Contributing](CONTRIBUTING.md) | Setup, folders and tests |
| [Design](design) | The Ink file, pictures of every screen and the scripts behind the 3D model |
| [Website](site/README.md) | Building and publishing keytray.maadlou.com |
| [Releasing](docs/releasing.md) | Building and publishing both apps |
| [Security](SECURITY.md) | Reporting a vulnerability and what Keytray protects |

## License

Copyright (c) 2026 Mohammed Loulou. Keytray is licensed under the [GNU Affero General Public License v3.0](LICENSE) only. The fonts and icons keep [their own licenses](THIRD-PARTY-NOTICES.md).

This is an unofficial project, not made or endorsed by Work Louder or Figma. Their names, logos and product design belong to them and aren't covered by Keytray's license.
