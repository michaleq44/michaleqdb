#include <algorithm>
#include <chrono>

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <tablegui.h>
#include <db_mysql.h>
#include <imgui_internal.h>
#include <queries.h>
#include <util.h>

void render_table_browser(AppState& state) {
    if (state.pending_reload && state.db && !state.current_table.empty()) {
        state.pending_reload = false;
        load_table_preview(state);
    }
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);

    ImGuiWindowFlags window_flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBringToFrontOnFocus;
    ImGui::Begin("MainWorkspace", nullptr, window_flags);

    // DB+TABLE EXPLORER
    ImGui::BeginChild("Sidebar", ImVec2(240, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX);

    if (ImGui::Button("SQL Query Editor", ImVec2(-1, 0))) {
        state.query_editor.is_open = true;
        ImGui::SetWindowFocus("SQL Query Editor");
    }

    ImGui::Separator();

    if (ImGui::Button("Refresh DBs", ImVec2(-1, 0)) && state.db) {
        if (auto res = state.db->execute(std::string(sql::SHOW_DATABASES))) {
            state.databases.clear();
            for (const auto& row : res->rows) state.databases.push_back(row[0]);
        }
    }

    ImGui::Separator();

    // db dropdown
    if (ImGui::BeginCombo("DB", state.current_db.empty() ? "Select DB..." : state.current_db.c_str())) {
        for (const auto& db_name : state.databases) {
            bool is_selected = state.current_db == db_name;
            if (ImGui::Selectable(db_name.c_str(), is_selected)) {
                select_db(state, db_name);
            }
            if (is_selected) {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }

    ImGui::SeparatorText("Tables");
    for (const auto& tbl : state.tables) {
        if (ImGui::Selectable(tbl.c_str(), state.current_table == tbl)) {
            select_table(state, tbl);
        }
    }
    ImGui::EndChild();

    ImGui::SameLine();

    // TABLE VIEW
    ImGui::BeginChild("DataPane", ImVec2(0, 0));

    if (!state.status_error.empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "%s", state.status_error.c_str());
    }

    // top bar
    if (!state.current_table.empty()) {
        ImGui::Text("%s.%s", state.current_db.c_str(), state.current_table.c_str());
        ImGui::SameLine(0, 20);

        if (ImGui::Button("< Prev") && state.offset > 0) {
            state.offset = std::max(0, state.offset - state.limit);
            load_table_preview(state);
        }
        ImGui::SameLine();
        ImGui::Text("%d - %d", state.offset + 1, state.offset + static_cast<int>(state.table_data.rows.size()));
        ImGui::SameLine();
        if (ImGui::Button("Next >") && static_cast<int>(state.table_data.rows.size()) == state.limit) {
            state.offset += state.limit;
            load_table_preview(state);
        }
        ImGui::SameLine(0, 20);
        ImGui::SetNextItemWidth(100);
        if (ImGui::InputInt("Limit", &state.limit, 50, 100)) {
            state.limit = std::clamp(state.limit, 1, 10000);
            load_table_preview(state);
        }

        ImGui::SameLine(0, 20);
        if (ImGui::Button("Add Row")) {
            open_add_row_dialog(state);
        }

        ImGui::SameLine(0, 20);
        if (ImGui::Button("Refresh")) {
            load_table_preview(state);
        }

        ImGui::SameLine();
        if (ImGui::Checkbox("Auto", &state.auto_refresh) && state.auto_refresh) {
            state.last_refresh_time = ImGui::GetTime();
        }

        if (state.auto_refresh) {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(80);
            if (ImGui::InputInt("s", &state.auto_refresh_interval, 1, 5)) {
                state.auto_refresh_interval = std::clamp(state.auto_refresh_interval, 1, 300);
            }
            ImGui::SameLine();
            ImGui::TextDisabled("(%.0fs ago)", ImGui::GetTime() - state.last_refresh_time);
        }

        if (state.primary_key_columns.empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "No primary key detected - cell editing disabled");
        }

        if (state.auto_refresh && !state.cell_edit.active && !state.delete_row.is_open) {
            const double now = ImGui::GetTime();
            if (now - state.last_refresh_time >= state.auto_refresh_interval) {
                load_table_preview(state);
            }
        }
    }

    ImGui::Separator();

    // data
    const int col_count = static_cast<int>(state.table_data.headers.size());
    if (col_count > 0) {
        ImGuiTableFlags table_flags =
            ImGuiTableFlags_Borders |
            ImGuiTableFlags_RowBg |
            ImGuiTableFlags_Resizable |
            ImGuiTableFlags_Reorderable |
            ImGuiTableFlags_ScrollX |
            ImGuiTableFlags_ScrollY |
            ImGuiTableFlags_Sortable |
            ImGuiTableFlags_SortTristate;

        std::string table_id = "PreviewGrid_" + std::to_string(state.connection_generation) + "_" + state.current_table;

        if (ImGui::BeginTable(table_id.c_str(), col_count, table_flags)) {
            ImGui::TableSetupScrollFreeze(0, 1);
            for (const auto& col_name : state.table_data.headers) {
                ImGui::TableSetupColumn(col_name.c_str());
            }

            ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
            for (int i = 0; i < col_count; ++i) {
                ImGui::TableSetColumnIndex(i);
                ImGui::PushID(i);
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, 0));
                ImGui::TableHeader(state.table_data.headers[i].c_str());
                ImGui::PopStyleVar();
                ImGui::PopID();

                if (ImGui::IsItemHovered() && !ImGui::IsItemActive()) {
                    for (const auto& meta : state.column_meta) {
                        if (meta.name == state.table_data.headers[i]) {
                            ImGui::BeginTooltip();
                            ImGui::TextUnformatted(meta.type.c_str());
                            if (!meta.is_nullable) {
                                ImGui::TextDisabled("NOT NULL");
                            }
                            if (meta.is_auto_increment) {
                                ImGui::TextDisabled("AUTO_INCREMENT");
                            }
                            if (meta.has_default) {
                                ImGui::TextDisabled("DEFAULT %s", meta.default_value.empty() ? "''" : meta.default_value.c_str());
                            }
                            ImGui::EndTooltip();
                            break;
                        }
                    }
                }
            }

            if (ImGuiTableSortSpecs* specs = ImGui::TableGetSortSpecs()) {
                bool changed = false;

                if (specs->SpecsDirty) {
                    if (specs->SpecsCount > 0) {
                        const auto& spec = specs->Specs[0];
                        if (spec.ColumnIndex >= 0 &&
                            spec.ColumnIndex < static_cast<int>(state.table_data.headers.size())) {
                            state.sort_column = state.table_data.headers[spec.ColumnIndex];
                            state.sort_ascending = (spec.SortDirection == ImGuiSortDirection_Ascending);
                            changed = true;
                        }
                    } else {
                        state.sort_column.clear();
                        changed = true;
                    }
                    specs->SpecsDirty = false;
                }

                if (changed) {
                    state.offset = 0;
                    state.pending_reload = true;
                }
            }

            const bool can_edit = !state.primary_key_columns.empty();

            ImGuiListClipper clipper;
            clipper.Begin(static_cast<int>(state.table_data.rows.size()));
            while (clipper.Step()) {
                for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                    ImGui::TableNextRow();
                    for (int col = 0; col < col_count; ++col) {
                        ImGui::TableSetColumnIndex(col);
                        const std::string& cell = state.table_data.rows[row][col];
                        const bool is_null = state.table_data.is_null(row, col);

                        ImGui::PushID(row);
                        ImGui::PushID(col);

                        const bool is_editing = state.cell_edit.active && state.cell_edit.row == row && state.cell_edit.col == col;

                        if (is_editing) {
                            ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, IM_COL32(50, 85, 50, 255));

                            ImGui::SetNextItemWidth(-1.0f);
                            if (state.cell_edit.just_started) {
                                ImGui::SetKeyboardFocusHere();
                                state.cell_edit.just_started = false;
                            }
                            const bool enter = ImGui::InputText(
                               "##cell_edit",
                               state.cell_edit.buffer,
                               sizeof(state.cell_edit.buffer),
                               ImGuiInputTextFlags_EnterReturnsTrue |
                               ImGuiInputTextFlags_AutoSelectAll);
                            const bool deactivated = ImGui::IsItemDeactivated();
                            const bool escape = ImGui::IsKeyPressed(ImGuiKey_Escape);

                            if (enter) {
                                commit_cell_edit(state);
                            } else if (escape) {
                                state.cell_edit.active = false;
                            } else if (deactivated) {
                                state.cell_edit.active = false;
                            }
                        } else {
                            const ImVec2 cell_pos = ImGui::GetCursorPos();

                            if (ImGui::Selectable("##cell", false,
                                    ImGuiSelectableFlags_AllowDoubleClick)) {
                                if (ImGui::IsMouseDoubleClicked(0) && can_edit) {
                                    start_cell_edit(state, row, col);
                                }
                            }

                            if (ImGui::BeginPopupContextItem()) {
                                if (ImGui::MenuItem("Copy", nullptr, false)) {
                                    ImGui::SetClipboardText(state.table_data.rows[row][col].c_str());
                                }
                                if (ImGui::BeginMenu("Copy Row")) {
                                    if (ImGui::MenuItem("TSV")) {
                                        ImGui::SetClipboardText(row_to_tsv(state.table_data, row, false).c_str());
                                    }
                                    if (ImGui::MenuItem("TSV + headers")) {
                                        ImGui::SetClipboardText(row_to_tsv(state.table_data, row, true).c_str());
                                    }
                                    ImGui::Separator();
                                    if (ImGui::MenuItem("INSERT statement")) {
                                        ImGui::SetClipboardText(row_to_insert(*state.db, state.current_db, state.current_table, state.table_data, row).c_str());
                                    }
                                    if (ImGui::MenuItem("JSON")) {
                                        ImGui::SetClipboardText(row_to_json(state.table_data, row).c_str());
                                    }
                                    if (ImGui::MenuItem("key=value")) {
                                        ImGui::SetClipboardText(row_to_keyval(state.table_data, row).c_str());
                                    }
                                    ImGui::EndMenu();
                                }
                                if (ImGui::MenuItem("Edit", nullptr, false, can_edit)) {
                                    start_cell_edit(state, row, col);
                                }
                                if (ImGui::MenuItem("Set NULL", nullptr, false,
                                        can_edit && !is_null)) {
                                    set_cell_null(state, row, col);
                                }
                                ImGui::Separator();
                                if (ImGui::MenuItem("Delete Row...", nullptr, false, can_edit)) {
                                    request_delete_row(state, row);
                                }
                                if (!can_edit) {
                                    ImGui::MenuItem("(no primary key)", nullptr, false, false);
                                }
                                ImGui::EndPopup();
                            }

                            ImGui::SetCursorPos(ImVec2(
                                cell_pos.x + ImGui::GetStyle().FramePadding.x,
                                cell_pos.y + ImGui::GetStyle().FramePadding.y));
                            if (is_null) {
                                ImGui::TextDisabled("NULL");
                            } else {
                                ImGui::TextUnformatted(cell.c_str());
                            }
                        }

                        ImGui::PopID();
                        ImGui::PopID();
                    }
                }
            }
            ImGui::EndTable();
        }
    } else if (!state.current_table.empty()) {
        ImGui::TextDisabled("Table is empty.");
    } else {
        ImGui::TextDisabled("Select DB and table.");
    }

    ImGui::EndChild();
    ImGui::End();
}

void render_connect_dialog(AppState& state) {
    if (state.db.has_value()) return;

    if (!ImGui::IsPopupOpen("Connect to MySQL")) {
        ImGui::OpenPopup("Connect to MySQL");
    }

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(400, 0), ImGuiCond_Appearing);

    ImGuiWindowFlags flags = ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove;
    if (ImGui::BeginPopupModal("Connect to MySQL", nullptr, flags)) {
        std::string preview_label;
        if (state.selected_profile >= 0 && state.selected_profile < static_cast<int>(state.profiles.size())) {
            preview_label = state.profiles[state.selected_profile].name;
            if (preview_label == state.last_session) preview_label += " *";
        } else {
            preview_label = "Custom...";
        }

        if (ImGui::BeginCombo("Saved Presets", preview_label.c_str())) {
            for (int i = 0; i < static_cast<int>(state.profiles.size()); ++i) {
                bool is_selected = state.selected_profile == i;
                std::string item_label = state.profiles[i].name + ((state.profiles[i].name == state.last_session) ? " *" : "") + "##" + std::to_string(i);
                if (ImGui::Selectable(item_label.c_str(), is_selected)) {
                    state.apply_profile(i);
                }
                if (is_selected) ImGui::SetItemDefaultFocus();
                if (is_selected) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }

        ImGui::Separator();
        ImGui::Spacing();

        ImGui::InputText("Server Preset", state.preset_name, sizeof(state.preset_name));
        ImGui::InputText("Host", state.host, sizeof(state.host));
        ImGui::InputInt("Port", &state.port);
        ImGui::InputText("Username", state.user, sizeof(state.user));
        ImGui::InputText("Password", state.password, sizeof(state.password), ImGuiInputTextFlags_Password);

        ImGui::Spacing();
        if (ImGui::Button("Save Preset")) {
            std::string name_str = state.preset_name[0] ? state.preset_name : state.host;
            ServerProfile update{
                .name = name_str,
                .host = state.host,
                .port = state.port,
                .user = state.user
            };

            auto it = std::find_if(state.profiles.begin(), state.profiles.end(),
                [&](const ServerProfile& profile) -> bool { return profile.name == name_str; });

            if (it != state.profiles.end()) {
                *it = update;
                state.selected_profile = static_cast<int>(std::distance(state.profiles.begin(), it));
            } else {
                state.profiles.push_back(update);
                state.selected_profile = static_cast<int>(state.profiles.size()) - 1;
            }
            save_profiles(state.profiles, state.profiles_path);

            if (state.remember_password && state.password[0] != '\0') {
                if (!keyring::store_password(name_str, state.password)) {
                    state.connect_error = MySQLError{.sql_state = "libsecret", .message = "Failed to save password to system keyring."}.formatted();
                }
            } else {
                keyring::delete_password(name_str);
            }
        }

        ImGui::SameLine();
        if (state.profiles.size() > 1 && ImGui::Button("Delete Preset")) {
            if (state.selected_profile >= 0 && state.selected_profile < static_cast<int>(state.profiles.size())) {
                std::string deleted_name = state.profiles[state.selected_profile].name;

                keyring::delete_password(deleted_name);

                state.profiles.erase(state.profiles.begin() + state.selected_profile);
                save_profiles(state.profiles, state.profiles_path);
                state.apply_profile(0);
            }
        }

        ImGui::SameLine();
        ImGui::Checkbox("Save password", &state.remember_password);

        if (!state.connect_error.empty()) {
            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.35f, 0.35f, 1.0f));
            ImGui::TextWrapped("%s", state.connect_error.c_str());
            ImGui::PopStyleColor();
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        bool trigger_connect = ImGui::Button("Connect", ImVec2(120, 0)) ||
            ImGui::IsKeyPressed(ImGuiKey_Enter) ||
            ImGui::IsKeyPressed(ImGuiKey_KeypadEnter);

        if (trigger_connect) {
            state.connect_error.clear();

            auto res = MySQLDB::connect(
                state.host,
                state.user,
                state.password,
                "",
                state.port
            );
            if (res) {
                state.db = std::move(*res);
                state.connection_generation++;
                if (const auto dbs = state.db->execute(std::string(sql::SHOW_DATABASES)); dbs) {
                    state.databases.clear();
                    for (const auto& row : dbs->rows) {
                        state.databases.push_back(row[0]);
                    }
                }
                LastSession last;
                last.name = state.preset_name;
                last.host = state.host;
                last.port = state.port;
                last.user = state.user;
                save_last_session(last, state.last_session_path);

                state.last_session = last.name;

                ImGui::CloseCurrentPopup();
            } else {
                state.connect_error = res.error().formatted();
            }
        }
        ImGui::EndPopup();
    }
}

void render_menu_bar(AppState& state) {
    if (ImGui::BeginMainMenuBar()) {
        if (ImGui::BeginMenu("Connection")) {
            if (ImGui::MenuItem("Reconect...", "Ctrl+Shift+R", false, state.db.has_value())) {
                state.reconnect();
            }
            if (ImGui::MenuItem("Switch Server...", "Ctrl+Shift+S", false, state.db.has_value())) {
                state.disconnect();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Quit", "Alt+F4")) {
                state.should_quit = true;
            }
            ImGui::EndMenu();
        }

        if (state.db.has_value()) {
            const ImGuiStyle& style = ImGui::GetStyle();
            std::string status = std::string(state.user) + "@" + state.host + ":" + std::to_string(state.port);

            const float text_w = ImGui::CalcTextSize(status.c_str()).x;
            const float btn1_w = ImGui::CalcTextSize("Reconnect").x + style.FramePadding.x * 2.0f;
            const float btn2_w = ImGui::CalcTextSize("Switch Server").x + style.FramePadding.x * 2.0f;
            const float total = text_w + btn1_w + btn2_w + style.ItemSpacing.x * 2.0f;
            const float avail = ImGui::GetContentRegionAvail().x;

            if (avail > total) {
                ImGui::SameLine(ImGui::GetCursorPosX() + (avail - total));
            }

            ImGui::TextDisabled("%s", status.c_str());
            ImGui::SameLine();
            if (ImGui::SmallButton("Reconnect")) {
                state.reconnect();
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Switch Server")) {
                state.disconnect();
            }
        }

        ImGui::EndMainMenuBar();
    }
}

void render_query_editor(AppState& state) {
    auto &qe = state.query_editor;
    if (!qe.is_open || !state.db) return;

    ImGui::SetNextWindowSize(ImVec2(720, 500), ImGuiCond_FirstUseEver);

    if (ImGui::Begin("SQL Query Editor", &qe.is_open)) {
        // top toolbar
        bool run_clicked = ImGui::Button("Run (Ctrl+Enter)");
        ImGui::SameLine();
        if (ImGui::Button("Clear")) {
            qe.sql_buffer[0] = '\0';
            qe.error_msg.clear();
            qe.status_msg.clear();
        }

        if (!qe.status_msg.empty()) {
            ImGui::SameLine(0, 20);
            ImGui::TextDisabled("%s", qe.status_msg.c_str());
        }

        ImGuiInputTextFlags input_flags = ImGuiInputTextFlags_AllowTabInput;
        ImGui::InputTextMultiline(
            "##SqlEditorInput",
            qe.sql_buffer,
            sizeof(qe.sql_buffer),
            ImVec2(-1.0f, 160.0f),
            input_flags
        );

        ImGuiIO& io = ImGui::GetIO();
        bool ctrl_enter = ImGui::IsItemFocused() && io.KeyCtrl && (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter));

        if (run_clicked || ctrl_enter) {
            qe.error_msg.clear();
            qe.status_msg.clear();

            auto start = std::chrono::steady_clock::now();
            auto res = state.db->execute(qe.sql_buffer);
            auto end = std::chrono::steady_clock::now();
            double ms = std::chrono::duration<double, std::milli>(end - start).count();

            load_table_preview(state);

            if (res) {
                qe.result = std::move(*res);
                if (qe.result.headers.empty()) {
                    qe.status_msg = "OK (" + std::to_string(qe.result.affected_rows) + " rows affected (" +
                        std::to_string(static_cast<int>(ms)) + " ms)";
                } else {
                    qe.status_msg = std::to_string(qe.result.rows.size()) + " rows returned (" +
                        std::to_string(static_cast<int>(ms)) + " ms)";
                }
            } else {
                qe.error_msg = res.error().formatted();
                qe.result = {};
            }
        }

        ImGui::Separator();

        if (!qe.error_msg.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.35f, 0.35f, 1.0f));
            ImGui::TextWrapped("%s", qe.error_msg.c_str());
            ImGui::PopStyleColor();
        } else if (!qe.result.headers.empty()) {
            const int col_count = static_cast<int>(qe.result.headers.size());
            ImGuiTableFlags table_flags =
                ImGuiTableFlags_Borders |
                ImGuiTableFlags_RowBg |
                ImGuiTableFlags_Resizable |
                ImGuiTableFlags_ScrollX |
                ImGuiTableFlags_ScrollY;

            if (ImGui::BeginTable("QueryResultGrid", col_count, table_flags)) {
                ImGui::TableSetupScrollFreeze(0, 1);
                for (const auto& col_name : qe.result.headers) {
                    ImGui::TableSetupColumn(col_name.c_str());
                }
                ImGui::TableHeadersRow();

                ImGuiListClipper clipper;
                clipper.Begin(static_cast<int>(qe.result.rows.size()));
                while (clipper.Step()) {
                    for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                        ImGui::TableNextRow();
                        for (int col = 0; col < col_count; ++col) {
                            ImGui::TableSetColumnIndex(col);
                            const std::string& cell = qe.result.rows[row][col];
                            const bool is_null = qe.result.is_null(row, col);
                            if (is_null) {
                                ImGui::TextDisabled("NULL");
                            } else {
                                ImGui::TextUnformatted(cell.c_str());
                            }
                        }
                    }
                }
                ImGui::EndTable();
            }
        }
    }
    ImGui::End();
}

void render_add_row_dialog(AppState& state) {
    if (state.add_row.is_open && !ImGui::IsPopupOpen("Add Row")) {
        ImGui::OpenPopup("Add Row");
    }

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(620, 480), ImGuiCond_Appearing);

    if (!ImGui::BeginPopupModal("Add Row", &state.add_row.is_open,
        ImGuiWindowFlags_NoSavedSettings)) return;

    ImGui::Text("%s.%s", state.current_db.c_str(), state.current_table.c_str());
    ImGui::Separator();

    const ImGuiTableFlags flags =
        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
            ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_Reorderable;

    if (ImGui::BeginTable("##add_row_grid", 4, flags, ImVec2(0, -ImGui::GetFrameHeightWithSpacing() * 2))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Column", ImGuiTableColumnFlags_WidthStretch, 2.0f);
        ImGui::TableSetupColumn("Type",   ImGuiTableColumnFlags_WidthStretch, 1.2f);
        ImGui::TableSetupColumn("Value",  ImGuiTableColumnFlags_WidthStretch, 3.0f);
        ImGui::TableSetupColumn("Mode",   ImGuiTableColumnFlags_WidthFixed, 110);
        ImGui::TableHeadersRow();

        for (size_t i = 0; i < state.add_row.columns.size(); ++i) {
            auto& col = state.add_row.columns[i];
            ImGui::PushID(static_cast<int>(i));
            ImGui::TableNextRow();

            ImGui::TableSetColumnIndex(0);
            ImGui::TextUnformatted(col.meta.name.c_str());
            if (col.meta.is_auto_increment) {
                ImGui::SameLine(); ImGui::TextDisabled("(auto)");
            }
            if (!col.meta.is_nullable) {
                ImGui::SameLine(); ImGui::TextDisabled("*");
            }

            ImGui::TableSetColumnIndex(1);
            ImGui::TextDisabled("%s", col.meta.type.c_str());

            ImGui::TableSetColumnIndex(2);

            if (col.is_null) {
                ImGui::BeginDisabled();
                ImGui::SetNextItemWidth(-1.0f);
                ImGui::InputTextWithHint("##v", "(NULL)", &col.value, ImGuiInputTextFlags_ReadOnly);
                ImGui::EndDisabled();
            } else if (col.use_default) {
                const char* hint = col.meta.is_auto_increment
                    ? "(auto)"
                    : (col.meta.has_default ?
                        (col.meta.default_value.empty() ? "(default)" : "default: ")
                        : "");
                std::string hint_buf;
                if (col.meta.has_default && !col.meta.default_value.empty()) {
                    hint_buf = "default: " + col.meta.default_value;
                    hint = hint_buf.c_str();
                }
                ImGui::SetNextItemWidth(-1.0f);
                ImGui::InputTextWithHint("##v", hint, &col.value);
                if (ImGui::IsItemActivated()) {
                    col.use_default = false;
                }
            } else {
                ImGui::SetNextItemWidth(-1.0f);
                ImGui::InputText("##v", &col.value);
            }

            ImGui::TableSetColumnIndex(3);
            bool is_default = col.use_default;
            bool is_null = col.is_null;

            ImGui::BeginDisabled(!(col.meta.has_default || col.meta.is_auto_increment));
            if (ImGui::Checkbox("Def", &is_default)) {
                col.use_default = is_default;
                if (is_default) {
                    col.is_null = false;
                    col.value.clear();
                }
            }
            ImGui::EndDisabled();

            ImGui::SameLine();
            ImGui::BeginDisabled(!col.meta.is_nullable);
            if (ImGui::Checkbox("NULL", &is_null)) {
                col.is_null = is_null;
                if (is_null) {
                    col.use_default = false;
                    col.value.clear();
                }
            }
            ImGui::EndDisabled();

            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    ImGui::Separator();

    if (ImGui::Button("Cancel", ImVec2(120, 0))) {
        state.add_row.is_open = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Insert", ImVec2(120, 0))) {
        if (insert_row(state)) {
            state.add_row.is_open = false;
            ImGui::CloseCurrentPopup();
            load_table_preview(state);
        }
    }

    ImGui::EndPopup();
}

void render_delete_row_dialog(AppState& state) {
    if (state.delete_row.is_open && !ImGui::IsPopupOpen("Delete Row")) {
        ImGui::OpenPopup("Delete Row");
    }

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(440, 0), ImGuiCond_Appearing);

    if (!ImGui::BeginPopupModal("Delete Row", &state.delete_row.is_open, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        return;
    }

    ImGui::Text("Delete row from %s.%s", state.current_db.c_str(), state.current_table.c_str());
    ImGui::Spacing();

    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.85f, 0.85f, 0.9f, 1.0f));
    ImGui::TextWrapped("%s", state.delete_row.label.c_str());
    ImGui::PopStyleColor();

    ImGui::Spacing();
    ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.3f, 1.0f), "This action cannot be undone.");
    ImGui::Separator();

    if (ImGui::Button("Cancel", ImVec2(120, 0))) {
        state.delete_row.is_open = false;
        state.delete_row.where.clear();
        state.delete_row.label.clear();
        ImGui::CloseCurrentPopup();
    }

    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.62f, 0.20f, 0.20f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.74f, 0.25f, 0.25f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(0.84f, 0.30f, 0.30f, 1.0f));
    if (ImGui::Button("Delete", ImVec2(120, 0))) {
        execute_delete_row(state);
        ImGui::CloseCurrentPopup();
    }
    ImGui::PopStyleColor(3);

    ImGui::EndPopup();
}
