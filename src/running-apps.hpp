#pragma once

#include <QIcon>
#include <QString>
#include <vector>

struct RunningApp {
	QString friendlyName; // "Spotify", "Google Chrome"
	QString exe;          // "Spotify.exe"
	QString windowTitle;  // title of the window OBS will hook
	QString windowValue;  // OBS "window" setting value (title:class:exe, encoded)
	QString path;         // full exe path, may be empty
	bool playing = false; // has an active audio session right now
	QIcon icon;
};

// Windowed apps OBS's Application Audio Capture can hook, one per exe,
// apps currently playing sound first.
std::vector<RunningApp> ListRunningApps();

// "title:class:exe" (OBS-encoded) -> "exe"
QString ExeFromWindowValue(const QString &value);

// Friendly name + icon for an exe name, looked up from a running process.
QString FriendlyNameForExe(const QString &exe, QIcon *iconOut = nullptr);
