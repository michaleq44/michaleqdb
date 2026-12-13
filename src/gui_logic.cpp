#include <tablegui.h>
#include <queries.h>

#include <imgui.h>

void select_db(AppState& state, const std::string& db_name) {
    if (!state.db) return;

    if (auto ok = state.db->select_database(db_name); !ok) {
        state.status_error = ok.error().formatted();
        return;
    }

    state.current_db = db_name;
    state.current_table.clear();
    state.tables.clear();
    state.status_error.clear();
    state.primary_key_columns.clear();
    state.cell_edit.active = false;
    state.table_data = {};
    state.cell_edit.active = false;
    state.cell_edit.row = -1;
    state.cell_edit.col = -1;
    state.offset = 0;
    state.sort_column.clear();
    state.sort_ascending = true;
    state.pending_reload = false;
    state.delete_row.is_open = false;
    state.delete_row.label.clear();
    state.delete_row.where.clear();

    std::string q = fill_sql_safe(*state.db, sql::GET_TABLES, {
        {"db", state.current_db, SqlArgType::String}
    });

    if (auto res = state.db->execute(q); res) {
        for (const auto& row : res->rows) {
            state.tables.push_back(row[0]);
        }
    } else {
        state.status_error = res.error().formatted();
    }
}

void select_table(AppState& state, const std::string& table_name) {
    state.current_table = table_name;
    state.offset = 0;
    state.cell_edit.active = false;
    state.sort_column.clear();
    state.sort_ascending = true;
    state.pending_reload = false;
    state.delete_row.is_open = false;
    state.delete_row.label.clear();
    state.delete_row.where.clear();
    load_primary_keys(state);
    load_column_metadata(state);
    load_table_preview(state);
}

void start_cell_edit(AppState& state, int row, int col) {
    if (state.primary_key_columns.empty()) {
        state.status_error = "Cannot edit: table has no primary key";
        return;
    }
    if (row < 0 || row >= static_cast<int>(state.table_data.rows.size())) return;
    const auto& row_data = state.table_data.rows[row];
    if (col < 0 || col >= static_cast<int>(row_data.size())) return;

    const std::string& cell = row_data[col];
    state.cell_edit.active = true;
    state.cell_edit.just_started = true;
    state.cell_edit.row = row;
    state.cell_edit.col = col;

    const bool is_null = state.table_data.is_null(row, col);
    const char* src = is_null ? "" : cell.c_str();
    std::snprintf(state.cell_edit.buffer, sizeof(state.cell_edit.buffer), "%s", src);
}

static void execute_cell_update(AppState& state, int row, int col,
    const std::string& new_value, bool is_null) {
    if (!state.db) {
        state.status_error = MySQLError::from_conn(nullptr, "Not connected").formatted();
        state.cell_edit.active = false;
        return;
    }
    if (state.primary_key_columns.empty()) {
        state.status_error = MySQLError{ .sql_state = "EDITOR", .message = "Cannot edit: Table has no primary key"}.formatted();
        state.cell_edit.active = false;
        return;
    }
    if (row < 0 || row >= static_cast<int>(state.table_data.rows.size())) {
        state.cell_edit.active = false;
        return;
    }
    const auto& row_data = state.table_data.rows[row];
    const auto& headers  = state.table_data.headers;
    if (col < 0 || col >= static_cast<int>(headers.size())) {
        state.cell_edit.active = false;
        return;
    }

    std::string where;
    for (size_t i = 0; i < state.primary_key_columns.size(); ++i) {
        if (i > 0) where += " AND ";

        const auto& pk_col = state.primary_key_columns[i];
        auto it = std::find(headers.begin(), headers.end(), pk_col);
        if (it == headers.end()) {
            state.status_error = MySQLError{ .sql_state = "EDITOR", .message = "Primary key column '" + pk_col + "' missing from result set"}.formatted();
            state.cell_edit.active = false;
            return;
        }
        const size_t pk_idx = static_cast<size_t>(std::distance(headers.begin(), it));
        const std::string& pk_val = row_data[pk_idx];

        where += escape_identifier(pk_col);
        if (state.table_data.is_null(row, pk_idx)) {
            where += " IS NULL";
        } else {
            where += " = '" + state.db->escape_string(pk_val) + "'";
        }
    }

    std::string q = is_null
        ? fill_sql_safe(*state.db, sql::UPDATE_CELL_NULL, {
            {"db",     state.current_db,    SqlArgType::Identifier},
            {"table",  state.current_table, SqlArgType::Identifier},
            {"column", headers[col],        SqlArgType::Identifier},
            {"where",  where,               SqlArgType::Raw}
        })
        : fill_sql_safe(*state.db, sql::UPDATE_CELL, {
            {"db",     state.current_db,    SqlArgType::Identifier},
            {"table",  state.current_table, SqlArgType::Identifier},
            {"column", headers[col],        SqlArgType::Identifier},
            {"value",  new_value,           SqlArgType::String},
            {"where",  where,               SqlArgType::Raw}
        });

    if (auto res = state.db->execute(q); res) {
        state.status_error.clear();
        state.cell_edit.active = false;
        load_table_preview(state);
    } else {
        state.status_error = res.error().formatted();
    }
}

void commit_cell_edit(AppState& state) {
    if (!state.cell_edit.active) return;
    execute_cell_update(
        state,
        state.cell_edit.row,
        state.cell_edit.col,
        std::string(state.cell_edit.buffer),
        false);
}

void set_cell_null(AppState &state, int row, int col) {
    execute_cell_update(state, row, col, "", true);
}
void load_table_preview(AppState& state) {
    if (!state.db || state.current_db.empty() || state.current_table.empty()) return;

    state.cell_edit.active = false;

    std::string order_clause;
    if (!state.sort_column.empty()) {
        order_clause = "ORDER BY " + escape_identifier(state.sort_column) + (state.sort_ascending ? "ASC" : "DESC");
    }

    std::string query = fill_sql_safe(*state.db, sql::PREVIEW_TABLE, {
        {"db", state.current_db, SqlArgType::Identifier},
        {"table", state.current_table, SqlArgType::Identifier},
        {"order", order_clause, SqlArgType::Raw},
        {"limit", std::to_string(state.limit), SqlArgType::Int},
        {"offset", std::to_string(state.offset), SqlArgType::Int}
    });

    if (auto res = state.db->execute(query); res) {
        state.table_data = std::move(*res);
        state.status_error.clear();
        state.last_refresh_time = ImGui::GetTime();
    } else {
        state.status_error = res.error().formatted();
    }
}

void load_primary_keys(AppState& state) {
    state.primary_key_columns.clear();
    if (!state.db || state.current_db.empty() || state.current_table.empty()) return;

    const std::string q = fill_sql_safe(*state.db, sql::GET_PRIMARY_KEYS, {
        {"db", state.current_db, SqlArgType::String},
        {"table", state.current_table, SqlArgType::String}
    });

    if (auto res = state.db->execute(q); res) {
        for (const auto& row : res->rows) {
            if (!row.empty()) state.primary_key_columns.push_back(row[0]);
        }
    }
}

void load_column_metadata(AppState& state) {
    state.column_meta.clear();
    if (!state.db || state.current_db.empty() || state.current_table.empty()) return;

    const std::string q = fill_sql_safe(*state.db, sql::GET_COLUMNS, {
        {"db", state.current_db, SqlArgType::String},
        {"table", state.current_table, SqlArgType::String}
    });

    if (auto res = state.db->execute(q); res) {
        for (const auto& row : res->rows) {
            ColumnMeta m;
            m.name = row[0];
            m.type = row[1];
            m.is_nullable = (row[2] == "YES");
            m.has_default = (row[3] == "1");
            m.default_value = row[4];
            m.is_auto_increment = (row[5].find("auto_increment") != std::string::npos);
            state.column_meta.push_back(m);
        }
    } else {
        state.status_error = res.error().formatted();
    }
}

void open_add_row_dialog(AppState& state) {
    if (!state.db || state.current_db.empty() || state.current_table.empty()) return;
    if (state.column_meta.empty()) {
        state.status_error = MySQLError{.sql_state = "EDITOR", .message = "Cannot add row: column metadata not loaded"}.formatted();
        return;
    }

    state.add_row.columns.clear();
    state.add_row.columns.reserve(state.column_meta.size());
    for (const auto& meta : state.column_meta) {
        AddRowColumn col;
        col.meta = meta;
        col.use_default = meta.is_auto_increment || meta.has_default;
        state.add_row.columns.push_back(std::move(col));
    }
    state.add_row.is_open = true;
}

bool insert_row(AppState& state) {
    std::string cols, vals;
    bool first = true;

    for (const auto& col : state.add_row.columns) {
        if (col.use_default) continue;

        if (!first) { cols += ", "; vals += ", "; }
        first = false;

        cols += escape_identifier(col.meta.name);
        if (col.is_null) {
            vals += "NULL";
        } else {
            vals += "'" + state.db->escape_string(col.value) + "'";
        }
    }

    const std::string q = first
        ? fill_sql_safe(*state.db, sql::INSERT_ROW_DEFAULT, {
            {"db", state.current_db, SqlArgType::Identifier},
            {"table", state.current_table, SqlArgType::Identifier}
        })
        : fill_sql_safe(*state.db, sql::INSERT_ROW, {
            {"db", state.current_db, SqlArgType::Identifier},
            {"table", state.current_table, SqlArgType::Identifier},
            {"columns", cols, SqlArgType::Raw},
            {"values", vals, SqlArgType::Raw}
        });

    if (auto res = state.db->execute(q); res) {
        state.status_error.clear();
        return true;
    } else {
        state.status_error = res.error().formatted();
        return false;
    }
}

void request_delete_row(AppState& state, int row) {
    if (!state.db || state.current_db.empty() || state.current_table.empty()) return;
    if (state.primary_key_columns.empty()) {
        state.status_error = MySQLError{ .sql_state = "EDITOR", .message = "Cannot delete: table has no primary key"}.formatted();
        return;
    }
    if (row < 0 || row >= state.table_data.rows.size()) return;

    const auto& row_data = state.table_data.rows[row];
    const auto& headers = state.table_data.headers;

    std::string where;
    std::string label;
    for (size_t i = 0; i < state.primary_key_columns.size(); ++i) {
        if (i > 0) { where += " AND "; label += ", "; }

        const auto& pk_col = state.primary_key_columns[i];
        auto it = std::find(headers.begin(), headers.end(), pk_col);
        if (it == headers.end()) {
            state.status_error =
                MySQLError{.sql_state = "EDITOR", .message = "Primary key column '" + pk_col + "' missing from result set"}.formatted();
            return;
        }
        const size_t pk_idx = static_cast<size_t>(std::distance(headers.begin(), it));
        const std::string& pk_val = row_data[pk_idx];

        where += escape_identifier(pk_col);
        label += pk_col + " = ";
        if (pk_val == "NULL") {
            where += " IS NULL ";
            label += "NULL";
        } else {
            where += " = '" + state.db->escape_string(pk_val) + "'";
            label += pk_val;
        }
    }

    state.delete_row.is_open = true;
    state.delete_row.where = std::move(where);
    state.delete_row.label = std::move(label);
}

void execute_delete_row(AppState& state) {
    if (!state.db || state.current_db.empty() || state.current_table.empty() || state.delete_row.where.empty()) return;

    const std::string q = fill_sql_safe(*state.db, sql::DELETE_ROW, {
        {"db", state.current_db, SqlArgType::Identifier},
        {"table", state.current_table, SqlArgType::Identifier},
        {"where", state.delete_row.where, SqlArgType::Raw}
    });

    if (auto res = state.db->execute(q); res) {
        state.status_error.clear();
    } else {
        state.status_error = res.error().formatted();
    }

    state.delete_row.is_open = false;
    state.delete_row.where.clear();
    state.delete_row.label.clear();
    load_table_preview(state);
}