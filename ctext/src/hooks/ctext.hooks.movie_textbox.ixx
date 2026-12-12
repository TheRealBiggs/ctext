module;

#include "helpers.hpp"

#include <cstdint>

export module ctext.hooks:movie_textbox;

import ct.addr;
import ctext.movies;

import std;

using namespace ct::addr;


// Movie trigger "after_textbox": play a movie when a given textbox closes.
//
//   { "type": "after_textbox", "location": 347, "line": 33, "movie": "movies/example.dat" }
//
// `location` is the event script number (Game/field/atel/Atel_NNNN.dat) and `line` the textbox's line number in the
// location's message file. Debug builds log every textbox as "textbox <line> in location <location>" to help find
// them. For each (location, line) the first mod in load order wins.
//
// Event scripts are the SNES event bytecode, run by an interpreter that mirrors the SNES CPU registers
// (EventEngine: Y = +0x24 holds the position of the current opcode). Textbox commands BB/C2 take a 16-bit line number
// in the PC build (3 bytes). When a matching textbox runs we arm the trigger; when the same event object reaches the
// next command (the textbox has closed) we request the movie through the game's own "play movie" message (as opcode C5
// does), skip that command and make the object yield. The field is paused while the movie scene runs; when it
// returns, the held command runs normally.
namespace {
	constexpr int OP_TEXTBOX = 0xBB;
	constexpr int OP_TEXTBOX_ALT = 0xC2;
	constexpr int TEXTBOX_CMD_SIZE = 3;
	constexpr int MSG_FIELD_PLAY_MOVIE = 9;  // field scene message: play movie (the number in bits 8+ is replaced)
	constexpr int YIELD_WAIT = 3;            // yield code used by the game's own movie opcode while waiting

	std::map<std::pair<int, int>, std::string> triggers;  // (location, line) -> movie

	struct Armed { int location; int object; int nextPc; std::string movie; };
	std::optional<Armed> armed;
	bool moviePlaying = false;
	bool forceYield = false;


	int Location(uint8_t* engine) { return *reinterpret_cast<int*>(engine + 0xBB4); }
	int Pc(uint8_t* engine) { return *reinterpret_cast<int*>(engine + 0x24); }
	int Object(uint8_t* engine) { return *reinterpret_cast<int*>(*reinterpret_cast<uint8_t**>(engine + 0x850) + 0x1180); }
	uint8_t ScriptByte(uint8_t* engine, int pc) { return (*reinterpret_cast<uint8_t**>(engine))[0x12001 + pc]; }

	void PlayFieldMovie() {
		// SceneManager::NextScene from the field; the game formats "000.dat" and our MovieScene_SetFileName hook
		// replaces it with the requested movie before pushing the movie scene.
		ADDR_AS(void(__fastcall*)(int), SCENE_MANAGER_NEXT_SCENE)(MSG_FIELD_PLAY_MOVIE);
	}


	// Runs one event opcode. thiscall(engine, opcode).
	FN_HOOK_A(
		__fastcall, void, EventEngine_ExecOpcode,
		EVENT_ENGINE_EXEC_OPCODE,
		uint8_t*, engine, void*, edx, int, opcode
	) {
		const int pc = Pc(engine);
		const int location = Location(engine);
		const int object = Object(engine);

		if (armed && armed->location == location && armed->object == object && armed->nextPc == pc) {
			if (moviePlaying) {
				// Back from the movie: run the command we held.
				ctext::movies::Log("MOVIE: resumed in location ", location);
				moviePlaying = false;
				armed.reset();
				return CALL_ORIG(EventEngine_ExecOpcode, engine, edx, opcode);
			}

			ctext::movies::RequestMovie(armed->movie);
			PlayFieldMovie();

			if (ctext::movies::MovieRequestTaken())
				moviePlaying = true;                 // movie scene pushed; hold this command until we're back
			else
				ctext::movies::CancelMovieRequest();  // the game didn't start it (e.g. mid-transition); retry next frame

			forceYield = true;
			return;
		}

		CALL_ORIG(EventEngine_ExecOpcode, engine, edx, opcode);

		if (opcode != OP_TEXTBOX && opcode != OP_TEXTBOX_ALT)
			return;

		const int line = ScriptByte(engine, pc + 1) | (ScriptByte(engine, pc + 2) << 8);

		// Textbox commands re-run every frame while the box is open; log each one once.
		static std::tuple<int, int, int> lastLogged{ -1, -1, -1 };
		if (lastLogged != std::make_tuple(location, line, pc)) {
			lastLogged = { location, line, pc };
			ctext::movies::Log("MOVIE: textbox ", line, " in location ", location);
		}

		const auto it = triggers.find({ location, line });
		if (it != triggers.end() && !armed) {
			armed = Armed{ location, object, pc + TEXTBOX_CMD_SIZE, it->second };
			ctext::movies::Log("MOVIE: armed after textbox ", line, " in location ", location);
		}
	}


	// Decides whether the event object yields after an opcode. thiscall(engine, opcode, pc).
	FN_HOOK_A(
		__fastcall, int, EventEngine_GetYield,
		EVENT_ENGINE_GET_YIELD,
		uint8_t*, engine, void*, edx, int, opcode, int, pc
	) {
		if (forceYield) {
			forceYield = false;
			return YIELD_WAIT;
		}

		return CALL_ORIG(EventEngine_GetYield, engine, edx, opcode, pc);
	}
}


export namespace ctext::hooks {
	void EnableMovieTextboxHooks() {
		for (const auto& t : ctext::movies::GetTriggers()) {
			if (t.type != "after_textbox")
				continue;

			const auto location = t.Int("location"), line = t.Int("line");
			if (!location || !line) {
				ctext::movies::Log("MOVIE: ", t.mod, ": after_textbox needs \"location\" and \"line\"");
				continue;
			}

			if (triggers.emplace(std::make_pair(int(*location), int(*line)), t.movie).second)
				ctext::movies::Log("MOVIE: ", t.mod, ": after textbox ", *line, " in location ", *location, " -> ", t.movie);
		}

		if (triggers.empty())
			return;

		ENABLE_FN_HOOK(EventEngine_ExecOpcode);
		ENABLE_FN_HOOK(EventEngine_GetYield);
	}
}
