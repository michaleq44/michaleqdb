#include <keyring.h>
#include <libsecret/secret.h>
#include <cstdio>

namespace keyring {
    static const SecretSchema PROFILE_SCHEMA = {
        "com.michaleqdb.Profile",
        SECRET_SCHEMA_NONE,
        {
            { "profile_name", SECRET_SCHEMA_ATTRIBUTE_STRING },
            { nullptr, SECRET_SCHEMA_ATTRIBUTE_STRING }
        }
    };

    std::string lookup_password(std::string_view profile_name) {
        GError* error = nullptr;
        gchar* password = secret_password_lookup_sync(
            &PROFILE_SCHEMA,
            nullptr,
            &error,
            "profile_name", std::string(profile_name).c_str(),
            nullptr
            );

        std::string result;
        if (error != nullptr) {
            std::fprintf(stderr, "Keyring lookup failed: %s\n", error->message);
            g_error_free(error);
        } else if (password != nullptr) {
            result = password;
            secret_password_free(password);
        }
        return result;
    }

    bool store_password(std::string_view profile_name, std::string_view password) {
        GError* error = nullptr;
        gboolean ok = secret_password_store_sync(
            &PROFILE_SCHEMA,
            SECRET_COLLECTION_DEFAULT,
            ("michaleqdb: " + std::string(profile_name)).c_str(),
            std::string(password).c_str(),
            nullptr,
            &error,
            "profile_name", std::string(profile_name).c_str(),
            nullptr);

        if (error != nullptr) {
            std::fprintf(stderr, "Keyring store failed: %s\n", error->message);
            g_error_free(error);
            return false;
        }

        return ok != FALSE;
    }

    bool delete_password(std::string_view profile_name) {
        GError* error = nullptr;
        gboolean ok = secret_password_clear_sync(
            &PROFILE_SCHEMA,
            nullptr,
            &error,
            "profile_name", std::string(profile_name).c_str(),
            nullptr
            );

        if (error != nullptr) {
            std::fprintf(stderr, "Keyring delete failed: %s\n", error->message);
            g_error_free(error);
            return false;
        }
        return ok != FALSE;
    }
}