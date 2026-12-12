module;

#include <nlohmann/json.hpp>

export module ctext.config;

import ctext.singleton;

import std;


export namespace ctext {
	class Config final : public Singleton<Config> {
		friend class Singleton<Config>;


	public:
		bool FixesRevertDiagonalMovement;
		bool FixesFixBgmResumeAfterBattle;

		bool GraphicsForceNearestFilter;

		bool FontForceNearestFilter;
		bool FontUseCustomFont;
		std::string FontCustomFont;
		bool FontUseFixedFontSize;
		int FontFixedFontSize;

		bool MiscDisableFieldActionIndicator;

		bool MoviesEnableTriggers;

		bool ModsEnabled;
		bool ModsEnableCtpLoading;
		std::vector<std::string> ModsLoadOrder;


	private:
		Config() {
			// A ctext.json from an older release may lack newer settings (or be missing/invalid entirely). Fall back to
			// the defaults shipped in res/ctext.json instead of throwing, which would crash the game at startup.
			nlohmann::json cfg = nlohmann::json::object();

			try {
				std::ifstream file("ctext.json");
				cfg = nlohmann::json::parse(file, nullptr, true, true, true);
			} catch (const std::exception&) {
				cfg = nlohmann::json::object();
			}

			FixesRevertDiagonalMovement = Read(cfg, "fixes", "revert_diagonal_movement", true);
			FixesFixBgmResumeAfterBattle = Read(cfg, "fixes", "fix_bgm_resume_after_battle", true);

			GraphicsForceNearestFilter = Read(cfg, "graphics", "force_nearest_filter", true);

			FontForceNearestFilter = Read(cfg, "font", "force_nearest_filter", true);
			FontUseCustomFont = Read(cfg, "font", "use_custom_font", true);
			FontCustomFont = Read(cfg, "font", "custom_font", std::string("ChronoType.ttf"));
			FontUseFixedFontSize = Read(cfg, "font", "use_fixed_font_size", true);
			FontFixedFontSize = Read(cfg, "font", "fixed_font_size", 16);

			MiscDisableFieldActionIndicator = Read(cfg, "misc", "disable_field_action_indicator", true);

			MoviesEnableTriggers = Read(cfg, "movies", "enable_triggers", true);

			ModsEnabled = Read(cfg, "mods", "enabled", true);
			ModsEnableCtpLoading = Read(cfg, "mods", "enable_ctp_loading", true);
			ModsLoadOrder = Read(cfg, "mods", "load_order", std::vector<std::string>());
		}

		template <typename T>
		static T Read(const nlohmann::json& cfg, const char* section, const char* key, T fallback) {
			if (!cfg.contains(section) || !cfg[section].is_object() || !cfg[section].contains(key))
				return fallback;

			try {
				return cfg[section][key].get<T>();
			} catch (const std::exception&) {
				return fallback;  // wrong type in ctext.json
			}
		}
	};
}