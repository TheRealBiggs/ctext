module;

#include "helpers.hpp"

#include <cstdint>

export module ctext.hooks:movie;

import ct.addr;
import ctext.movies;

import std;

using namespace ct::addr;


namespace {
	// The game's own std::string::assign(const char*, size_t).
	using GameStringAssign = void* (__fastcall*)(void* self, void* edx, const char* str, size_t len);


	// Copies the requested movie name (e.g. "004.dat") into the game's global movie name, right before the movie
	// scene starts playing it. When a trigger requested a movie, the global name is replaced by the mod's file. It is
	// written with the game's own string assign so the memory stays with the game's allocator.
	FN_HOOK_A(
		__fastcall, void, MovieScene_SetFileName,
		MOVIE_SCENE_SET_FILE_NAME,
		const std::string*, name
	) {
		CALL_ORIG(MovieScene_SetFileName, name);

		const auto requested = ctext::movies::TakeMovieRequest();
		if (!requested)
			return;

		auto* gameName = ADDR_AS(std::string*, MOVIE_FILE_NAME);
		ctext::movies::Log("MOVIE: ", gameName->c_str(), " -> ", *requested);
		ADDR_AS(GameStringAssign, GAME_STRING_ASSIGN)(gameName, nullptr, requested->c_str(), requested->size());
	}
}


export namespace ctext::hooks {
	void EnableMovieHooks() {
		const auto& triggers = ctext::movies::GetTriggers();
		ctext::movies::Log("MOVIE: ", triggers.size(), " trigger(s) loaded");

		if (!triggers.empty())
			ENABLE_FN_HOOK(MovieScene_SetFileName);
	}
}
