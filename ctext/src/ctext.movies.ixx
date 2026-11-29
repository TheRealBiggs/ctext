module;

#include <nlohmann/json.hpp>

#if defined(ENABLE_LOGGING)
#include <iostream>
#endif

export module ctext.movies;

import ctext.config;

import std;


// Mod-defined movie triggers: shared state for the movie hooks.
//
// A mod listed in `mods.load_order` may ship `mods/<mod>/fmv.json`:
//   {
//     "triggers": [
//       { "type": "<trigger type>", "movie": "movies/example.dat", ...type-specific settings... }
//     ]
//   }
// `movie` is relative to the mod folder and uses the game's normal .dat movie format. A trigger whose movie file is
// missing is dropped here, so a broken or partial mod never makes the game request a movie that doesn't exist.
// Each trigger type is implemented by its own hook partition (ctext.hooks:movie_*).
export namespace ctext::movies {
	struct Trigger {
		std::string mod;
		std::string type;
		std::string movie;                    // path from the game directory, e.g. "mods/<mod>/movies/example.dat"
		std::map<std::string, long long> ints;  // integer settings of the trigger (e.g. "location", "line")

		std::optional<long long> Int(const std::string& key) const {
			const auto it = ints.find(key);
			return it == ints.end() ? std::nullopt : std::optional<long long>(it->second);
		}
	};


#if defined(ENABLE_LOGGING)
	std::ofstream& LogFile() {
		static std::ofstream log("ctext_movies.log", std::ios::trunc);
		return log;
	}
#endif

	// Debug builds: log to the console and to ctext_movies.log (handy for finding trigger values in-game).
	template <typename... Args>
	void Log(Args&&... args) {
#if defined(ENABLE_LOGGING)
		std::ostringstream line;
		(line << ... << std::forward<Args>(args));
		std::cout << line.str() << std::endl;
		LogFile() << line.str() << std::endl;
#endif
	}


	// All valid triggers from the mods in load order (earlier mods first).
	const std::vector<Trigger>& GetTriggers() {
		static const std::vector<Trigger> triggers = [] {
			std::vector<Trigger> result;
			const auto& cfg = ctext::Config::Get();

			if (!cfg.ModsEnabled || !cfg.MoviesEnableTriggers)
				return result;

			for (const auto& mod : cfg.ModsLoadOrder) {
				const auto modDir = std::filesystem::path("mods") / mod;
				const auto jsonPath = modDir / "fmv.json";

				if (!std::filesystem::exists(jsonPath))
					continue;

				nlohmann::json json;
				try {
					std::ifstream file(jsonPath);
					json = nlohmann::json::parse(file, nullptr, true, true, true);
				} catch (const std::exception& e) {
					Log("MOVIE: ", mod, ": can't parse fmv.json: ", e.what());
					continue;
				}

				const auto list = json.value("triggers", nlohmann::json::array());
				if (!list.is_array())
					continue;

				for (const auto& t : list) {
					if (!t.is_object())
						continue;

					const auto movie = (modDir / t.value("movie", std::string())).generic_string();

					if (!std::filesystem::is_regular_file(movie)) {
						Log("MOVIE: ", mod, ": movie not found, trigger ignored: ", movie);
						continue;
					}

					Trigger trigger{ mod, t.value("type", std::string()), movie, {} };
					for (const auto& [key, value] : t.items())
						if (value.is_number_integer())
							trigger.ints[key] = value.get<long long>();

					result.push_back(std::move(trigger));
				}
			}

			return result;
		}();

		return triggers;
	}


	// A movie requested by a trigger. The next time the game sets the movie scene's file name, it uses this path
	// instead (see ctext.hooks:movie). Triggers check MovieRequestTaken() to know whether the movie scene started.
	namespace detail {
		inline std::optional<std::string> requested;
		inline bool taken = false;
	}

	void RequestMovie(const std::string& path) {
		detail::requested = path;
		detail::taken = false;
	}

	void CancelMovieRequest() {
		detail::requested.reset();
	}

	bool MovieRequestTaken() {
		return detail::taken;
	}

	std::optional<std::string> TakeMovieRequest() {
		auto path = std::move(detail::requested);
		detail::requested.reset();
		detail::taken = path.has_value();
		return path;
	}
}
