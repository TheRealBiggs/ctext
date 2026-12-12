module;

#include "helpers.hpp"

#include <cstdint>

export module ctext.hooks:movie_staff_roll;

import ct.addr;
import ctext.movies;

import std;

using namespace ct::addr;


// Movie trigger "after_staff_roll": play a movie after the ending's staff roll.
//
//   { "type": "after_staff_roll", "movie": "movies/example.dat" }
//
// Ending flow (SceneManager scenes): 21 ending -> 31 ending movie (008.dat) -> 26 staff roll -> next scene.
// When the staff roll asks SceneManager::NextScene to leave, and it was entered straight from the ending movie (not
// e.g. a replay), we hold its message and re-enter the ending-movie scene through the game's own path (scene 21,
// message 3) with our movie swapped in. When that movie finishes, the held message is sent as if from the staff roll,
// so the game continues exactly as it would have. The first mod in load order wins.
//
// Debug builds only: if a file named "ctext_debug_ending" exists in the game directory, the game jumps straight to
// the ending movie at startup, to test this trigger without finishing the game.
namespace {
	constexpr int SCENE_ENDING = 21;
	constexpr int SCENE_STAFF_ROLL = 26;
	constexpr int SCENE_ENDING_MOVIE = 31;
	constexpr int MSG_ENDING_PLAY_MOVIE = 3;  // scene 21 message that creates the ending-movie scene

	std::optional<std::string> movie;

	bool staffRollAfterEnding = false;  // the staff roll was entered from the ending movie
	bool moviePlaying = false;          // our movie is playing in the ending-movie scene
	int heldMsg = 0;                    // the staff roll's own NextScene message
#if defined(ENABLE_LOGGING)
	bool debugJumpPending = false;
#endif

	int& NowScene() { return *ADDR_AS(int*, SCENE_MANAGER_NOW_SCENE); }


	FN_HOOK_A(
		__fastcall, void, SceneManager_NextScene,
		SCENE_MANAGER_NEXT_SCENE,
		int, msg
	) {
		const int scene = NowScene();

#if defined(ENABLE_LOGGING)
		if (debugJumpPending) {
			debugJumpPending = false;
			ctext::movies::Log("MOVIE: debug: jumping to the ending movie");
			NowScene() = SCENE_ENDING;
			return CALL_ORIG(SceneManager_NextScene, MSG_ENDING_PLAY_MOVIE);
		}
#endif

		if (scene == SCENE_ENDING_MOVIE && moviePlaying) {
			// Our movie finished: continue exactly as the staff roll would have.
			ctext::movies::Log("MOVIE: staff roll movie finished");
			moviePlaying = false;
			staffRollAfterEnding = false;
			NowScene() = SCENE_STAFF_ROLL;
			return CALL_ORIG(SceneManager_NextScene, heldMsg);
		}

		if (scene == SCENE_STAFF_ROLL && staffRollAfterEnding) {
			ctext::movies::Log("MOVIE: staff roll finished, playing ", *movie);
			heldMsg = msg;
			moviePlaying = true;
			ctext::movies::RequestMovie(*movie);

			NowScene() = SCENE_ENDING;
			CALL_ORIG(SceneManager_NextScene, MSG_ENDING_PLAY_MOVIE);

			if (ctext::movies::MovieRequestTaken())
				return;

			// The movie scene didn't start: carry on as if nothing happened.
			ctext::movies::Log("MOVIE: staff roll movie did not start; continuing normally");
			ctext::movies::CancelMovieRequest();
			moviePlaying = false;
			staffRollAfterEnding = false;
			NowScene() = SCENE_STAFF_ROLL;
			return CALL_ORIG(SceneManager_NextScene, msg);
		}

		// Remember whether the staff roll comes straight after the ending movie.
		if (scene == SCENE_ENDING_MOVIE)
			staffRollAfterEnding = true;
		else if (scene != SCENE_STAFF_ROLL)
			staffRollAfterEnding = false;

		CALL_ORIG(SceneManager_NextScene, msg);
	}
}


export namespace ctext::hooks {
	void EnableMovieStaffRollHooks() {
		for (const auto& t : ctext::movies::GetTriggers()) {
			if (t.type == "after_staff_roll" && !movie) {
				movie = t.movie;
				ctext::movies::Log("MOVIE: ", t.mod, ": after staff roll -> ", t.movie);
			}
		}

		if (!movie)
			return;

#if defined(ENABLE_LOGGING)
		debugJumpPending = std::filesystem::exists("ctext_debug_ending");
#endif

		ENABLE_FN_HOOK(SceneManager_NextScene);
	}
}
