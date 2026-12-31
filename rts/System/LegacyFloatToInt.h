/* This file is part of the Spring engine (GPL v2 or later), see LICENSE.html */

#pragma once

#include <limits>

namespace spring {
	// Replays from the 2026.07 and 2026.09 x86-64 releases depend on CVTTSS2SI.
	// In particular, saturating positive overflow changes the sign of SHIELD_POWER.
	constexpr int LegacyX86FloatToInt(float value)
	{
		static_assert(std::numeric_limits<int>::digits == 31);
		constexpr float limit = 0x1p31f; // INT_MAX rounds up to this float.
		return (value >= -limit && value < limit) ? static_cast<int>(value) : std::numeric_limits<int>::min();
	}
}
