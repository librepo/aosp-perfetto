#include "src/trace_processor/lua/lua.h"

#include "src/trace_processor/db/table.h"
#include "src/trace_processor/lua/liblua.h"
#include "src/trace_processor/lua/table.h"

namespace perfetto::trace_processor::lua {

namespace {

void printStackVariables(lua_State* L, int offset = 1) {
 int top = lua_gettop(L);
 for (int i = offset; i <= top; i++) { /* repeat for each level */
	 int t = lua_type(L, i);
	 switch (t) {
		 case LUA_TSTRING: /* strings */
			 printf("`%s'", lua_tostring(L, i));
			 break;

		 case LUA_TBOOLEAN: /* booleans */
			 printf(lua_toboolean(L, i) ? "true" : "false");
			 break;

		 case LUA_TNUMBER: /* numbers */
			 printf("%g", lua_tonumber(L, i));
			 break;

		 default: /* other values */
			 printf("%s", lua_typename(L, t));
			 break;
	 }
	 printf(" "); /* put a separator */
 }
 printf("\n"); /* end the listing */
}

} // namespace

namespace internal {

void* createLuaUserData(lua_State* L, size_t len) {
  return lua_newuserdata(L, len);
}

}  // namespace

void stackDump(lua_State* L) {
 int top = lua_gettop(L);
 printf("Stack (%d elements)", top);
 if (top > 0) {
   printf(": ");
 } else {
   printf("\n");
 }
 printStackVariables(L);
}


LuaEnvironment::LuaEnvironment(): state_(luaL_newstate()) {
  luaL_openlibs(state_);
  Init(state_);
}

LuaEnvironment::~LuaEnvironment() {
  lua_close(state_);
}

void LuaEnvironment::Run(const std::string& code) {
  if (code == "!dump") {
    stackDump(state_);
    return;
  }
  const char *retline = lua_pushfstring(state_, "return %s;", code.c_str());
  int status = luaL_loadbuffer(state_, retline, strlen(retline), "=stdin");
  if (status == LUA_OK) {
    lua_remove(state_, -2); // Remove modified string.
  } else {
    lua_pop(state_, 2); // Remove modified string and it loaded as a Lua chunk.
    // Load the original string.
    luaL_loadbuffer(state_, code.c_str(), code.size(), "=stdin");
  }
  int stack_size_before_call = lua_gettop(state_);
  int error = lua_pcall(state_, 0, LUA_MULTRET, 0);
  if (error) {
    fprintf(stderr, "%s\n", lua_tostring(state_, -1));
    lua_pop(state_, -1);
  }
  // +1 as the pcall removed the function pointer from the stack.
  int returned_args = lua_gettop(state_) - stack_size_before_call + 1;

  for (int i = 0; i < returned_args; ++i) {
    fprintf(stderr, "%s%c", luaL_tolstring(state_, stack_size_before_call + i, nullptr), i + 1 == returned_args ? '\n' : ' ');
  }
  lua_pop(state_, 2 * returned_args);
}

void LuaEnvironment::RegisterTable(const Table* table, const std::string& name) {
  CreateTable(state_, table, name);
}

}
