/* This file is part of the Spring engine (GPL v2 or later), see LICENSE.html */

#include <limits>
#include <memory>

#include <catch_amalgamated.hpp>

#include "LuaInclude.h"
#include "System/LegacyFloatToInt.h"

TEST_CASE("Legacy x86 conversion preserves the sign of overflowing COB shield power")
{
	using spring::LegacyX86FloatToInt;
	constexpr int overflow = std::numeric_limits<int>::min();
	constexpr float cobScale = 65536.0f;
	CHECK(LegacyX86FloatToInt(32767.0f * cobScale) == 2147418112);
	CHECK(LegacyX86FloatToInt(32768.0f * cobScale) == overflow);
	CHECK(LegacyX86FloatToInt(570250.0625f * cobScale) == overflow);
	CHECK(LegacyX86FloatToInt(0x1.fffffep30f) == 2147483520);
	CHECK(LegacyX86FloatToInt(-12.75f) == -12);
	CHECK(LegacyX86FloatToInt(-0x1p31f) == overflow);
	CHECK(LegacyX86FloatToInt(-0x1p32f) == overflow);
	CHECK(LegacyX86FloatToInt(std::numeric_limits<float>::quiet_NaN()) == overflow);
}

TEST_CASE("Legacy Lua signal masks, timer sentinels and integer table keys")
{
	const std::unique_ptr<lua_State, decltype(&lua_close)> state(luaL_newstate(), lua_close);
	lua_State* L = state.get();
	REQUIRE(L != nullptr);

	lua_pushnumber(L, 0x1p32f);
	CHECK((luaL_checkint(L, -1) & 0xFFFFFF) == 0);
	lua_pushnumber(L, std::numeric_limits<float>::infinity());
	CHECK(luaL_optint(L, -1, 1) == std::numeric_limits<int>::min());

	lua_newtable(L);
	lua_pushnumber(L, -0x1p31f);
	lua_pushnumber(L, 42);
	lua_rawset(L, -3);
	lua_rawgeti(L, -1, std::numeric_limits<int>::min());
	CHECK(lua_tointeger(L, -1) == 42);
}
