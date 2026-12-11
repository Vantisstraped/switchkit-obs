#include "running-apps.hpp"

#include <obs.h>

#include <QFileIconProvider>
#include <QFileInfo>
#include <QHash>
#include <QSet>

#include <algorithm>

#include <windows.h>
#include <tlhelp32.h>
#include <mmdeviceapi.h>
#include <audiopolicy.h>

namespace {

template<typename T> struct ComPtr {
	T *p = nullptr;
	~ComPtr()
	{
		if (p)
			p->Release();
	}
	T **operator&() { return &p; }
	T *operator->() const { return p; }
	explicit operator bool() const { return p != nullptr; }
};

QString ExePathForPid(DWORD pid)
{
	HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
	if (!h)
		return {};
	wchar_t buf[MAX_PATH * 2];
	DWORD size = (DWORD)(sizeof(buf) / sizeof(buf[0]));
	QString path;
	if (QueryFullProcessImageNameW(h, 0, buf, &size))
		path = QString::fromWCharArray(buf, (int)size);
	CloseHandle(h);
	return path;
}

// lower-case exe name -> full path, for every running process we can open
QHash<QString, QString> ProcessPaths()
{
	QHash<QString, QString> out;
	HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if (snap == INVALID_HANDLE_VALUE)
		return out;
	PROCESSENTRY32W pe = {};
	pe.dwSize = sizeof(pe);
	if (Process32FirstW(snap, &pe)) {
		do {
			QString exe = QString::fromWCharArray(pe.szExeFile).toLower();
			if (out.contains(exe))
				continue;
			QString path = ExePathForPid(pe.th32ProcessID);
			if (!path.isEmpty())
				out.insert(exe, path);
		} while (Process32NextW(snap, &pe));
	}
	CloseHandle(snap);
	return out;
}

// lower-case exe names with an audio session that is playing right now,
// across every active playback device
QSet<QString> PlayingExes()
{
	QSet<QString> out;
	HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
	{
		ComPtr<IMMDeviceEnumerator> enumerator;
		if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
					    __uuidof(IMMDeviceEnumerator), (void **)&enumerator)))
			goto done;

		ComPtr<IMMDeviceCollection> devices;
		if (FAILED(enumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &devices)))
			goto done;

		UINT deviceCount = 0;
		devices->GetCount(&deviceCount);
		for (UINT d = 0; d < deviceCount; d++) {
			ComPtr<IMMDevice> device;
			if (FAILED(devices->Item(d, &device)))
				continue;
			ComPtr<IAudioSessionManager2> manager;
			if (FAILED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr,
						    (void **)&manager)))
				continue;
			ComPtr<IAudioSessionEnumerator> sessions;
			if (FAILED(manager->GetSessionEnumerator(&sessions)))
				continue;
			int count = 0;
			sessions->GetCount(&count);
			for (int i = 0; i < count; i++) {
				ComPtr<IAudioSessionControl> control;
				if (FAILED(sessions->GetSession(i, &control)))
					continue;
				AudioSessionState state;
				if (FAILED(control->GetState(&state)) || state != AudioSessionStateActive)
					continue;
				ComPtr<IAudioSessionControl2> control2;
				if (FAILED(control->QueryInterface(__uuidof(IAudioSessionControl2),
								   (void **)&control2)))
					continue;
				DWORD pid = 0;
				if (FAILED(control2->GetProcessId(&pid)) || pid == 0)
					continue;
				QString path = ExePathForPid(pid);
				if (!path.isEmpty())
					out.insert(QFileInfo(path).fileName().toLower());
			}
		}
	}
done:
	if (SUCCEEDED(init))
		CoUninitialize();
	return out;
}

QString FileDescription(const QString &path)
{
	if (path.isEmpty())
		return {};
	std::wstring wpath = path.toStdWString();
	DWORD dummy = 0;
	DWORD size = GetFileVersionInfoSizeW(wpath.c_str(), &dummy);
	if (!size)
		return {};
	std::vector<BYTE> buf(size);
	if (!GetFileVersionInfoW(wpath.c_str(), 0, size, buf.data()))
		return {};

	struct LangCp {
		WORD lang, cp;
	} *trans = nullptr;
	UINT len = 0;
	if (!VerQueryValueW(buf.data(), L"\\VarFileInfo\\Translation", (void **)&trans, &len) ||
	    len < sizeof(LangCp))
		return {};

	wchar_t key[64];
	swprintf_s(key, L"\\StringFileInfo\\%04x%04x\\FileDescription", trans[0].lang, trans[0].cp);
	wchar_t *desc = nullptr;
	if (!VerQueryValueW(buf.data(), key, (void **)&desc, &len) || !desc || len <= 1)
		return {};
	return QString::fromWCharArray(desc).trimmed();
}

QString NiceName(const QString &exe, const QString &path)
{
	QString desc = FileDescription(path);
	// Some apps ship junk like "Electron" or a long sentence: keep it short.
	if (!desc.isEmpty() && desc.size() <= 40 && desc.compare("electron", Qt::CaseInsensitive) != 0)
		return desc;
	QString base = QFileInfo(exe).completeBaseName();
	if (!base.isEmpty())
		base[0] = base[0].toUpper();
	return base;
}

QString Decode(QString s)
{
	s.replace("#3A", ":");
	s.replace("#22", "#");
	return s;
}

QIcon IconFor(const QString &path)
{
	static QFileIconProvider provider;
	if (path.isEmpty())
		return {};
	return provider.icon(QFileInfo(path));
}

// Background/helper processes that own windows but are never what anyone
// wants to capture.
bool IsNoise(const QString &exeLower)
{
	static const QSet<QString> noise = {
		"obs64.exe",           "explorer.exe",         "textinputhost.exe",
		"applicationframehost.exe", "systemsettings.exe", "shellexperiencehost.exe",
		"searchhost.exe",      "startmenuexperiencehost.exe", "lockapp.exe",
		"nvidia overlay.exe",  "nvcontainer.exe",      "rtkuwp.exe",
	};
	return noise.contains(exeLower);
}

} // namespace

QString ExeFromWindowValue(const QString &value)
{
	int idx = value.lastIndexOf(':');
	return Decode(idx >= 0 ? value.mid(idx + 1) : value);
}

QString FriendlyNameForExe(const QString &exe, QIcon *iconOut)
{
	QHash<QString, QString> paths = ProcessPaths();
	QString path = paths.value(exe.toLower());
	if (iconOut)
		*iconOut = IconFor(path);
	return NiceName(exe, path);
}

std::vector<RunningApp> ListRunningApps()
{
	std::vector<RunningApp> apps;

	// Ask OBS's own Application Audio Capture source for its window list so
	// the "window" value we store is exactly what it expects.
	obs_properties_t *props = obs_get_source_properties("wasapi_process_output_capture");
	if (!props)
		return apps;

	QHash<QString, QString> paths = ProcessPaths();
	QSet<QString> playing = PlayingExes();
	QSet<QString> seen;

	obs_property_t *list = obs_properties_get(props, "window");
	size_t count = list ? obs_property_list_item_count(list) : 0;
	for (size_t i = 0; i < count; i++) {
		const char *name = obs_property_list_item_name(list, i);   // "[exe]: title"
		const char *value = obs_property_list_item_string(list, i); // "title:class:exe"
		if (!value || !*value)
			continue;

		RunningApp app;
		app.windowValue = QString::fromUtf8(value);
		app.exe = ExeFromWindowValue(app.windowValue);
		QString exeLower = app.exe.toLower();
		if (app.exe.isEmpty() || seen.contains(exeLower) || IsNoise(exeLower))
			continue;
		seen.insert(exeLower);

		QString label = QString::fromUtf8(name ? name : "");
		int sep = label.indexOf("]: ");
		app.windowTitle = sep >= 0 ? label.mid(sep + 3) : label;
		app.path = paths.value(exeLower);
		app.friendlyName = NiceName(app.exe, app.path);
		app.playing = playing.contains(exeLower);
		app.icon = IconFor(app.path);
		apps.push_back(std::move(app));
	}
	obs_properties_destroy(props);

	std::stable_sort(apps.begin(), apps.end(), [](const RunningApp &a, const RunningApp &b) {
		if (a.playing != b.playing)
			return a.playing;
		return a.friendlyName.compare(b.friendlyName, Qt::CaseInsensitive) < 0;
	});
	return apps;
}
