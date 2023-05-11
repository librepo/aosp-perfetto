#ifndef SRC_TRACE_PROCESSOR_LUA_TABLE_H_
#define SRC_TRACE_PROCESSOR_LUA_TABLE_H_

#include <string>

struct lua_State;

namespace perfetto::trace_processor {
class Table;

namespace lua {

void Init(lua_State* L);

void CreateTable(lua_State* L, const Table* table, const std::string& name);

}  // namespace
}  // namespace

#endif
