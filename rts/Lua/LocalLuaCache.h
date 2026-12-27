/* This file is part of the Spring engine (GPL v2 or later), see LICENSE.html */
#pragma once

#include "LuaInclude.h"
#include "lua_privileges.h"
#ifdef HEADLESS
#include <chrono>
#include <cstdlib>
#include <mutex>
#include <string_view>
#include <unordered_map>
#include "Net/GameServer.h"
#endif

namespace LocalLuaCache {
#ifdef HEADLESS
	using Clock = std::chrono::steady_clock;

	inline std::string_view Mode()
	{
		static const char* mode = std::getenv("OPENING_STUDIO_LUA_CACHE");
		return (CGameServer::localFrameStepRequested && mode) ? mode : "";
	}

	struct Stats {
		size_t hits = 0, misses = 0, rejected = 0;
		Clock::duration elapsed{};
	};

	struct Cache {
		std::mutex mutex;
		// Immutable after insertion. Rehashing preserves pointers to values.
		std::unordered_map<std::string, std::string> chunks;
		size_t bytes = 0;
		Stats stats;
	};

	inline Cache& GetCache()
	{
		static Cache cache;
		return cache;
	}

	inline int Write(lua_State*, const void* p, size_t n, void* data)
	{
		auto& bytes = *static_cast<std::string*>(data);
		if (n > (8u << 20) - bytes.size())
			return 1;
		if (n != 0)
			bytes.append(static_cast<const char*>(p), n);
		return 0;
	}
#endif

	inline int Load(lua_State* L, const char* src, size_t len, const char* name)
	{
#ifdef HEADLESS
		const auto mode = Mode();
		if ((mode == "ram" || mode == "profile") && len && len <= (4u << 20) && src[0] != LUA_SIGNATURE[0] && name) {
			const auto start = Clock::now();
			auto& cache = GetCache();
			constexpr size_t limit = 64u << 20;
			const std::string* bytes = nullptr;
			std::string key;
			bool store = false;
			if (mode == "ram") {
				key.assign(name);
				key.push_back('\0');
				key.append(src, len);
				std::lock_guard lock(cache.mutex);
				if (const auto it = cache.chunks.find(key); it != cache.chunks.end())
					bytes = &it->second;
				else
					store = cache.bytes + key.size() < limit && cache.chunks.size() < 16384;
			}

			// Only the output of this process's lua_dump can enter the privileged loader.
			// Never hold the cache lock while Lua may invoke finalizers.
			if (bytes) {
				if (luaL_loadbuffer_privileged(L, bytes->data(), bytes->size(), name, true) == 0) {
					std::lock_guard lock(cache.mutex);
					++cache.stats.hits;
					cache.stats.elapsed += Clock::now() - start;
					return 0;
				}
				lua_pop(L, 1);
			}

			const int error = luaL_loadbuffer(L, src, len, name);
			std::string dumped;
			if (store && !error && (lua_dump)(L, Write, &dumped) != 0)
				dumped.clear();
			std::lock_guard lock(cache.mutex);
			const size_t size = key.size() + dumped.size();
			if (!dumped.empty() && cache.bytes + size <= limit && cache.chunks.size() < 16384 &&
					cache.chunks.try_emplace(std::move(key), std::move(dumped)).second)
				cache.bytes += size;
			++cache.stats.misses;
			cache.stats.rejected += (bytes != nullptr);
			cache.stats.elapsed += Clock::now() - start;
			return error;
		}
#endif
		return luaL_loadbuffer(L, src, len, name);
	}

	inline void Report()
	{
#ifdef HEADLESS
		if (Mode() != "ram" && Mode() != "profile")
			return;
		auto& cache = GetCache();
		std::lock_guard lock(cache.mutex);
		const auto& s = cache.stats;
		LOG("[LocalLua] hits=%zu misses=%zu rejected=%zu bytes=%zu timeUs=%lld", s.hits, s.misses,
			s.rejected, cache.bytes, static_cast<long long>(std::chrono::duration_cast<std::chrono::microseconds>(s.elapsed).count()));
		cache.stats = {};
#endif
	}
}
