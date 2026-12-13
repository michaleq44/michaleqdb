#include <util.h>

std::string quote_tsv(const std::string_view& str) {
    bool needs_quote = (str == "\\N");
    for (char c : str) {
        if (c == '\t' || c == '\n' || c == '\r' || c == '"') {
            needs_quote = true;
            break;
        }
    }
    if (!needs_quote) return std::string(str);

    std::string out;
    out.reserve(str.size() + 2);
    out.push_back('"');
    for (char c : str) {
        if (c == '"') out.push_back('"');
        out.push_back(c);
    }
    out.push_back('"');
    return std::move(out);
}

std::string json_escape(const std::string_view& str) {
    std::string out;
    out.reserve(str.size() + 2);
    for (const unsigned char c : str) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }

    return std::move(out);
}

std::string quote_keyval(const std::string_view& str) {
    bool needs_quote = (str == "\\N");
    for (char c : str) {
        if (c == ',' || c == '=' || c == '"' || c == '\n' || c == '\r' || c == '\t') {
            needs_quote = true;
            break;
        }
    }
    if (!needs_quote) return std::string(str);

    std::string out;
    out.reserve(str.size() + 2);
    out.push_back('"');
    for (char c : str) {
        if (c == '"') out.push_back('"');
        out.push_back(c);
    }
    out.push_back('"');
    return std::move(out);
}

std::string row_to_tsv(const QueryResult& result, int row_idx, bool with_headers) {
    std::string out;

    if (with_headers) {
        for (size_t i = 0; i < result.headers.size(); ++i) {
            if (i > 0) out.push_back('\t');
            out += quote_tsv(result.headers[i]);
        }
        out.push_back('\n');
    }

    const auto& row = result.rows[row_idx];
    for (size_t i = 0; i < row.size(); ++i) {
        if (i > 0) out.push_back('\t');
        if (result.is_null(row_idx, i)) {
            out += "\\N";
        } else {
            out += quote_tsv(row[i]);
        }
    }
    out.push_back('\n');
    return std::move(out);
}

std::string row_to_insert(const MySQLDB& db, std::string_view db_name, std::string_view table_name, const QueryResult& result, int row_idx) {
    if (row_idx < 0 || row_idx >= result.headers.size()) return {};
    const auto& r = result.rows[row_idx];

    std::string cols, vals;
    cols.reserve(result.headers.size() * 8);
    vals.reserve(r.size() * 16);

    for (size_t i = 0; i < result.headers.size() && i < r.size(); ++i) {
        if (i > 0) { cols += ", "; vals += ", "; }

        cols += escape_identifier(result.headers[i]);

        if (result.is_null(row_idx, i)) {
            vals += "NULL";
        } else {
            vals += "'";
            vals += db.escape_string(r[i]);
            vals += "'";
        }
    }

    std::string out;
    out.reserve(cols.size() + vals.size() + 64);
    out += "INSERT INTO ";
    out += escape_identifier(db_name);
    out += ".";
    out += escape_identifier(table_name);
    out += " (";
    out += cols;
    out += ") VALUES (";
    out += vals;
    out += ");";
    return std::move(out);
}

std::string row_to_json(const QueryResult& result, int row_idx) {
    if (row_idx < 0 || row_idx >= result.rows.size()) return {};
    const auto& r = result.rows[row_idx];

    std::string out;
    out.reserve(64 + result.headers.size() * 24);
    out += '{';

    for (size_t i = 0; i < result.headers.size() && i < r.size(); ++i) {
        if (i > 0) out += ',';
        out += "'";
        out += json_escape(result.headers[i]);
        out += '"';
        out += ':';
        if (result.is_null(row_idx, i)) {
            out += "null";
        } else {
            out += '"';
            out += json_escape(r[i]);
            out += '"';
        }
    }

    out += '}';
    return std::move(out);
}

std::string row_to_keyval(const QueryResult& result, int row_idx) {
    if (row_idx < 0 || row_idx >= result.rows.size()) return {};
    const auto& r = result.rows[row_idx];

    std::string out;
    out.reserve(result.headers.size() * 24);

    for (size_t i = 0; i < result.headers.size() && i < r.size(); ++i) {
        if (i > 0) out += ", ";
        out += quote_keyval(result.headers[i]);
        out += "=";
        if (result.is_null(row_idx, i)) {
            out += "NULL";
        } else {
            out += quote_keyval(r[i]);
        }
    }
    return std::move(out);
}