#ifndef MYSQLEDITOR_CONFIG_H
#define MYSQLEDITOR_CONFIG_H

#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>
#include <cstdlib>
#include <charconv>

namespace fs = std::filesystem;

struct ServerProfile {
    std::string name = "Localhost";
    std::string host = "127.0.0.1";
    int port = 3306;
    std::string user = "root";
};

struct LastSession {
    std::string name;
    std::string host = "127.0.0.1";
    int port = 3306;
    std::string user = "root";
};

inline fs::path get_base_dir() {
    fs::path base_dir;
    if (const char* xdg_cfg = std::getenv("XDG_CONFIG_PATH"); xdg_cfg && *xdg_cfg) {
        base_dir = xdg_cfg;
    } else if (const char* home = std::getenv("HOME"); home && *home) {
        base_dir = fs::path(home) / ".config";
    } else {
        base_dir = fs::current_path();
    }

    return base_dir;
}

inline fs::path get_profiles_path(const std::string& app_name = "michaleqdb") {
    const fs::path base_dir = get_base_dir();

    const fs::path app_dir = base_dir / app_name;
    std::error_code ec;
    fs::create_directories(app_dir, ec);
    return app_dir / "servers.conf";
}

inline fs::path get_last_session_path(const std::string& app_name = "michaleqdb") {
    const fs::path base_dir = get_base_dir();

    const fs::path app_dir = base_dir / app_name;
    std::error_code ec;
    fs::create_directories(app_dir, ec);
    return app_dir / "last_session.conf";
}

inline std::string_view trim(std::string_view sv) {
    while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r')) sv.remove_prefix(1);
    while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r')) sv.remove_suffix(1);
    return sv;
}

inline void save_last_session(const LastSession& s, const fs::path& path) {
    std::ofstream out(path);
    if (!out) return;

    std::string safe_name = s.name;
    for (char& c : safe_name) {
        if (c == '\n' || c == '\r') c = '_';
    }

    out << "profile=" << safe_name << "\n"
        << "host=" << s.host << "\n"
        << "port=" << s.port << "\n"
        << "user=" << s.user << "\n";
}

inline LastSession load_last_session(const fs::path& path) {
    LastSession s;
    std::ifstream in(path);
    if (!in) return s;

    std::string line;
    while (std::getline(in, line)) {
        std::string_view sv = trim(line);
        if (sv.empty() || sv.front() == '#' || sv.front() == ';') continue;

        size_t eq = sv.find('=');
        if (eq == std::string_view::npos) continue;

        std::string_view key   = trim(sv.substr(0, eq));
        std::string_view value = trim(sv.substr(eq + 1));

        if      (key == "profile") s.name = std::string(value);
        else if (key == "host")    s.host         = std::string(value);
        else if (key == "port")    std::from_chars(value.data(), value.data() + value.size(), s.port);
        else if (key == "user")    s.user         = std::string(value);
    }
    return s;
}

inline void save_profiles(const std::vector<ServerProfile>& profiles, const fs::path& path) {
    std::ofstream out(path);
    if (!out) return;

    for (size_t i = 0; i < profiles.size(); ++i) {
        const auto& p = profiles[i];

        std::string safe_name = p.name.empty() ? "Unnamed" : p.name;
        for (char& c : safe_name) {
            if (c == '[' || c == ']' || c == '\n' || c == '\r') c = '_';
        }

        out << "[" << safe_name << "]\n"
            << "host=" << p.host << "\n"
            << "port=" << p.port << "\n"
            << "user=" << p.user << "\n";

        if (i + 1 < profiles.size()) {
            out << "\n";
        }
    }
}

inline std::vector<ServerProfile> load_profiles(const fs::path& path) {
    std::ifstream in(path);
    if (!in) {
        return { ServerProfile() };
    }

    std::vector<ServerProfile> profiles;
    ServerProfile* current = nullptr;

    std::string raw_line;
    while (std::getline(in, raw_line)) {
        std::string_view line = trim(raw_line);

        if (line.empty() || line.front() == '#' || line.front() == ';') {
            continue;
        }

        if (line.front() == '[' && line.back() == ']' && line.size() >= 2) {
            profiles.emplace_back();
            current = &profiles.back();
            current->name = std::string(trim(line.substr(1, line.size() - 2)));
            continue;
        }

        if (current) {
            size_t eq = line.find('=');
            if (eq == std::string_view::npos) continue;

            std::string_view key = trim(line.substr(0, eq));
            std::string_view value = trim(line.substr(eq + 1));

            if (key == "host") {
                current->host = std::string(value);
            } else if (key == "port") {
                int parsed_port = 3306;
                std::from_chars(value.data(), value.data() + value.size(), parsed_port);
                current->port = parsed_port;
            } else if (key == "user") {
                current->user = std::string(value);
            }
        }
    }

    return profiles.empty() ? std::vector{ServerProfile{}} : profiles;
}

#endif