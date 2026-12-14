# sysinfo

`sysinfo` is a self-contained, single-executable system and hardware information viewer for Windows and Linux. It collects system, module/board, BIOS/SMBIOS, OS, CPU, memory, storage, graphics, network, and optional vendor embedded-module data (CGOS / EAPI) into a clean, shareable text report.

There are no companion DLLs or shared libraries and no runtime installation required — copy the single binary (`sysinfo.exe` on Windows or `sysinfo` on Linux) onto any target machine and run it.

## Running

- **Double-click** (or run `sysinfo` with no arguments): opens the interactive scrollable viewer in a terminal window.
- **`sysinfo --print`**: prints the full report to `stdout` and exits.
- **`sysinfo --save [PATH]`**: saves the report to `PATH` (a file path or an existing directory) or to the default writable directory when `PATH` is omitted, prints `Saved: <path>`, and exits.
- **`sysinfo -h` / `sysinfo --help`**: displays usage information and exits.
- **`sysinfo --version`**: displays the version and git commit hash and exits.

### Interactive Viewer Keys

| Key | Action |
| --- | --- |
| `Up` / `Down` | Scroll one line |
| `PgUp` / `PgDn` | Scroll one page |
| `Home` / `End` | Jump to top / bottom |
| `S` | Save report to disk |
| `R` | Refresh hardware and system data |
| `Q` (or `Esc` / `Ctrl+C`) | Quit |

### Output Files & Save Fallback Order

Reports are saved using the filename pattern:

```text
sysinfo_<hostname>[_<serial>]_<YYYYMMDD-HHMMSS>.txt
```

When `--save <path>` is given, `sysinfo` writes directly to `<path>` (or `<path>/<filename>` if `<path>` is an existing directory).

When saving interactively (`S`) or with `--save` and no path, `sysinfo` tries the following directories in order and writes to the first writable location:

1. The directory containing the `sysinfo` executable
2. The current working directory
3. The user directory (`%USERPROFILE%\Documents` on Windows, `$HOME` on Linux)
4. The system temporary directory (`%TEMP%` on Windows, `/tmp` on Linux)

### Disabling Colors (`NO_COLOR`)

Set the `NO_COLOR` environment variable to any non-empty value to disable ANSI colors in the interactive viewer (for example, `NO_COLOR=1 sysinfo`).

## Linux Notes

- **Run with `sudo` for serial numbers and memory DIMM details:** on Linux, reading raw SMBIOS/DMI tables (`/sys/firmware/dmi/tables/DMI`) and certain hardware serials requires root privileges. Running without `sudo` still works and falls back to world-readable sysfs attributes where available.
- **Desktop launcher:** `packaging/linux/sysinfo.desktop` provides a `.desktop` entry that opens `sysinfo` in a terminal. Copy it next to the binary or into `~/.local/share/applications/` and edit `Exec=sysinfo` to the absolute path of the binary (for example, `Exec=/opt/sysinfo/sysinfo`) if `sysinfo` is not on `PATH`.

## Vendor Module Support (CGOS / EAPI)

> **Warning:** Vendor support is written from public specs and has not been tested on real congatec/AAEON/TRIA modules yet — please send a saved report (Diagnostics section) from each module.

`sysinfo` probes for vendor libraries dynamically at runtime via `LoadLibrary` / `dlopen`, so it has no hard link-time dependency on any vendor SDK:

| Family | Windows library names | Linux library names |
| --- | --- | --- |
| **CGOS** (congatec) | `cgos.dll` | `libcgos.so`, `libcgos.so.1` |
| **EAPI** (PICMG Embedded API — congatec, AAEON, TRIA, etc.) | `EApi.dll`, `eapi.dll`, `aaeonEAPI.dll`, `cgeapi.dll`, `EApi_1.dll` | `libEApi.so`, `libEApi.so.1`, `libeapi.so`, `libaaeonEAPI.so`, `libcgeapi.so` |

**Search order:** `sysinfo` checks the **executable directory first**, then falls back to the OS standard library search path. This lets you drop `cgos.dll` / `libcgos.so` (or an EAPI library) right next to the `sysinfo` binary if it is not installed system-wide — note that the vendor kernel driver must still be installed on the machine for hardware queries to succeed.

**Crash protection note:** MSVC Windows builds wrap vendor library calls in Structured Exception Handling (SEH) so a misbehaving vendor DLL is caught and recorded in the Diagnostics section instead of crashing `sysinfo`. MinGW and Linux builds do not contain vendor-crash protection.

## Building

### Windows (MSVC — recommended for release builds)

Requires Visual Studio 2022 with C++ Desktop tools, CMake, and Ninja:

```bat
build.bat
```

Outputs `build\sysinfo.exe` (statically linked against the MSVC runtime `/MT`) and `build\sysinfo_tests.exe`.

### Windows (MinGW-w64 / MSYS2 UCRT64)

Requires MSYS2 UCRT64 (`C:\msys64\ucrt64\bin\g++.exe`), CMake, and Ninja:

```bat
build-g++.bat
```

Outputs `build-mingw\sysinfo.exe` (statically linked with `-static`, no `libstdc++`/`libgcc`/`libwinpthread` DLL dependencies) and `build-mingw\sysinfo_tests.exe`.

### Linux (native)

Requires a C++20 compiler (`g++`), CMake (>= 3.20), and optionally Ninja:

```bash
./build.sh
```

Outputs `build-linux/sysinfo` and `build-linux/sysinfo_tests`.

### Linux (Debian 11 release container)

Builds a portable Linux binary against Debian 11 glibc (2.31) with statically linked `libstdc++` and `libgcc`:

```bash
./build.sh --container
```

Outputs `build-linux-release/sysinfo` and `build-linux-release/sysinfo_tests`.
