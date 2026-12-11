#include "settings.hpp"

#include <obs-module.h>
#include <util/platform.h>

// Tiny JSON settings file in OBS's per-plugin config folder
// (%APPDATA%\obs-studio\plugin_config\switchkit\settings.json).

static obs_data_t *Load()
{
	char *path = obs_module_config_path("settings.json");
	obs_data_t *data = path ? obs_data_create_from_json_file_safe(path, "bak") : nullptr;
	bfree(path);
	if (!data)
		data = obs_data_create();
	obs_data_set_default_bool(data, "show_guide_on_start", true);
	obs_data_set_default_bool(data, "guide_seen", false);
	return data;
}

static void Save(obs_data_t *data)
{
	char *dir = obs_module_config_path("");
	if (dir) {
		os_mkdirs(dir);
		bfree(dir);
	}
	char *path = obs_module_config_path("settings.json");
	if (path) {
		obs_data_save_json_safe(data, path, "tmp", "bak");
		bfree(path);
	}
}

namespace SwitchKitSettings {

bool ShowGuideOnStart()
{
	obs_data_t *d = Load();
	bool v = obs_data_get_bool(d, "show_guide_on_start");
	obs_data_release(d);
	return v;
}

void SetShowGuideOnStart(bool show)
{
	obs_data_t *d = Load();
	obs_data_set_bool(d, "show_guide_on_start", show);
	Save(d);
	obs_data_release(d);
}

bool GuideSeen()
{
	obs_data_t *d = Load();
	bool v = obs_data_get_bool(d, "guide_seen");
	obs_data_release(d);
	return v;
}

void SetGuideSeen()
{
	obs_data_t *d = Load();
	obs_data_set_bool(d, "guide_seen", true);
	Save(d);
	obs_data_release(d);
}

} // namespace SwitchKitSettings
