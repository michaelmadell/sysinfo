# sysinfo — Standalone System Information Viewer — Design

Date: 2026-12-14
Status: Draft (awaiting approval)

## 1. Intent

A single, self-contained executable that shows the hardware and system
identity of a device, aimed at embedded systems built on **COM Express** and
**COM-HPC** modules from **congatec**, **AAEON** and **TRIA**, while still
working on any ordinary PC.

You copy it onto a device, double-click it, and a console window opens with a
readable report: CPU, RAM, storage, board/module identity, device type,
manufacturer, BIOS, and — when the vendor driver is installed —
module-specific data (board controller firmware, temperatures, boot counter,
running hours). One key press saves the report to a text file.

It is a standalone tool. It is **not** part of the CoreStation HX Agent, though
it borrows that project's build conventions (CMake, MSVC + MinGW on Windows,
GCC on Linux, googletest, `version.h` + git hash).

## 2. Goals

- One executable per platform (Windows x64, Linux x86-64), no installer, no
  companion DLLs/.so files, no runtime to install.
- Double-click to run: opens its own console window and stays open until the
  user quits.
- Interactive keys: **S** save to file, **R** refresh (re-collect), **Q**/Esc
  quit; arrow keys / PgUp / PgDn / Home / End scroll when the report is taller
  than the window.
- `--save [path]` command-line flag: collect, write the file, print its path,
  exit (no key prompts) — for scripting.
- Generic data from the OS and SMBIOS on every machine.
- Vendor module data via vendor libraries loaded **at runtime, only if
  present** (PICMG EAPI for all three vendors; congatec CGOS for congatec
  extras).
- Never fail as a whole: any field that can't be read shows `n/a` with a short
  reason; the rest of the report still appears.

## 3. Non-goals

- No GUI window, tray icon, or service/daemon.
- No continuous monitoring, logging over time, or network upload.
- No writing to hardware: no BIOS updates, watchdog, GPIO, I2C writes, or
  setting changes. Read-only.
- No installer / packages (.msi, .deb, .rpm).
- Not integrated with CoreStation HX Agent.
- ARM / 32-bit builds are out of scope for now (code should not make them
  impossible: guard x86-specific bits like CPUID).
- Not a benchmark or stress tool.

## 4. Anti-goals (would make it a failure even if it "works")

- Crashing, hanging or refusing to start because a vendor driver/library is
  missing or misbehaves.
- Requiring admin/root just to see the basics.
- Needing extra files next to the exe to run.
- Inventing data: showing a guessed value as if it were read from the
  hardware (e.g., guessing "COM Express Type 6" without a source).
- Text-scraping `cgutlcmd` output.

## 5. Constraints

- **Platforms:** Windows 10/11 x64 (including IoT Enterprise / LTSC); Linux
  x86-64 (systemd-era distros).
- **Static linking:**
  - Windows MSVC: static CRT (`/MT`), no MSVC redistributable needed.
    MinGW: `-static`.
  - Linux: `-static-libstdc++ -static-libgcc`; glibc stays dynamic because
    `dlopen` of vendor `.so` files requires it (a fully static or musl binary
    can't load glibc-linked vendor libraries). Build on an older baseline
    (e.g., Debian 11 / Ubuntu 20.04) so the binary runs on newer distros.
    *(builder's call on exact baseline)*
- **No third-party runtime dependencies.** googletest only for tests
  (FetchContent).
- **Language/tooling:** C++20, CMake ≥ 3.20. *(my call: C++20 rather than the
  agent's C++23 so older Linux GCC baselines can build it.)*
- **Vendor SDK headers are not committed.** Function prototypes and constants
  are declared locally from the public PICMG EAPI specification and congatec
  CGOS API documentation.
- **No vendor hardware or SDKs available during development (user
  decision).** Vendor code is written from the public PICMG EAPI spec and
  public CGOS documentation only, and is clearly marked in code and README as
  unverified until run on real modules. The user may obtain the vendor SDKs
  later; the design must make it easy to add a vendor-specific provider or
  adjust library names / export lookups (e.g. also try stdcall-decorated
  names on Windows) without touching the rest of the code. The report
  includes a Diagnostics section (see §7) so field results can be debugged
  from a saved file.
- **Code signing not required** (user: target devices don't block unsigned
  executables).

## 6. Approaches considered

| | Approach | Trade-offs |
|---|---|---|
| **A (chosen)** | Load vendor libraries at runtime (`LoadLibrary`/`dlopen`): PICMG **EAPI** for congatec/AAEON/TRIA, plus congatec **CGOS** for extras | One code path for all three vendors; structured data; exe still runs bare. Vendor driver must be installed on the device for module extras. |
| B | Run `cgutlcmd` and parse its text | Easy for congatec only; fragile across cgutl versions; slow; nothing for AAEON/TRIA. |
| C | SMBIOS/OS only | Simplest, zero dependency; loses temperatures, counters, board-controller data. |

The user chose **A**. When no vendor library is found, A degrades to C
automatically.

## 7. Report content

Sections, in display order. Every field is optional; missing ones show
`n/a (<reason>)`, e.g. `n/a (requires root)`, `n/a (not reported)`.

1. **Header** — tool name + version + git hash, collection timestamp (local +
   UTC), hostname, whether running elevated.
2. **System / Device** — SMBIOS Type 1 manufacturer, product, version,
   serial, UUID, SKU, family; SMBIOS Type 3 chassis type (as text) and
   chassis manufacturer/serial; a one-line **Device type** summary built only
   from read values *(my call on the rules)*:
   - `<chassis type text> — <system manufacturer> <system product>`
     (SMBIOS Type 3 + Type 1).
   - If a vendor library answered: append `, module: <vendor manufacturer>
     <vendor board name>` (EAPI/CGOS board name is authoritative for the
     module).
   - The word "carrier" is only used for a SMBIOS Type 2 entry whose
     manufacturer/product differs from the module identity reported by the
     vendor library; otherwise Type 2 entries are listed as-is with their
     SMBIOS board-type field.
   - No form-factor claim ("COM Express Type 6", "COM-HPC Client") unless a
     source states it (e.g., EAPI platform type string).
   - Placeholder strings ("To Be Filled By O.E.M.", "Default string", …) are
     treated as missing. If nothing usable remains: `n/a (not reported)`.
3. **Module / Board** — SMBIOS Type 2 baseboard(s) (manufacturer, product,
   version, serial, asset tag). On COM systems, baseboard often describes the
   module and/or carrier; show all Type 2 entries rather than guess which is
   which. Vendor data (EAPI/CGOS) appears here when available:
   manufacturer, board name, serial, part/article number, EAN, hardware
   revision, BIOS revision, board controller firmware revision, platform
   specification revision (EAPI), manufacturing/repair dates, boot counter,
   running time meter (CGOS).
4. **BIOS / Firmware** — SMBIOS Type 0 vendor, version, release date, UEFI vs
   legacy boot, Secure Boot state (where readable).
5. **Operating System** — name, version/build (Windows) or distro from
   `/etc/os-release` + kernel (Linux), architecture, uptime.
6. **CPU** — vendor, brand string, family/model/stepping, physical cores,
   logical processors, sockets, base and max clock, L1/L2/L3 cache sizes,
   key features (e.g., VT-x/AMD-V, AES-NI, AVX2) — SMBIOS Type 4 + OS + CPUID.
7. **Memory** — total / available; per module (SMBIOS Type 17): locator,
   size, type (DDR4/DDR5/LPDDR…), configured & rated speed, manufacturer,
   part number, serial; empty slots listed as empty; soldered-down memory
   reported as such if indicated.
8. **Storage** — physical disks: model, serial, firmware, capacity, bus
   (NVMe/SATA/USB/eMMC/SD), media type (SSD/HDD) where available;
   volumes/partitions: mount point / drive letter, filesystem, label, size,
   free.
9. **Graphics** — adapter name(s) and vendor. *(my call: cheap and useful;
   no driver/VRAM deep dive.)*
10. **Network** — adapters: name, description, MAC, IPv4/IPv6, link state and
    speed. *(my call: "etc." in the request; MACs are commonly needed for
    device records.)*
11. **Sensors** (vendor only) — temperatures, voltages, fan speeds reported
    by EAPI/CGOS. Omitted if no vendor library.
12. **Diagnostics** — which data sources were tried and their result: e.g.
    `SMBIOS: ok (3.4, 52 structures)`, `EAPI: libEApi.so not found`,
    `CGOS: loaded C:\...\cgos.dll, CgosBoardOpen failed (driver not running)`.

## 8. Behaviour

### Launch modes
- **Interactive (default):** when stdin and stdout are a terminal.
  - Windows: double-click gives a fresh console automatically (console
    subsystem exe). If launched from an existing terminal, also interactive.
  - Linux: double-click behaviour depends on the desktop; ship/document a
    `.desktop` launcher with `Terminal=true` (optional, not required for the
    exe itself). From a shell: `./sysinfo`.
- **Non-interactive:** if stdout is not a terminal (piped/redirected), print
  the plain report and exit.
- **`--save [path]`:** collect, write file (default name/location below, or
  `path` — a directory or a file name), print the written path, exit 0;
  non-zero exit on write failure.
- **`--print`:** print the plain report to stdout and exit (explicit form of
  non-interactive).
- **`--help`, `--version`.**

### Interactive screen
- Full-screen text view (alternate screen buffer, VT/ANSI sequences; enable
  virtual-terminal processing on Windows), report scrolls inside, fixed footer:
  `[S] Save  [R] Refresh  [Q] Quit   ↑↓ PgUp PgDn scroll`.
- Section headings highlighted; colour is cosmetic only and disabled when
  `NO_COLOR` is set or the terminal doesn't support it.
- Window resize re-flows to the new size.
- After **S**, a status line shows the full saved path (or the error).
- **R** re-runs collection (shows "collecting…" while it runs).
- Collection happens at startup with a "collecting…" message; slow sources
  must not freeze the UI indefinitely (per-source timeout, e.g. ~5 s, then
  `n/a (timed out)`).

### Saved file
- Plain UTF-8 text, identical content to the screen, no colour codes, LF on
  Linux / CRLF on Windows.
- Audience is people (user decision), but the layout is a tidy, consistent
  `Key : value` style under section headings, so it stays easy to grep.
  No versioned machine-readable format guarantee.
- Default name: `sysinfo_<hostname>_<serial>_<YYYYMMDD-HHMMSS>.txt`, where
  `<serial>` is the module serial (vendor) → else SMBIOS system serial → else
  baseboard serial → omitted if none/placeholder ("To Be Filled By O.E.M.",
  "Default string", all-zero, etc.). Characters unsafe in filenames are
  replaced with `_`.
- Default location: the exe's directory; if not writable, the current
  directory; then the user's home/Documents; then the temp directory.
  Never silently fails — the status line/exit code reports where it went or
  why it didn't.

## 9. Data sources

### Windows
- SMBIOS: `GetSystemFirmwareTable('RSMB')` (no admin needed), parsed by our
  own SMBIOS parser (shared with Linux).
- CPU: CPUID, `GetLogicalProcessorInformationEx`, registry
  `HARDWARE\DESCRIPTION\System\CentralProcessor` for MHz.
- Memory: `GlobalMemoryStatusEx` + SMBIOS Type 17.
- Storage: `IOCTL_STORAGE_QUERY_PROPERTY` / `IOCTL_DISK_GET_LENGTH_INFO` on
  `\\.\PhysicalDriveN`, and/or WMI `MSFT_PhysicalDisk` / `Win32_DiskDrive`;
  volumes via `GetLogicalDriveStrings` / `GetVolumeInformation` /
  `GetDiskFreeSpaceEx`. *(builder chooses; must not require admin for model,
  size and bus; serial may degrade gracefully.)*
- OS: `RtlGetVersion`, registry `ProductName`/`DisplayVersion`/build.
- Network: `GetAdaptersAddresses`.
- Graphics: SetupAPI display class or `EnumDisplayDevices`.
- Firmware mode / Secure Boot: `GetFirmwareType`, registry
  `SecureBoot\State`.

### Linux
- SMBIOS: `/sys/firmware/dmi/tables/DMI` (+ `smbios_entry_point`) — root
  only; fall back to `/sys/class/dmi/id/*` for the world-readable fields
  (serials/UUID there are root-only → `n/a (requires root)`).
- CPU: `/proc/cpuinfo`, `/sys/devices/system/cpu/*` (topology, cpufreq,
  cache), CPUID.
- Memory: `/proc/meminfo` + SMBIOS Type 17.
- Storage: `/sys/block/*` (size, model, serial, rotational, transport,
  removable), `/proc/self/mounts` + `statvfs`; skip loop/ram/zram devices.
- OS: `/etc/os-release`, `uname`, `/proc/uptime`.
- Network: `getifaddrs`, `/sys/class/net/*` (address, speed, operstate).
- Graphics: `/sys/class/drm/*/device` vendor/device IDs (+ names where
  cheaply available; PCI ID database not bundled — show IDs if no name).
- Firmware mode: presence of `/sys/firmware/efi`; Secure Boot from efivars.

### Vendor libraries (runtime-loaded)
- **EAPI** (PICMG): `EApiLibInitialize`, `EApiBoardGetStringA`,
  `EApiBoardGetValue`, `EApiLibUnInitialize`; standard IDs for manufacturer,
  name, serial, BIOS revision, platform type/revision, hardware revision,
  board controller FW, temperatures, voltages, fan speed, boot counter,
  running time.
- **CGOS** (congatec): `CgosLibInitialize`, `CgosBoardOpen`,
  `CgosBoardGetInfoA`, `CgosBoardGetBootCounter`,
  `CgosBoardGetRunningTimeMeter`, temperature/voltage/fan enumeration,
  `CgosBoardClose`, `CgosLibUninitialize`.
- **Search order:** exe directory, then the standard system search path.
  Library names are a list per vendor/platform in one place in the code
  (e.g. `cgos.dll`/`libcgos.so`; `EApi.dll`/`libEApi.so` and known vendor
  variants). The builder must confirm actual file names from the vendor
  SDK downloads.
- **Isolation:** each vendor call is guarded; a missing symbol, failed init
  or error code records a Diagnostics entry and moves on. If more than one
  EAPI implementation is present, use the first that initialises successfully
  and say which in Diagnostics.
- When both EAPI and CGOS report the same field, prefer CGOS on congatec
  hardware (richer), show EAPI otherwise.

## 10. Architecture (outline)

```
src/
  main.cpp                 arg parsing, mode selection
  model/report.h           plain data structs (SystemReport and sections),
                           Field<T> = value | n/a-with-reason
  collect/                 one collector per section, behind a common
    smbios_parser.*        interface; platform-neutral parsing kept
    windows/*.cpp          separate from platform I/O so it is unit-testable
    linux/*.cpp
  vendor/
    dynlib.*               LoadLibrary/dlopen wrapper
    eapi.*                 local EAPI declarations + provider
    cgos.*                 local CGOS declarations + provider
  render/text_report.*     SystemReport -> lines of text (used by screen,
                           file and --print alike)
  ui/console_view.*        interactive pager, key handling, resize
  output/save.*            filename building, location fallback, writing
  version.h
```

- Collectors run independently; an exception or error in one becomes `n/a`
  fields + a Diagnostics entry, never a crash.
- One renderer produces the text; screen, file and stdout are all the same
  lines, so saved files always match what was on screen.

## 11. Build, versioning, tests

- CMake ≥ 3.20, single `sysinfo` target. `build.bat` (MSVC), `build-g++.bat`
  (MinGW), `build.sh` (Linux) in the spirit of the agent's scripts.
- `src/version.h` + git short hash compiled in; shown in header and
  `--version`. Windows resource with version info and icon *(icon optional)*.
- `ENABLE_TESTING` option → googletest via FetchContent. Unit tests cover:
  SMBIOS parser (captured binary fixtures incl. malformed/truncated tables),
  Linux `/proc`/`/sys` parsers (fixture text files), text renderer, filename
  building/sanitising/placeholder-serial detection, CLI parsing, vendor
  provider behaviour with a fake library (missing symbols, init failure).
- Smoke test: run `--print` on the build machine (script target).
  *(my call: no CI pipeline config in the first version; the agent repo at
  `michaels-node-win-app-github` is the reference for build scripts and the
  `version.h`/git-hash pattern, adapted rather than copied wholesale.)*
- Linux binary built in an old-baseline container (e.g. `debian:11`) via
  `build.sh --container` so glibc compatibility doesn't depend on the dev
  machine. *(my call)*
- Vendor `.so` isolation: static libstdc++ must not leak into the dynamic
  symbol table (`-Wl,--exclude-libs,ALL`), and vendor libraries are opened
  with `RTLD_LOCAL`. *(my call)*
- Per-source timeouts run the source on a worker thread; a stuck source is
  abandoned (reported `n/a (timed out)`), never joined on the UI path.
  *(my call)*

## 12. Left to the builder

- Exact screen layout, column widths and colours.
- Windows storage API choice (IOCTL vs WMI), as long as no admin is required
  for the basics.
- Exact Linux baseline distro for building.
- Internal class/file names beyond the outline above.
- Exact vendor library file names (confirm from SDKs).
- Which CPU feature flags to list.
