#ifndef MYSQLEDITOR_DB_MYSQL_H
#define MYSQLEDITOR_DB_MYSQL_H

#include <cstdint>

#include <string>
#include <string_view>
#include <memory>
#include <vector>
#include <expected>

#include <mysql.h>

enum class SqlArgType {Identifier, String, Int, Raw};

struct SqlArg {
    std::string_view key;
    std::string_view value;
    SqlArgType type;
};

struct QueryResult {
    std::vector<std::string> headers;
    std::vector<std::vector<std::string>> rows;
    std::vector<std::vector<uint8_t>> nulls;
    uint64_t affected_rows = 0;

    bool is_null(const size_t r, const size_t c) const {
        return r < nulls.size() && c < nulls[r].size() && nulls[r][c] != 0;
    }
};

struct MySQLError {
    uint32_t code = 0;
    std::string sql_state;
    std::string message;

    static MySQLError from_conn(MYSQL* conn, const std::string& context = "");
    std::string formatted() const;
};

class MySQLDB {
public:
    static std::expected<MySQLDB, MySQLError> connect(
        const char* host, const char* user, const char* pass, const char* db, unsigned int port = 3306);

    std::expected<QueryResult, MySQLError> execute(const std::string& query) const;
    std::expected<void, MySQLError> select_database(const std::string& db_name) const;
    std::string escape_string(std::string_view input) const;

private:
    std::unique_ptr<MYSQL, decltype(&mysql_close)> conn{nullptr, &mysql_close};
};

std::string escape_identifier(const std::string_view ident);
std::string fill_sql_safe(const MySQLDB& db, std::string_view tmpl, std::initializer_list<SqlArg> args);

#endif
