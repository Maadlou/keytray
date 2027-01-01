# Contributing to Keytray

You can help by reproducing a bug, trying Keytray with your own pad, improving the docs or changing the code.

## Before you start

- For a security problem, follow the [security policy](SECURITY.md).
- For a bug, search the [issues](https://github.com/Maadlou/keytray/issues), then use the [bug report form](https://github.com/Maadlou/keytray/issues/new?template=bug-report.yml).
- For new behavior, open a [feature request](https://github.com/Maadlou/keytray/issues/new?template=feature-request.yml) before you build it.

## Setup

On a Mac, you need macOS 15 or later and Xcode's command line tools. On Windows, you need Windows 10 or 11 on x64, Visual Studio's C++ tools, Clang 16 or later, Git Bash and Python, and an x64 Native Tools prompt. On both, you need [Blood](https://github.com/anomalyco/blood) 0.0.28, in `~/.local/blood` or on your `PATH`. You don't need a pad to run the tests.

| Folder | Holds |
| --- | --- |
| `src` | The app and its tests, in Blood |
| `native` | macOS, USB and 3D drawing, in Objective-C and C. `native/win` has the same for Windows |
| `assets` | Fonts, 3D models and the shader that ship in the app |
| `scripts` | Building the app, tests and the icon font |
| `design` | The Ink file, screens, 3D model sources and the website's 3D box and leaflet |
| `site` | The [website](site/README.md) |
| `docs` | Architecture and pictures |

## Make a change

- Solve one problem in each pull request, along with the docs it affects.
- Read [docs/architecture.md](docs/architecture.md), above all the [VIA section](docs/architecture.md#via) before you touch what goes to the pad.
- Start the app with `KEYTRAY_PAD=read` to refuse every write to the pad, or `KEYTRAY_PAD=off` to pretend none is there.
- Keep both systems the same. If you can only try one, say so in the pull request.
- If you add third-party work, list it in [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).

## Check your work

```sh
blood check && blood test
KEYTRAY_PAD=off scripts/test-native.sh
scripts/test-mcp.sh
```

Say in the pull request whether you also tried it with a real pad.

## License

Keytray is licensed `AGPL-3.0-only`. By opening a pull request, you agree to license your contribution under the same terms.
