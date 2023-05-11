#ifndef SRC_TRACE_PROCESSOR_LUA_LUA_H_
#define SRC_TRACE_PROCESSOR_LUA_LUA_H_

#include <string>

struct lua_State;

namespace perfetto::trace_processor {
class Table;

namespace lua {


void stackDump(lua_State*);

namespace internal {
void* createLuaUserData(lua_State* L, size_t);
}  // namespace

class LuaEnvironment {
  public:
   LuaEnvironment();
   ~LuaEnvironment();

   void RegisterTable(const Table* table, const std::string& name);

   void Run(const std::string& code);

  private:
   lua_State* state_;
};

}  // namespace
}  // namespace

#endif
