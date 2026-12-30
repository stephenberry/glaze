#include <ut/ut.hpp>

#ifndef GLZ_ENABLE_SSL
#define GLZ_ENABLE_SSL
#endif

#include "glaze/net/http_server.hpp"

using namespace ut;

#ifdef GLZ_HAS_UNIX_SOCKETS
suite unix_https_server_suite = [] {
   "https_server_creation"_test = [] {
      glz::unix_https_server server;
      expect(true) << "Server should be created successfully\n";
   };
};
#endif

int main() { return 0; }
