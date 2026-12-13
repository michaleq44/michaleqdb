#ifndef MYSQLEDITOR_KEYRING_H
#define MYSQLEDITOR_KEYRING_H

#include <string>
#include <string_view>

namespace keyring {
    std::string lookup_password(std::string_view profile_name);
    bool store_password(std::string_view profile_name, std::string_view password);
    bool delete_password(std::string_view profile_name);
}

#endif