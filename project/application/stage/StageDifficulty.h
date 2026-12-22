#pragma once

namespace StageRoute {
	enum class StageDifficulty { None, Easy, Hard };

	inline const char* DifficultyName(StageDifficulty difficulty) {
		switch (difficulty) {
		case StageDifficulty::Easy: return "Easy";
		case StageDifficulty::Hard: return "Hard";
		default: return "None";
		}
	}
}
