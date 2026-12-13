#ifndef MYSQLEDITOR_TABLE_H
#define MYSQLEDITOR_TABLE_H

#include <optional>
#include <string>
#include <vector>

#include <config.h>
#include <db_mysql.h>
#include <keyring.h>
#include <queries.h>

struct QueryEditorState {
    bool is_open = false;
    char sql_buffer[16384] = "SELECT 1;\n";
    QueryResult result;
    std::string error_msg;
    std::string status_msg;
};

struct CellEditState {
    bool active = false;
    bool just_started = false;
    int row = -1;
    int col = -1;
    char buffer[4096] = "";
};

struct ColumnMeta {
    std::string name;
    std::string type;
    bool is_nullable = false;
    bool has_default = false;
    std::string default_value;
    bool is_auto_increment = false;
};

struct AddRowColumn {
    ColumnMeta meta;
    std::string value;
    bool is_null = false;
    bool use_default = false;
};

struct AddRowState {
    bool is_open = false;
    std::vector<AddRowColumn> columns;
};

struct DeleteRowState {
    bool is_open = false;
    std::string where;
    std::string label;
};

struct AppState {
    std::optional<MySQLDB> db;

    fs::path profiles_path = get_profiles_path();
    fs::path last_session_path = get_last_session_path();
    std::vector<ServerProfile> profiles = load_profiles(profiles_path);
    int selected_profile = 0;
    std::string last_session;

    char preset_name[64] = "Localhost";
    char host[128] = "127.0.0.1";;
    int port = 3306;
    char user[64] = "root";
    char password[64] = "";

    std::string connect_error;
    std::string status_error;

    std::vector<std::string> databases;
    std::vector<std::string> tables;
    std::string current_db;
    std::string current_table;

    QueryResult table_data;
    int limit = 100;
    int offset = 0;

    std::string sort_column;
    bool sort_ascending = true;
    bool pending_reload = false;

    std::vector<ColumnMeta> column_meta;
    AddRowState add_row;
    DeleteRowState delete_row;

    bool auto_refresh = false;
    int auto_refresh_interval = 5;
    double last_refresh_time = 0.0;

    bool should_quit = false;
    bool remember_password = false;

    uint32_t connection_generation = 0;

    QueryEditorState query_editor;

    std::vector<std::string> primary_key_columns;
    CellEditState cell_edit;

    AppState() {
        apply_last_session();
    }

    void apply_profile(const int idx) {
        if (idx < 0 || idx >= static_cast<int>(profiles.size())) return;
        selected_profile = idx;
        const auto& p = profiles[idx];

        std::snprintf(preset_name, sizeof(preset_name), "%s", p.name.c_str());
        std::snprintf(host, sizeof(host), "%s", p.host.c_str());
        port = p.port;
        std::snprintf(user, sizeof(user), "%s", p.user.c_str());

        std::string saved_pw = keyring::lookup_password(p.name.c_str());
        std::snprintf(password, sizeof(password), "%s", saved_pw.c_str());
        remember_password = !saved_pw.empty();
    }

    void apply_last_session() {
        if (!fs::exists(last_session_path)) {
            apply_profile(0);
            return;
        }
        const LastSession last = load_last_session(last_session_path);
        last_session = last.name;

        for (int i = 0; i < static_cast<int>(profiles.size()); ++i) {
            if (!last.name.empty() && profiles[i].name == last.name) {
                apply_profile(i);
                return;
            }
        }

        std::snprintf(preset_name, sizeof(preset_name), "%s",
                      last.name.empty() ? "Custom" : last.name.c_str());
        std::snprintf(host, sizeof(host), "%s", last.host.c_str());
        port = last.port;
        std::snprintf(user, sizeof(user), "%s", last.user.c_str());
        password[0] = '\0';
        remember_password = false;
        selected_profile  = -1;
    }

    void disconnect() {
        db.reset();
        databases.clear();
        tables.clear();
        current_db.clear();
        current_table.clear();
        connect_error.clear();
        table_data = {};
        password[0] = '\0';
        query_editor.is_open = false;
        query_editor.result = {};
        query_editor.error_msg.clear();
        query_editor.status_msg.clear();
        primary_key_columns.clear();
        cell_edit.active = false;
        cell_edit.row = -1;
        cell_edit.col = -1;
        column_meta.clear();
        add_row.is_open = false;
        add_row.columns.clear();
        sort_column.clear();
        sort_ascending = true;
        pending_reload = false;
        connection_generation++;
        delete_row.is_open = false;
        delete_row.label.clear();
        delete_row.where.clear();

        apply_profile(selected_profile);
    }

    void reconnect() {
        auto res = MySQLDB::connect(
                    host,
                    user,
                    password,
                    "",
                    port
                );

        if (res) {
            db = std::move(*res);
            connection_generation++;
            status_error.clear();
            if (const auto dbs = db->execute(std::string(sql::SHOW_DATABASES)); dbs) {
                databases.clear();
                for (const auto& row : dbs->rows) {
                    databases.push_back(row[0]);
                }
            }

            if (!current_db.empty()) {
                if (auto ok = db->select_database(current_db); !ok) {
                    status_error = ok.error().formatted();
                    current_db.clear();
                    current_table.clear();
                }
            }
            if (!current_table.empty()) {
                pending_reload = true;
            }
        } else {
            connect_error = res.error().formatted();
        }
    }
};

void start_cell_edit(AppState& state, int row, int col);
void commit_cell_edit(AppState& state);
void set_cell_null(AppState &state, int row, int col);
void load_table_preview(AppState& state);
void load_column_metadata(AppState& state);
void load_primary_keys(AppState& state);
void select_table(AppState& state, const std::string& table_name);
void select_db(AppState& state, const std::string& db_name);
void open_add_row_dialog(AppState& state);
bool insert_row(AppState& state);
void request_delete_row(AppState& state, int row);
void execute_delete_row(AppState& state);

void render_table_browser(AppState& state);
void render_connect_dialog(AppState& state);
void render_menu_bar(AppState& state);
void render_query_editor(AppState& state);
void render_add_row_dialog(AppState& state);
void render_delete_row_dialog(AppState& state);

#endif
