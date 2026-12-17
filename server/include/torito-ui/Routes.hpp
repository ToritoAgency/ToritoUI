#ifndef TORITO_UI_ROUTES_HPP
#define TORITO_UI_ROUTES_HPP

#include <torito-ui/Session.hpp>

/**
 * @brief Install session routes.
 * @param server HTTP server
 * @param session Session state
 * @param commandMutex Command lock
 * @param token Authentication token
 * @param dir Upload directory
 * @return Nothing.
 */
void configureRoutes(httplib::Server& server, Session& session, std::mutex& commandMutex, const std::string& token, const std::string& dir);

#endif
