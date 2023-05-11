#include "src/trace_processor/lua/table.h"

#include "src/trace_processor/lua/liblua.h"
#include "src/trace_processor/lua/lua.h"
#include "src/trace_processor/db/table.h"
#include "perfetto/ext/base/string_utils.h"

namespace perfetto::trace_processor::lua {

namespace {

struct PerfettoTable {
  static constexpr char kMetatableName[] = "org.perfetto.TraceProcessor.table";
  static int kCounter;

  PerfettoTable(const Table* t, std::string n): table(t), name(std::move(n)) {}

  const Table* table;
  std::string name;
};

int PerfettoTable::kCounter = 0;

struct Columns {
  static constexpr char kMetatableName[] = "org.perfetto.TraceProcessor.table.columns";
  static int kCounter;

  explicit Columns(const Table* t): table(t) {}

  const Table* table;
};

int Columns::kCounter = 0;

int getsize(lua_State *L) {
  PerfettoTable* table = static_cast<PerfettoTable*>(lua_touserdata(L, 1));
  lua_pushinteger(L, table->table->row_count());
  return 1;
}

int tostring(lua_State *L) {
  PerfettoTable* table = static_cast<PerfettoTable*>(lua_touserdata(L, 1));
  lua_pushfstring(L, "perfetto_table: %s", table->name.c_str());
  return 1;
}

template<class T, class... Args>
T* create(lua_State* L, Args&&... args) {
   void* memory = internal::createLuaUserData(L, sizeof(T));
   T* result = new(memory) T(std::forward<Args>(args)...);

   // Create object metatable.
   std::string metatable_name = std::string(T::kMetatableName) + ":" + std::to_string(++T::kCounter);
   luaL_newmetatable(L, metatable_name.c_str());
   lua_pushstring(L, "__index");
   luaL_getmetatable(L, T::kMetatableName);
   lua_settable(L, -3); /* object_metatable._index = class_metatable */

   lua_setmetatable(L, -2);

   return result;
}

int columns_tostring(lua_State *L) {
  Columns* columns = static_cast<Columns*>(lua_touserdata(L, 1));
  std::vector<std::string> column_names;
  for (const auto& column: columns->table->columns()) {
    column_names.push_back(column.name());
  }
  lua_pushfstring(L, "columns: %s", base::Join(column_names, ", ").c_str());
  return 1;
}

static const struct luaL_Reg columns_metatable[] = {
  {"__tostring", columns_tostring},
  {nullptr, nullptr}
};

static const struct luaL_Reg perfetto_table_metatable[] = {
  {"size", getsize},
  {"__tostring", tostring},
  {nullptr, nullptr}
};

template <typename T>
void Register(lua_State* L, const luaL_Reg metatable_contents[]) {
  luaL_newmetatable(L, T::kMetatableName);
  lua_pushstring(L, "__index");
  lua_pushvalue(L, -2); /* pushes the metatable */
  lua_settable(L, -3); /* metatable._index = metatable */

  luaL_setfuncs(L, metatable_contents, 0);

  lua_pop(L, 1);  // Clear stack.
}

}  // namespace

void Init(lua_State* L) {
  Register<PerfettoTable>(L, perfetto_table_metatable);
  Register<Columns>(L, columns_metatable);
}

void CreateTable(lua_State* L, const Table* table, const std::string& name) {
   create<PerfettoTable>(L, table, name);

   /*
   // Init metadata.
   luaL_getmetatable(L, PerfettoTable::kMetatableName);
   lua_setmetatable(L, -2);

   // Columns:
   lua_pushliteral(L, "columns");
   create<Columns>(L, table);
   stackDump(L);
   lua_settable(L, -3);
   */


   // Export new object to the global namespace.
   lua_setglobal(L, name.c_str());
}

}  // namespace
