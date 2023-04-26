// Copyright (C) 2023 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

export function generateSqlWithInternalLayout(
    columns: string[],
    layoutParams: {ts: string, dur: string},
    sourceTable: string,
    whereClause: string,
    orderByClause: string): string {
  let sql = `SELECT ` + columns.toString() + ', internal_layout(' +
      layoutParams.ts + ',' + layoutParams.dur + ') over (ORDER BY ' +
      layoutParams.ts +
      ' ROWS BETWEEN UNBOUNDED PRECEDING AND CURRENT ROW) AS depth' +
      ' FROM ' + sourceTable;
  if (whereClause !== '') {
    sql += ' WHERE ' + whereClause;
  }
  if (orderByClause !== '') {
    sql += ' ORDER BY ' + orderByClause;
  }
  sql += ';';
  return sql;
}
