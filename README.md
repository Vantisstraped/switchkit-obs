# SwitchKit for OBS Studio

An OBS Studio plugin (Windows) for people moving over from Streamlabs Desktop.

## App Audio panel

- **Capture a running app** — pick Spotify, Discord, a game, a browser… from the list
  (apps playing sound right now are listed first and marked "playing") and click **Add**.
  It's added to the current scene as its own Application Audio Capture source.
- **Volume slider per app** with a live level meter, mute button, filters and properties.
  The slider is the same as OBS's own Audio Mixer, so both stay in sync.
- **+ Desktop audio / + Microphone** — adds your default devices (or points you at the ones
  OBS already captures in every scene).

## Coming from Streamlabs? (Tools menu)

Opens on first launch. Four steps:

1. Import your Streamlabs scene collections (opens OBS's built-in importer).
2. Re-add Streamlabs widgets (alert box, chat box, goals…) by pasting the widget URL —
   size is filled in for you.
3. Show the App Audio panel.
4. A cheat sheet of where Streamlabs features live in OBS.

## Install

Close OBS, unzip, run `install.ps1`. It copies the plugin to
`%ProgramData%\obs-studio\plugins\switchkit`. Requires OBS 30+ on Windows 10 2004 or newer.

## Build

Needs Visual Studio 2022 (C++ tools) and OBS installed.

```powershell
.\build.ps1 -Install    # build and install for the local OBS
.\build.ps1 -Package    # build dist\SwitchKit-<ver>-windows-x64.zip
```

`build.ps1` pulls the libobs headers for the installed OBS version, generates import
libraries from the installed `obs.dll`, and expects OBS's Qt build
(`windows-deps-qt6-<date>-x64.zip` from obsproject/obs-deps) extracted in `deps\qt6`.

## License

GPL-2.0-or-later, same as OBS Studio. See [LICENSE](LICENSE).
