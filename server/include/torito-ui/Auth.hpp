#ifndef TORITO_UI_AUTH_HPP
#define TORITO_UI_AUTH_HPP

#include <torito-ui/Common.hpp>

/**
 * @brief What a sign-in is checked against and what it hands out.
 */
struct Credentials {
    std::string salt; ///< Random salt of the password hash, in hexadecimal.
    std::string hash; ///< Hash of the password, in hexadecimal.
    std::string key;  ///< Key a signed-in browser sends with every request.
};

/**
 * @brief Load the stored password, asking for a new one on the terminal when there is none.
 * @param reset Whether to ask for a new password even when one is stored.
 * @return Credentials for this run; TORITO_UI_PASSWORD overrides the stored password and stores nothing.
 */
[[nodiscard]] Credentials loadCredentials(bool reset);

/**
 * @brief Install host, origin and key checks and the sign-in route.
 * @param server HTTP server
 * @param port Port the server listens on.
 * @param credentials Password hash and session key.
 * @return Nothing.
 */
void configureAuth(httplib::Server& server, int port, const Credentials& credentials);

#endif
