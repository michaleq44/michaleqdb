#include <db_mysql.h>

#include <queries.h>

MySQLError MySQLError::from_conn(MYSQL* conn, const std::string& context) {
    if (!conn) {
        return {0, "HY000", "Failed to allocate MYSQL handle"};
    }
    const uint32_t err_code = mysql_errno(conn);
    std::string state = mysql_sqlstate(conn);
    std::string msg = mysql_error(conn);

    if (!context.empty()) {
        msg = context + ": " + msg;
    }
    return {err_code, std::move(state), std::move(msg)};
}

std::string MySQLError::formatted() const {
    return "[Error: " + sql_state + ": " + message + "]";
}

std::expected<MySQLDB, MySQLError> MySQLDB::connect(
        const char* host, const char* user, const char* pass, const char* db, unsigned int port) {
    MYSQL* raw = mysql_init(nullptr);
    if (!raw) return std::unexpected(MySQLError::from_conn(nullptr));

    if (!mysql_real_connect(raw, host, user, pass, db, port, nullptr, 0)) {
        auto err = MySQLError::from_conn(raw, "Connection failed");
        mysql_close(raw);
        return std::unexpected(err);
    }

    MySQLDB inst;
    inst.conn.reset(raw);
    return inst;
}

std::expected<QueryResult, MySQLError> MySQLDB::execute(const std::string& query) const {
    if (mysql_query(conn.get(), query.c_str()) != 0) {
        return std::unexpected(MySQLError::from_conn(conn.get(), "Query failed"));
    }

    MYSQL_RES* raw_res = mysql_store_result(conn.get());
    if (!raw_res) {
        if (mysql_field_count(conn.get()) > 0) {
            return std::unexpected(MySQLError::from_conn(conn.get(), "Failed to fetch results."));
        }
        return QueryResult{.affected_rows = mysql_affected_rows(conn.get())};
    }

    std::unique_ptr<MYSQL_RES, decltype(&mysql_free_result)> res{raw_res, mysql_free_result};
    QueryResult output;

    const uint32_t num_fields = mysql_num_fields(res.get());
    MYSQL_FIELD* fields = mysql_fetch_fields(res.get());
    for (uint32_t i = 0; i < num_fields; ++i) {
        output.headers.emplace_back(fields[i].name);
    }

    MYSQL_ROW row;
    while ((row = mysql_fetch_row(res.get()))) {
        const unsigned long* lengths = mysql_fetch_lengths(res.get());

        std::vector<std::string> current_row;
        std::vector<uint8_t> current_nulls;

        current_row.reserve(num_fields);
        current_nulls.reserve(num_fields);

        for (uint32_t i = 0; i < num_fields; ++i) {
            if (row[i] == nullptr) {
                current_row.emplace_back();
                current_nulls.push_back(1);
            } else {
                current_row.emplace_back(row[i], lengths[i]);
                current_nulls.push_back(0);
            }
        }
        output.rows.push_back(std::move(current_row));
        output.nulls.push_back(std::move(current_nulls));
    }

    return output;
}

std::string MySQLDB::escape_string(const std::string_view input) const {
    std::string escaped;
    escaped.resize(input.size() * 2 + 1);
    const size_t len = mysql_real_escape_string(
        conn.get(), escaped.data(), input.data(), input.size()
    );
    escaped.resize(len);
    return escaped;
}

std::string escape_identifier(const std::string_view ident) {
    std::string out;
    out.reserve(ident.size() + 2);
    out.push_back('`');
    for (const char c : ident) {
        if (c == '\0') continue;
        if (c == '`') out.push_back('`');
        out.push_back(c);
    }
    out.push_back('`');

    return out;
}

std::string fill_sql_safe(const MySQLDB& db, const std::string_view tmpl, std::initializer_list<SqlArg> args) {
    std::string result(tmpl);
    for (const auto& [key, value, type] : args) {
        std::string safe_val;
        switch (type) {
            case SqlArgType::Identifier:
                safe_val = escape_identifier(value);
                break;
            case SqlArgType::String:
                safe_val = "'" + db.escape_string(value) + "'";
                break;
            case SqlArgType::Int:
                for (const char c : value) {
                    if (std::isdigit(c) || c == '-') safe_val += c;
                }
                if (safe_val.empty()) safe_val = "0";
                break;
            case SqlArgType::Raw:
                safe_val = std::string(value);
                break;
        }

        std::string placeholder = "{{" + std::string(key) + "}}";
        size_t pos = 0;
        while ((pos = result.find(placeholder, pos)) != std::string::npos) {
            result.replace(pos, placeholder.length(), safe_val);
            pos += safe_val.length();
        }
    }

    return result;
}

std::expected<void, MySQLError> MySQLDB::select_database(const std::string& db_name) const {
    if (!conn) {
        return std::unexpected(MySQLError::from_conn(nullptr, "Not connected"));
    }

    if (mysql_select_db(conn.get(), db_name.c_str()) != 0) {
        return std::unexpected(MySQLError::from_conn(conn.get(), "Failed to select database"));
    }

    return {};
}