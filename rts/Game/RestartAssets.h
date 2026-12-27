/* This file is part of the Spring engine (GPL v2 or later), see LICENSE.html */
#pragma once
#include <memory>
#include <utility>
#include <vector>

// One pending handoff, consumed during the next graphical load. Only the
// game load and teardown threads access these slots, never simultaneously.
namespace RestartAssets {
	inline bool active = false;
	inline bool saving = false;
	inline bool ready = false;
	inline bool match = false;
	inline std::vector<void(*)()> cleanup;
	template<class T> inline std::unique_ptr<T> slot;
	// T owns its resources. Clear all remaining slots while GL is still alive.
	template<class T> T& Store() {
		if (!slot<T>) {
			slot<T> = std::make_unique<T>();
			static const bool registered = [] {
				cleanup.push_back([] { slot<T>.reset(); });
				return true;
			}();
			(void)registered;
		}
		return *slot<T>;
	}
	template<class T> std::unique_ptr<T> Take() {
		return match ? std::move(slot<T>) : nullptr;
	}
	inline void Clear() {
		for (auto clear: cleanup)
			clear();
		active = false;
		saving = false;
		match = false;
		ready = false;
	}
}
