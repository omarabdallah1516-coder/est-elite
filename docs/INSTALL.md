# Installing EST ELITE

EST ELITE 0.1.0 is a development release. It has been tested with simulated targets only
and is **not** for official results (see `KNOWN_LIMITATIONS.md`).

## Windows 10 / 11 (64-bit)

1. Download `EST-ELITE-<version>-Windows-x64.exe` (the installer) from the build
   artifacts of the repository's CI ("Windows installer" job, artifact
   `EST-ELITE-windows`).
2. Run it. The installer is not code-signed yet, so Windows SmartScreen may say
   "Windows protected your PC": choose **More info → Run anyway** only if the file came
   from the project's own CI.
3. Accept the default folder (`C:\Program Files\EST ELITE`) or choose another. The
   installer creates a Start-menu entry and a desktop shortcut called **EST ELITE**.
4. Start **EST ELITE**. Windows Firewall may ask whether the app may use the network:
   allow **private** networks, so it can receive target discovery beacons (UDP port
   5556) and connect to targets.

The same files are also in `EST-ELITE-<version>-Windows-x64.zip`. Unpack it anywhere and
run `bin\est-desktop.exe` to use EST ELITE without installing (no shortcuts, no
uninstaller).

Nothing else needs to be installed: the Qt runtime, SQLite and the Microsoft C++ runtime
are included.

### What is where

| Item | Location |
| --- | --- |
| Programs | `C:\Program Files\EST ELITE\bin` (`est-desktop`, `est-calibrate`, `est-validate`, `est-simulator`) |
| Documentation | `C:\Program Files\EST ELITE\doc` |
| Database | `%APPDATA%\EST ELITE\EST ELITE\est-elite.db` |
| Automatic backups (before each database upgrade) | `%APPDATA%\EST ELITE\EST ELITE\backups` |
| Exported reports | `Documents\EST ELITE Reports` |

### Check an installation

From a Command Prompt in the `bin` folder:

```
est-desktop.exe --smoke-test
echo %ERRORLEVEL%
```

`0` means every library, plugin and QML module the user interface needs was found. The
check uses a temporary empty database and does not touch your data.

### Update

Run the newer installer. It removes the old program files first; the database, backups
and reports are kept. When a new version changes the database layout, it copies the
database into the `backups` folder before upgrading it.

### Uninstall

Settings → Apps → EST ELITE → Uninstall (or `Uninstall.exe` in the installation folder).
The database, backups and reports are **not** removed; delete
`%APPDATA%\EST ELITE` and `Documents\EST ELITE Reports` yourself if you want them gone.

### Back up your data

Close EST ELITE and copy `%APPDATA%\EST ELITE\EST ELITE\est-elite.db` to a safe place
(USB drive, another PC). Restore by copying it back while the app is closed.

## Network

Targets and the range PC must be on the same isolated network (see `PROTOCOL.md`). The
link has no encryption or authentication: never connect the range network to the
internet or a public Wi-Fi.

| Direction | Protocol, port | Purpose |
| --- | --- | --- |
| Target → PC | UDP 5556 (broadcast) | Discovery beacons |
| PC → target | TCP, port announced by the target (default 5555) | Shots, heartbeats, acknowledgements |

## Building from source

See `README.md` ("Build"). `cmake --install <build> --prefix <folder>` makes a runnable
folder; `cpack -C Release` in a Windows build makes the installer and ZIP.
