#ifndef MICHALEQDB_UTIL_H
#define MICHALEQDB_UTIL_H

#include <string>
#include <string_view>

#include <db_mysql.h>
#include <tablegui.h>

std::string quote_tsv(const std::string_view& str);
std::string json_escape(const std::string_view& str);
std::string quote_keyval(const std::string_view& str);

std::string row_to_tsv(const QueryResult& result, int row_idx, bool with_headers);
std::string row_to_insert(const MySQLDB& db, std::string_view db_name, std::string_view table_name, const QueryResult& result, int row_idx);
std::string row_to_json(const QueryResult& result, int row_idx);
std::string row_to_keyval(const QueryResult& result, int row_idx);

#endif