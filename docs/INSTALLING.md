# Install BitFold

## What to send

Send **`BitFold-Setup-1.0.0-x64.exe`** from the repository's main folder.
It is a single offline installer; the checksum file is optional for verification.
Users do not need to install Qt, Python, Visual Studio, or a runtime separately.

1. Double-click Setup and approve Windows' administrator prompt.
2. Follow the setup wizard. A desktop shortcut is selected by default.
3. Leave **Launch BitFold** selected and click **Finish**.

Afterward, launch BitFold from the Start menu or desktop. Remove it through
Windows **Settings > Apps > Installed apps**. Existing documents and archives are
not deleted. BitFold settings and the shared Microsoft runtime are retained.

## Included dependencies

- The complete Qt 6.8.3 runtime, QML modules, and plugins from the portable package.
- The official Microsoft x64 Visual C++ Redistributable, checked for a valid
  Microsoft signature during the build. Setup installs it only when the registered
  x64 runtime is older than this release needs or is absent.
- Third-party licenses, Qt's corresponding source archives, and documentation.

Setup runs the Microsoft installer with `/install /quiet /norestart`. If that
prerequisite fails or administrator permission is declined, BitFold installation
stops with a message. Setup never treats a missing runtime as success. If Windows
requires a restart, Setup reports it and does not automatically launch BitFold
before the restart. It does not force a restart.
Prerequisite failures leave a Microsoft installer log under
`%LOCALAPPDATA%\BitFold\SetupLogs\VCRuntime.log`.

The installer allows Windows 10 1809+ and Windows 11 on Intel/AMD x64; Windows 11
x64 is the locally tested target. Windows 10, ARM64, macOS, and Linux have not
been validated; this installer rejects ARM64 and 32-bit Windows. The OS minimum
follows [Qt 6.8's platform requirements](https://doc.qt.io/qt-6.8/supported-platforms.html).

This development installer is not Authenticode-signed. Windows can display an
unknown-publisher or SmartScreen message. A public release should be signed using
the owner's signing identity; no signing certificate is included in this repo.

## Portable alternative

`dist/BitFold/HuffmanTool.exe` remains available. Copy the whole `BitFold` folder;
portable users may need Microsoft's x64 runtime separately. The installer is the
recommended file to share when users should not manage dependencies themselves.

## Reproduce installer checks

The runtime policy fixture compiles the same version/exit-code checks used by
Setup. It exercises older, exact, and newer versions, failure and cancellation,
and reboot requirements without modifying the shared runtime:

```powershell
& 'C:/Program Files/Inno Setup 7/ISCC.exe' `
  /OC:/Build/BitFold-installer-tests tests/installer_runtime.iss
Start-Process 'C:/Build/BitFold-installer-tests/installer-runtime-tests.exe' `
  -ArgumentList '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /LOG="C:/Build/BitFold-installer-tests/runtime.log"' -Wait
```

The native smoke test installs to a fresh isolated directory, checks every file's
SHA-256 and both shortcuts, launches the native app with development paths
removed, round-trips a file, reinstalls, and uninstalls. It refuses to replace an
existing BitFold installation or shortcut. It needs ordinary native registry and
shortcut access, Python 3, and a host that already has the required runtime:

```powershell
./tests/installer_smoke.ps1 `
  -Installer C:/Build/BitFold-installer/BitFold-Setup-1.0.0-x64.exe `
  -WorkDir C:/Build/BitFold-installer-tests `
  -Python C:/Python312/python.exe
```

This smoke test uses `/CURRENTUSER` to avoid installing the test app into Program
Files. Normal double-click Setup installs for all users. On a machine with no
runtime, run the installer normally in a disposable Windows VM and check that
the bundled prerequisite installs while the network is disconnected. Also check
declined elevation, prerequisite failure, and restart-required behavior there.
The automated policy fixture does not replace those clean-machine tests.
