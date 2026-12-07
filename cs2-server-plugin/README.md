# CS2 server plugin

A library loaded into CS2 when the app starts the game. It connects to the CS:DM WebSocket server and listens for
messages that result in game actions, drives the demo playback from the files the app writes next to the demo, and
draws the in-game panels.

The developer documentation (rules, building, testing, debugging, how the plugin works) is in [AGENTS.md](AGENTS.md).
It is written for coding agents first and reads as a regular guide for humans.

## Building server.dll on Windows

### What to install first

| Tool | Why | How |
|---|---|---|
| [Git](https://git-scm.com/download/win) | Clone the repository and fetch the plugin's submodules | Installer from the website |
| Visual Studio 2026 Build Tools (or Visual Studio 2026) with **Desktop development with C++** | MSBuild, the MSVC compiler with the `v145` toolset the project targets, and the Windows SDK | In a PowerShell window (asks for admin rights): `winget install --id Microsoft.VisualStudio.BuildTools -e --source winget --override "--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"` |

Nothing else is needed: the protobuf sources are already generated in `cs2-server-plugin/protobuf/`, and the libraries
the plugin links against come with the SDK submodule.

If the Build Tools installer fails on the Visual C++ Redistributable, restart Windows and run the command again. If
winget then says the package is already installed, add the workload to the existing install instead:
`& "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\setup.exe" modify --installPath "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools" --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended --passive`.

### Commands

From the repository root, in PowerShell:

```powershell
# 1. Some files of the SDK have paths longer than Windows' 260-character limit. Without this, its checkout fails.
git config --global core.longpaths true

# 2. Fetch the plugin's 5 submodules (s2sdk, imgui, json, easywsclient, googletest) at the commits pinned in this
#    repository.
#    If an earlier attempt failed halfway ("untracked working tree files would be overwritten"), add --force.
git submodule update --init --recursive -- cs2-server-plugin

# 3. Build. vswhere finds MSBuild in Visual Studio or in the Build Tools ("-products *" is what includes the Build
#    Tools; build.ps1 leaves it out, so it only works with a full Visual Studio).
cd cs2-server-plugin
$msbuild = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\amd64\MSBuild.exe' | Select-Object -First 1
& $msbuild cs2-server-plugin.sln -p:Configuration=Release -p:Platform=x64 -m -v:minimal
```

The DLL is written to `static/cs2/server.dll`, and the unit tests to `tests/bin/Release/cs2-server-plugin-tests.exe`
(see [Unit tests](#unit-tests)). A full build takes about 2 minutes. `-p:Configuration=Debug` builds
the same DLL with the developer commands and debug symbols, see [AGENTS.md](AGENTS.md#debugging).

`static/cs2/server.dll` is a tracked file, so it shows as modified after a build. Copy it elsewhere if you need it,
leave it out of commits, and put the committed one back with `git restore static/cs2/server.dll`.

Building on Linux is described in [AGENTS.md](AGENTS.md#linux).

## Unit tests

The plugin code that runs without the game is covered by unit tests with
[GoogleTest](https://github.com/google/googletest), a submodule in `cs2-server-plugin/deps/googletest` pinned to
release v1.18.0. Most of the plugin can only run inside CS2 and is still tested in the game (see
[AGENTS.md](AGENTS.md#testing-a-change)).

```
tests/
  cs2-server-plugin-tests.vcxproj   # Windows test project, part of cs2-server-plugin.sln
  Makefile                          # Linux: make test
  accuracy_data_test.cpp            # The accuracy graph's data side (ui/accuracy_data.cpp)
```

The test project builds an executable from the tests, the plugin sources they cover, and GoogleTest. It never links
the game SDK libraries, and nothing from it ends up in `server.dll`. Code is testable when it has no game, SDK or
ImGui dependency: the accuracy graph is split for that between its data (`ui/accuracy_data.cpp`, tested) and its
drawing (`ui/accuracy_panel.cpp`, Windows only).

On Windows, building the solution (above) also builds the tests. Run them from `cs2-server-plugin/`:

```powershell
.\tests\bin\Release\cs2-server-plugin-tests.exe
```

It prints every test and exits with an error code when one fails. On Linux: `make test` in `tests/`. The
"Overlay checks" GitHub workflow builds and runs them on every push.

To add tests, add a `*_test.cpp` file in `tests/` and list it, with the plugin sources it needs, in both the
`.vcxproj` and the `Makefile`.
