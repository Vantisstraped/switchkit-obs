#include <obs-module.h>
#include <obs-frontend-api.h>

#include <QMainWindow>
#include <QPointer>
#include <QTimer>

#include "app-audio-dock.hpp"
#include "settings.hpp"
#include "switch-guide.hpp"

OBS_DECLARE_MODULE()

MODULE_EXPORT const char *obs_module_name(void)
{
	return "SwitchKit";
}

MODULE_EXPORT const char *obs_module_description(void)
{
	return "App audio capture with per-app volume, plus a Streamlabs-to-OBS switch guide.";
}

static QPointer<AppAudioDock> dock;

static void OnFrontendEvent(enum obs_frontend_event event, void *)
{
	switch (event) {
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
		if (dock)
			dock->Start();
		if (!SwitchKitSettings::GuideSeen() || SwitchKitSettings::ShowGuideOnStart()) {
			// let the main window paint first
			QTimer::singleShot(800, []() { SwitchGuide::Open(); });
		}
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGING:
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP:
		if (dock)
			dock->ClearRows();
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
		if (dock)
			dock->ScheduleRebuild();
		break;
	case OBS_FRONTEND_EVENT_EXIT:
	case OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN:
		if (dock)
			dock->Shutdown();
		break;
	default:
		break;
	}
}

bool obs_module_load(void)
{
	auto *main = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	dock = new AppAudioDock(main);
	if (!obs_frontend_add_dock_by_id("switchkit_app_audio", "App Audio", dock.data())) {
		delete dock.data();
		dock = nullptr;
		blog(LOG_WARNING, "[SwitchKit] could not add the App Audio dock");
	}

	obs_frontend_add_tools_menu_item(
		"Coming from Streamlabs?", [](void *) { SwitchGuide::Open(); }, nullptr);
	obs_frontend_add_event_callback(OnFrontendEvent, nullptr);

	blog(LOG_INFO, "[SwitchKit] loaded (version %s)", SWITCHKIT_VERSION);
	return true;
}

void obs_module_unload(void)
{
	obs_frontend_remove_event_callback(OnFrontendEvent, nullptr);
	if (dock)
		dock->Shutdown();
	dock = nullptr; // owned by the OBS main window's dock
}
