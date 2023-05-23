
/*
 * Copyright (C) 2023 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#ifndef SRC_TRACE_PROCESSOR_SQLITE_SQLITE_TOKENIZER_H_
#define SRC_TRACE_PROCESSOR_SQLITE_SQLITE_TOKENIZER_H_

#include <optional>
#include <string_view>

// List of tokens returnable by |SqliteTokenizer|
// 1:1 matches the defintions in SQLite.
#define TK_SEMI 1
#define TK_LP 22
#define TK_RP 23
#define TK_COMMA 25
#define TK_NE 52
#define TK_EQ 53
#define TK_GT 54
#define TK_LE 55
#define TK_LT 56
#define TK_GE 57
#define TK_ID 59
#define TK_BITAND 102
#define TK_BITOR 103
#define TK_LSHIFT 104
#define TK_RSHIFT 105
#define TK_PLUS 106
#define TK_MINUS 107
#define TK_STAR 108
#define TK_SLASH 109
#define TK_REM 110
#define TK_CONCAT 111
#define TK_PTR 112
#define TK_BITNOT 114
#define TK_STRING 117
#define TK_DOT 141
#define TK_FLOAT 153
#define TK_BLOB 154
#define TK_INTEGER 155
#define TK_VARIABLE 156
#define TK_SPACE 183
#define TK_ILLEGAL 184

// Generic constant which replaces all the keywords in SQLite as we do not
// care about the distinguishing between the vast majority of them.
#define TK_GENERIC_KEYWORD 1000

namespace perfetto {
namespace trace_processor {

// Tokenizes SQL statements according to SQLite SQL language specification:
// https://www2.sqlite.org/hlr40000.html
//
// Usage of this class:
// SqliteTokenizer tzr;
// tzr.Reset(my_sql_string.c_str());
// for (auto t = tzr.Next(); t.token_type != TK_SEMI; t = tzr.Next()) {
//   // Handle t here
// }
class SqliteTokenizer {
 public:
  // A single SQL token according to the SQLite standard.
  struct Token {
    // The string contents of the token.
    std::string_view str;

    // The type of the token. Will be one of the TK_* constants above.
    int token_type;
  };

  // Returns the next SQL token.
  Token Next();

  // Returns the next SQL token which is not of type TK_SPACE.
  Token NextIgnoringSpace();

  // Resets the state of the tokenizer and initializes it to tokenize |ptr|.
  void Reset(const char* ptr) {
    sql_ = ptr;
    ptr_ = ptr;
  }

  // Returns the pointer to the start of the next token which will be returned.
  const char* ptr() const { return ptr_; }

 private:
  const unsigned char* unsigned_ptr() const {
    return reinterpret_cast<const unsigned char*>(ptr_);
  }

  const char* sql_ = nullptr;
  const char* ptr_ = nullptr;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_SQLITE_SQLITE_TOKENIZER_H_
