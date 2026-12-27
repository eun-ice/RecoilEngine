/* This file is part of the Spring engine (GPL v2 or later), see LICENSE.html */
#pragma once

#ifdef HEADLESS
#include <cstdlib>
#include <string_view>
#include "Net/GameServer.h"
#endif

namespace LocalHeadlessAssets {
	// Process-local and opt-in. Keep graphical clients and stock playback untouched.
	inline bool Enabled(const char* option)
	{
#ifdef HEADLESS
		if (!CGameServer::localFrameStepRequested)
			return false;
		static const char* mode = std::getenv("OPENING_STUDIO_HEADLESS_ASSETS");
		return mode && (std::string_view(mode) == "minimal" || std::string_view(mode) == option);
#else
		return false;
#endif
	}
}
