#ifndef TORITO_UI_HTTP_SERVER_HPP
#define TORITO_UI_HTTP_SERVER_HPP

#include <torito-ui/Auth.hpp>
#include <torito-ui/Routes.hpp>

/**
 * @brief Start the loopback HTTP service.
 * @param vfsRoot Host VFS root
 * @param hooksDir Hook override directory.
 * @param port Port to listen on, or zero for any free one.
 * @param resetPassword Whether to ask for a new password.
 * @return Exit status.
 */
int runServer(const std::string& vfsRoot, const std::string& hooksDir, int port, bool resetPassword);

#endif
