// Glaze Library
// For the license information refer to glaze.hpp

#include "glaze/net/http_router.hpp"

#include <cassert>
#include <memory>
#include <regex>
#include <vector>

#include "glaze/rpc/registry.hpp"
#include "ut/ut.hpp"

using namespace ut;

suite http_router_constraints_tests = [] {
   "numeric_id_validation"_test = [] {
      glz::http_router router;
      std::unordered_map<std::string, glz::param_constraint> constraints;
      constraints["id"] = glz::param_constraint{.description = "numeric ID", .validation = [](std::string_view value) {
                                                   if (value.empty()) return false;
                                                   for (char c : value) {
                                                      if (!std::isdigit(c)) return false;
                                                   }
                                                   return true;
                                                }};

      bool handler_called = false;
      router.get("/users/:id",
                 [&](const glz::request& req, glz::response& res) {
                    handler_called = true;
                    auto it = req.params.find("id");
                    if (it != req.params.end()) {
                       res.body("User ID: " + it->second);
                    }
                    else {
                       res.body("Error: ID not found");
                       res.status(400);
                    }
                 },
                 {.constraints = constraints});

      // Test with valid ID
      auto [handler_valid, params_valid] = router.match(glz::http_method::GET, "/users/123");
      expect(handler_valid != nullptr) << "Handler should match for valid numeric ID\n";
      expect(params_valid.find("id") != params_valid.end()) << "ID parameter should be present\n";
      expect(params_valid.at("id") == "123") << "ID parameter should be '123'\n";
      handler_called = false;
      glz::request req_valid{.method = glz::http_method::GET, .target = "/users/123", .params = params_valid};
      glz::response res_valid;
      handler_valid(req_valid, res_valid);
      expect(handler_called) << "Handler should be called for valid ID\n";
      expect(res_valid.response_body == "User ID: 123") << "Response body should contain user ID\n";

      // Test with invalid ID
      auto [handler_invalid, params_invalid] = router.match(glz::http_method::GET, "/users/abc");
      expect(handler_invalid == nullptr) << "Handler should not match for non-numeric ID\n";
   };

   "email_validation_with_regex"_test = [] {
      glz::http_router router;
      std::unordered_map<std::string, glz::param_constraint> constraints;
      constraints["email"] =
         glz::param_constraint{.description = "valid email address", .validation = [](std::string_view value) {
                                  std::regex email_regex(R"(^[a-zA-Z0-9._%+-]+@[a-zA-Z0-9.-]+\.[a-zA-Z]{2,}$)");
                                  return std::regex_match(std::string(value), email_regex);
                               }};

      bool handler_called = false;
      router.get("/contacts/:email",
                 [&](const glz::request& req, glz::response& res) {
                    handler_called = true;
                    auto it = req.params.find("email");
                    if (it != req.params.end()) {
                       res.body("Contact Email: " + it->second);
                    }
                    else {
                       res.body("Error: Email not found");
                       res.status(400);
                    }
                 },
                 {.constraints = constraints});

      // Test with valid email
      auto [handler_valid, params_valid] = router.match(glz::http_method::GET, "/contacts/test@example.com");
      expect(handler_valid != nullptr) << "Handler should match for valid email\n";
      expect(params_valid.find("email") != params_valid.end()) << "Email parameter should be present\n";
      expect(params_valid.at("email") == "test@example.com") << "Email parameter should be 'test@example.com'\n";
      handler_called = false;
      glz::request req_valid{
         .method = glz::http_method::GET, .target = "/contacts/test@example.com", .params = params_valid};
      glz::response res_valid;
      handler_valid(req_valid, res_valid);
      expect(handler_called) << "Handler should be called for valid email\n";
      expect(res_valid.response_body == "Contact Email: test@example.com") << "Response body should contain email\n";

      // Test with invalid email
      auto [handler_invalid, params_invalid] = router.match(glz::http_method::GET, "/contacts/invalid-email");
      expect(handler_invalid == nullptr) << "Handler should not match for invalid email\n";
   };

   "four_digit_code_validation"_test = [] {
      glz::http_router router;
      std::unordered_map<std::string, glz::param_constraint> constraints;
      constraints["code"] =
         glz::param_constraint{.description = "4-digit code", .validation = [](std::string_view value) {
                                  if (value.size() != 4) return false;
                                  for (char c : value) {
                                     if (!std::isdigit(c)) return false;
                                  }
                                  return true;
                               }};

      bool handler_called = false;
      router.get("/verify/:code",
                 [&](const glz::request& req, glz::response& res) {
                    handler_called = true;
                    auto it = req.params.find("code");
                    if (it != req.params.end()) {
                       res.body("Verification Code: " + it->second);
                    }
                    else {
                       res.body("Error: Code not found");
                       res.status(400);
                    }
                 },
                 {.constraints = constraints});

      // Test with valid code
      auto [handler_valid, params_valid] = router.match(glz::http_method::GET, "/verify/1234");
      expect(handler_valid != nullptr) << "Handler should match for valid 4-digit code\n";
      expect(params_valid.find("code") != params_valid.end()) << "Code parameter should be present\n";
      expect(params_valid.at("code") == "1234") << "Code parameter should be '1234'\n";
      handler_called = false;
      glz::request req_valid{.method = glz::http_method::GET, .target = "/verify/1234", .params = params_valid};
      glz::response res_valid;
      handler_valid(req_valid, res_valid);
      expect(handler_called) << "Handler should be called for valid code\n";
      expect(res_valid.response_body == "Verification Code: 1234")
         << "Response body should contain verification code\n";

      // Test with invalid code (wrong length)
      auto [handler_invalid1, params_invalid1] = router.match(glz::http_method::GET, "/verify/123");
      expect(handler_invalid1 == nullptr) << "Handler should not match for code of wrong length\n";

      // Test with invalid code (non-numeric)
      auto [handler_invalid2, params_invalid2] = router.match(glz::http_method::GET, "/verify/abcd");
      expect(handler_invalid2 == nullptr) << "Handler should not match for non-numeric code\n";
   };
};

suite http_router_functionality_tests = [] {
   "basic_route_matching"_test = [] {
      glz::http_router router;
      bool get_handler_called = false;
      router.get("/hello", [&](const glz::request&, glz::response& res) {
         get_handler_called = true;
         res.body("Hello, World!");
      });

      // Test GET route
      auto [handler_get, params_get] = router.match(glz::http_method::GET, "/hello");
      expect(handler_get != nullptr) << "GET handler should match for /hello\n";
      get_handler_called = false;
      glz::request req_get{.method = glz::http_method::GET, .target = "/hello", .params = params_get};
      glz::response res_get;
      handler_get(req_get, res_get);
      expect(get_handler_called) << "GET handler should be called\n";
      expect(res_get.response_body == "Hello, World!") << "GET response body should be 'Hello, World!'\n";

      // Test unmatched route
      auto [handler_unmatched, params_unmatched] = router.match(glz::http_method::GET, "/not-found");
      expect(handler_unmatched == nullptr) << "Handler should not match for unmatched route\n";
   };

   "different_http_methods"_test = [] {
      glz::http_router router;
      bool get_handler_called = false;
      bool post_handler_called = false;
      bool put_handler_called = false;
      bool delete_handler_called = false;

      router.get("/resource", [&](const glz::request&, glz::response& res) {
         get_handler_called = true;
         res.body("GET Resource");
      });
      router.post("/resource", [&](const glz::request&, glz::response& res) {
         post_handler_called = true;
         res.body("POST Resource");
      });
      router.put("/resource", [&](const glz::request&, glz::response& res) {
         put_handler_called = true;
         res.body("PUT Resource");
      });
      router.del("/resource", [&](const glz::request&, glz::response& res) {
         delete_handler_called = true;
         res.body("DELETE Resource");
      });

      // Test GET
      auto [handler_get, params_get] = router.match(glz::http_method::GET, "/resource");
      expect(handler_get != nullptr) << "GET handler should match\n";
      get_handler_called = false;
      glz::request req_get{.method = glz::http_method::GET, .target = "/resource", .params = params_get};
      glz::response res_get;
      handler_get(req_get, res_get);
      expect(get_handler_called) << "GET handler should be called\n";
      expect(res_get.response_body == "GET Resource") << "GET response body should be correct\n";

      // Test POST
      auto [handler_post, params_post] = router.match(glz::http_method::POST, "/resource");
      expect(handler_post != nullptr) << "POST handler should match\n";
      post_handler_called = false;
      glz::request req_post{.method = glz::http_method::POST, .target = "/resource", .params = params_post};
      glz::response res_post;
      handler_post(req_post, res_post);
      expect(post_handler_called) << "POST handler should be called\n";
      expect(res_post.response_body == "POST Resource") << "POST response body should be correct\n";

      // Test PUT
      auto [handler_put, params_put] = router.match(glz::http_method::PUT, "/resource");
      expect(handler_put != nullptr) << "PUT handler should match\n";
      put_handler_called = false;
      glz::request req_put{.method = glz::http_method::PUT, .target = "/resource", .params = params_put};
      glz::response res_put;
      handler_put(req_put, res_put);
      expect(put_handler_called) << "PUT handler should be called\n";
      expect(res_put.response_body == "PUT Resource") << "PUT response body should be correct\n";

      // Test DELETE
      auto [handler_delete, params_delete] = router.match(glz::http_method::DELETE, "/resource");
      expect(handler_delete != nullptr) << "DELETE handler should match\n";
      delete_handler_called = false;
      glz::request req_delete{.method = glz::http_method::DELETE, .target = "/resource", .params = params_delete};
      glz::response res_delete;
      handler_delete(req_delete, res_delete);
      expect(delete_handler_called) << "DELETE handler should be called\n";
      expect(res_delete.response_body == "DELETE Resource") << "DELETE response body should be correct\n";

      // Test unmatched method
      auto [handler_patch, params_patch] = router.match(glz::http_method::PATCH, "/resource");
      expect(handler_patch == nullptr) << "PATCH handler should not match as it was not defined\n";
   };

   "wildcard_route_matching"_test = [] {
      glz::http_router router;
      bool wildcard_handler_called = false;
      router.get("/files/*path", [&](const glz::request& req, glz::response& res) {
         wildcard_handler_called = true;
         auto it = req.params.find("path");
         if (it != req.params.end()) {
            res.body("File Path: " + it->second);
         }
         else {
            res.body("Error: Path not found");
            res.status(400);
         }
      });

      // Test with wildcard path
      auto [handler_wildcard, params_wildcard] = router.match(glz::http_method::GET, "/files/documents/report.pdf");
      expect(handler_wildcard != nullptr) << "Wildcard handler should match for /files/documents/report.pdf\n";
      expect(params_wildcard.find("path") != params_wildcard.end()) << "Path parameter should be present\n";
      expect(params_wildcard.at("path") == "documents/report.pdf") << "Path parameter should capture remaining path\n";
      wildcard_handler_called = false;
      glz::request req_wildcard{
         .method = glz::http_method::GET, .target = "/files/documents/report.pdf", .params = params_wildcard};
      glz::response res_wildcard;
      handler_wildcard(req_wildcard, res_wildcard);
      expect(wildcard_handler_called) << "Wildcard handler should be called\n";
      expect(res_wildcard.response_body == "File Path: documents/report.pdf")
         << "Response body should contain captured path\n";

      // Test with minimal wildcard path
      auto [handler_minimal, params_minimal] = router.match(glz::http_method::GET, "/files/doc");
      expect(handler_minimal != nullptr) << "Wildcard handler should match for /files/doc\n";
      expect(params_minimal.find("path") != params_minimal.end())
         << "Path parameter should be present for minimal path\n";
      expect(params_minimal.at("path") == "doc") << "Path parameter should capture minimal path\n";
   };

   "route_precedence"_test = [] {
      glz::http_router router;
      bool specific_handler_called = false;
      bool general_handler_called = false;

      // More specific route
      router.get("/users/admin", [&](const glz::request&, glz::response& res) {
         specific_handler_called = true;
         res.body("Admin User");
      });

      // General route with parameter
      router.get("/users/:id", [&](const glz::request& req, glz::response& res) {
         general_handler_called = true;
         auto it = req.params.find("id");
         if (it != req.params.end()) {
            res.body("User ID: " + it->second);
         }
      });

      // Test specific route
      auto [handler_specific, params_specific] = router.match(glz::http_method::GET, "/users/admin");
      expect(handler_specific != nullptr) << "Specific handler should match for /users/admin\n";
      specific_handler_called = false;
      glz::request req_specific{.method = glz::http_method::GET, .target = "/users/admin", .params = params_specific};
      glz::response res_specific;
      handler_specific(req_specific, res_specific);
      expect(specific_handler_called) << "Specific handler should be called\n";
      expect(res_specific.response_body == "Admin User") << "Specific route response should be correct\n";
      expect(general_handler_called == false) << "General handler should not be called for specific route\n";

      // Test general route
      auto [handler_general, params_general] = router.match(glz::http_method::GET, "/users/123");
      expect(handler_general != nullptr) << "General handler should match for /users/123\n";
      general_handler_called = false;
      glz::request req_general{.method = glz::http_method::GET, .target = "/users/123", .params = params_general};
      glz::response res_general;
      handler_general(req_general, res_general);
      expect(general_handler_called) << "General handler should be called\n";
      expect(res_general.response_body == "User ID: 123") << "General route response should be correct\n";
   };
};

// Custom handler types for testing
using fn_ptr_handler = void (*)(const glz::request&, glz::response&);
using custom_std_function = std::function<void(const glz::request&, glz::response&)>;

suite allowed_methods_tests = [] {
   using enum glz::http_method;

   "lists_normal_and_streaming_methods"_test = [] {
      glz::http_router router;
      router.put("/items/:id", [](const glz::request&, glz::response&) {});
      router.get("/items/:id", [](const glz::request&, glz::response&) {});
      router.stream_post("/items/:id", [](glz::request&, glz::streaming_response&) {});

      const auto found = router.allowed_methods("/items/7?full=1");
      expect(found.methods == glz::http_method_set{GET, POST, PUT});
      expect(found.methods.to_string() == "GET, POST, PUT");
      expect(found.params.at("id") == "7");
   };

   "empty_for_unknown_path_or_failed_constraint"_test = [] {
      glz::http_router router;
      glz::route_spec spec;
      spec.constraints["id"] = {
         .validation = [](std::string_view v) { return !v.empty() && v[0] >= '0' && v[0] <= '9'; }};
      router.get("/items/:id", [](const glz::request&, glz::response&) {}, spec);

      expect(router.allowed_methods("/nothing").methods.empty());
      expect(router.allowed_methods("/items/abc").methods.empty());
      expect(router.allowed_methods("/items/1").methods == glz::http_method_set{GET});
   };

   // Constraints are per method, so one path can match some of its methods' routes only.
   "respects_per_method_constraints"_test = [] {
      glz::http_router router;
      glz::route_spec numeric;
      numeric.constraints["id"] = {
         .validation = [](std::string_view v) { return !v.empty() && v[0] >= '0' && v[0] <= '9'; }};
      router.get("/items/:id", [](const glz::request&, glz::response&) {});
      router.del("/items/:id", [](const glz::request&, glz::response&) {}, numeric);

      expect(router.allowed_methods("/items/abc").methods == glz::http_method_set{GET});
      expect(router.allowed_methods("/items/12").methods == glz::http_method_set{GET, DELETE});
   };

   // Each method takes the first branch that answers it, so the set unites direct,
   // static, parameter, and wildcard routes that all match the path.
   "unites_every_matching_branch"_test = [] {
      glz::http_router router;
      router.get("/files/readme", [](const glz::request&, glz::response&) {});
      router.put("/files/:name", [](const glz::request&, glz::response&) {});
      router.post("/files/*rest", [](const glz::request&, glz::response&) {});
      router.patch("/files/readme/extra", [](const glz::request&, glz::response&) {});

      const auto found = router.allowed_methods("/files/readme");
      expect(found.methods == glz::http_method_set{GET, POST, PUT});
      expect(found.params.empty()) << "the direct route is found first and captures nothing";

      expect(router.allowed_methods("/files/other").methods == glz::http_method_set{POST, PUT});
      expect(router.allowed_methods("/files/a/b").methods == glz::http_method_set{POST});
      expect(router.allowed_methods("/files/a/b").params.at("rest") == "a/b");
   };

   // A path served only by an explicit OPTIONS route still has routes.
   "includes_options_routes"_test = [] {
      glz::http_router router;
      router.route(OPTIONS, "/probe", [](const glz::request&, glz::response&) {});

      expect(router.allowed_methods("/probe").methods == glz::http_method_set{OPTIONS});
   };

   // Traversal captures are refused here exactly as match() refuses them.
   "refuses_unsafe_captures"_test = [] {
      glz::http_router router;
      router.get("/files/*path", [](const glz::request&, glz::response&) {});
      expect(router.allowed_methods("/files/a/%2e%2e/b").methods.empty());
      expect(router.allowed_methods("/files/a/b").methods == glz::http_method_set{GET});
   };
};

suite templated_router_tests = [] {
   "is_async_enabled_default_router"_test = [] {
      // Default http_router should have async enabled
      static_assert(glz::http_router::is_async_enabled, "Default http_router should have async enabled");
      static_assert(glz::basic_http_router<>::is_async_enabled, "basic_http_router<> should have async enabled");
      expect(glz::http_router::is_async_enabled) << "Runtime check: default router has async\n";
   };

   "is_async_enabled_equivalent_std_function"_test = [] {
      // Equivalent std::function type should also have async enabled
      static_assert(glz::basic_http_router<custom_std_function>::is_async_enabled,
                    "Equivalent std::function should have async enabled");
      expect(glz::basic_http_router<custom_std_function>::is_async_enabled)
         << "Runtime check: custom std::function has async\n";
   };

   "is_async_disabled_function_pointer"_test = [] {
      // Function pointers cannot hold capturing lambdas, so async should be disabled
      static_assert(!glz::basic_http_router<fn_ptr_handler>::is_async_enabled,
                    "Function pointer handler should NOT have async enabled");
      expect(!glz::basic_http_router<fn_ptr_handler>::is_async_enabled)
         << "Runtime check: function pointer has no async\n";
   };

   "custom_handler_basic_routing"_test = [] {
      glz::basic_http_router<fn_ptr_handler> router;

      router.get("/hello", [](const glz::request&, glz::response& res) { res.body("Hello from fn ptr"); });

      auto [handler, params] = router.match(glz::http_method::GET, "/hello");
      expect(handler != nullptr) << "Handler should match for /hello\n";

      glz::request req{.method = glz::http_method::GET, .target = "/hello"};
      glz::response res;
      handler(req, res);
      expect(res.response_body == "Hello from fn ptr") << "Response body should match\n";
   };

   "custom_handler_with_parameters"_test = [] {
      glz::basic_http_router<fn_ptr_handler> router;

      router.get("/users/:id", [](const glz::request& req, glz::response& res) {
         auto it = req.params.find("id");
         if (it != req.params.end()) {
            res.body("User: " + it->second);
         }
      });

      auto [handler, params] = router.match(glz::http_method::GET, "/users/42");
      expect(handler != nullptr) << "Handler should match for /users/42\n";
      expect(params.at("id") == "42") << "ID parameter should be extracted\n";

      glz::request req{.method = glz::http_method::GET, .target = "/users/42", .params = params};
      glz::response res;
      handler(req, res);
      expect(res.response_body == "User: 42") << "Response body should contain user ID\n";
   };
};

// Query string handling tests - verifies router strips query strings before matching
suite query_string_routing_tests = [] {
   "static_route_with_query"_test = [] {
      glz::http_router router;
      router.get("/api/test", [](const glz::request&, glz::response& res) { res.body("ok"); });

      auto [handler, params] = router.match(glz::http_method::GET, "/api/test?limit=10");
      expect(handler != nullptr);
   };

   "param_route_with_query"_test = [] {
      glz::http_router router;
      router.get("/users/:id", [](const glz::request&, glz::response&) {});

      auto [handler, params] = router.match(glz::http_method::GET, "/users/123?include=profile");
      expect(handler != nullptr);
      expect(params["id"] == "123");
   };

   "wildcard_route_with_query"_test = [] {
      glz::http_router router;
      router.get("/files/*path", [](const glz::request&, glz::response&) {});

      auto [handler, params] = router.match(glz::http_method::GET, "/files/docs/readme.md?download=true");
      expect(handler != nullptr);
      expect(params["path"] == "docs/readme.md");
   };
};

// Path parameter URL decoding tests
suite path_param_decoding_tests = [] {
   "param_url_decoded"_test = [] {
      glz::http_router router;
      router.get("/users/:name", [](const glz::request&, glz::response&) {});

      auto [handler, params] = router.match(glz::http_method::GET, "/users/John%20Doe");
      expect(handler != nullptr);
      expect(params["name"] == "John Doe");
   };

   "wildcard_url_decoded"_test = [] {
      glz::http_router router;
      router.get("/files/*path", [](const glz::request&, glz::response&) {});

      auto [handler, params] = router.match(glz::http_method::GET, "/files/my%20docs/file%20name.txt");
      expect(handler != nullptr);
      expect(params["path"] == "my docs/file name.txt");
   };

   // RFC 3986: a '+' in a path is a literal plus, unlike in a query string.
   "param_preserves_literal_plus"_test = [] {
      glz::http_router router;
      router.get("/users/:name", [](const glz::request&, glz::response&) {});

      auto [handler, params] = router.match(glz::http_method::GET, "/users/a+b%2Bc%20d?q=x+y");
      expect(handler != nullptr);
      expect(params["name"] == "a+b+c d");
   };

   "wildcard_preserves_literal_plus"_test = [] {
      glz::http_router router;
      router.get("/files/*path", [](const glz::request&, glz::response&) {});

      auto [handler, params] = router.match(glz::http_method::GET, "/files/a+b/report+1.txt");
      expect(handler != nullptr);
      expect(params["path"] == "a+b/report+1.txt");
   };
};

// Route captures must not resolve to a ".." traversal component or start at a
// root. The target is split on literal '/' before percent-decoding, so a
// "%2e%2e%2f" reaches the capture as "../", and a leading "%2f" as "/", only
// here; leaving either in place lets a handler that resolves the capture as a
// path escape its base directory.
suite path_traversal_tests = [] {
   "wildcard_rejects_encoded_traversal"_test = [] {
      glz::http_router router;
      router.get("/files/*path", [](const glz::request&, glz::response&) {});

      auto [handler, params] = router.match(glz::http_method::GET, "/files/..%2f..%2f..%2fetc%2fpasswd");
      expect(handler == nullptr);
   };

   "wildcard_rejects_plain_traversal"_test = [] {
      glz::http_router router;
      router.get("/files/*path", [](const glz::request&, glz::response&) {});

      auto [handler, params] = router.match(glz::http_method::GET, "/files/../../etc/passwd");
      expect(handler == nullptr);
   };

   "param_rejects_encoded_traversal"_test = [] {
      glz::http_router router;
      router.get("/download/:file", [](const glz::request&, glz::response&) {});

      auto [handler, params] = router.match(glz::http_method::GET, "/download/..%2f..%2fsecret");
      expect(handler == nullptr);
   };

   "wildcard_allows_dotdot_within_segment"_test = [] {
      glz::http_router router;
      router.get("/files/*path", [](const glz::request&, glz::response&) {});

      // ".." only escapes when it is a whole segment; "a..b" is an ordinary name.
      auto [handler, params] = router.match(glz::http_method::GET, "/files/a..b/report.pdf");
      expect(handler != nullptr);
      expect(params["path"] == "a..b/report.pdf");
   };

   "wildcard_rejects_encoded_backslash_traversal"_test = [] {
      glz::http_router router;
      router.get("/files/*path", [](const glz::request&, glz::response&) {});

      // '\' is a path separator on Windows, so "..%5c" decodes to a "..\"
      // traversal segment that must be refused alongside "../".
      auto [handler, params] = router.match(glz::http_method::GET, "/files/..%5c..%5cwindows%5cwin.ini");
      expect(handler == nullptr);
   };

   "param_rejects_encoded_backslash_traversal"_test = [] {
      glz::http_router router;
      router.get("/download/:file", [](const glz::request&, glz::response&) {});

      auto [handler, params] = router.match(glz::http_method::GET, "/download/..%5c..%5csecret");
      expect(handler == nullptr);
   };

   "wildcard_allows_backslash_within_segment"_test = [] {
      glz::http_router router;
      router.get("/files/*path", [](const glz::request&, glz::response&) {});

      // A backslash that does not delimit a lone ".." is left intact; only the
      // ".." segment triggers a refusal.
      auto [handler, params] = router.match(glz::http_method::GET, "/files/a..b%5creport.pdf");
      expect(handler != nullptr);
      expect(params["path"] == "a..b\\report.pdf");
   };

   "wildcard_rejects_encoded_rooted_path"_test = [] {
      glz::http_router router;
      router.get("/files/*path", [](const glz::request&, glz::response&) {});

      // A leading "%2f" decodes to "/etc/passwd", which replaces the base
      // directory it is joined onto instead of extending it.
      auto [handler, params] = router.match(glz::http_method::GET, "/files/%2Fetc/passwd");
      expect(handler == nullptr);
   };

   "param_rejects_encoded_rooted_path"_test = [] {
      glz::http_router router;
      router.get("/download/:file", [](const glz::request&, glz::response&) {});

      auto [handler, params] = router.match(glz::http_method::GET, "/download/%2fetc%2fpasswd");
      expect(handler == nullptr);
   };

   "wildcard_rejects_encoded_backslash_rooted_path"_test = [] {
      glz::http_router router;
      router.get("/files/*path", [](const glz::request&, glz::response&) {});

      // A leading '\' roots the path on Windows the same way.
      auto [handler, params] = router.match(glz::http_method::GET, "/files/%5Cwindows%5Cwin.ini");
      expect(handler == nullptr);
   };

   "param_rejects_encoded_backslash_rooted_path"_test = [] {
      glz::http_router router;
      router.get("/download/:file", [](const glz::request&, glz::response&) {});

      auto [handler, params] = router.match(glz::http_method::GET, "/download/%5csecret");
      expect(handler == nullptr);
   };

   "wildcard_rejects_encoded_windows_drive_path"_test = [] {
      glz::http_router router;
      router.get("/files/*path", [](const glz::request&, glz::response&) {});

      auto [handler, params] = router.match(glz::http_method::GET, "/files/C%3A%5CWindows%5Cwin.ini");
      expect(handler == nullptr);
   };

   "param_rejects_encoded_windows_drive_relative_path"_test = [] {
      glz::http_router router;
      router.get("/download/:file", [](const glz::request&, glz::response&) {});

      auto [handler, params] = router.match(glz::http_method::GET, "/download/D%3Asecret.txt");
      expect(handler == nullptr);
   };

   "wildcard_allows_encoded_slash_after_first_segment"_test = [] {
      glz::http_router router;
      router.get("/files/*path", [](const glz::request&, glz::response&) {});

      // Only the start of the capture can root it; a "%2f" past the first
      // segment stays under the base directory.
      auto [handler, params] = router.match(glz::http_method::GET, "/files/docs/%2Freport.pdf");
      expect(handler != nullptr);
      expect(params["path"] == "docs//report.pdf");
   };

   "param_allows_encoded_slash_within_value"_test = [] {
      glz::http_router router;
      router.get("/download/:file", [](const glz::request&, glz::response&) {});

      auto [handler, params] = router.match(glz::http_method::GET, "/download/a%2Fb");
      expect(handler != nullptr);
      expect(params["file"] == "a/b");
   };

   "param_allows_colon_outside_drive_prefix"_test = [] {
      glz::http_router router;
      router.get("/keys/:key", [](const glz::request&, glz::response&) {});

      // Only a single letter followed by ':' at the start is a drive prefix.
      auto [handler, params] = router.match(glz::http_method::GET, "/keys/ab:c");
      expect(handler != nullptr);
      expect(params["key"] == "ab:c");

      auto [handler2, params2] = router.match(glz::http_method::GET, "/keys/1:2");
      expect(handler2 != nullptr);
      expect(params2["key"] == "1:2");
   };

   "wildcard_allows_drive_like_segment_after_first"_test = [] {
      glz::http_router router;
      router.get("/files/*path", [](const glz::request&, glz::response&) {});

      auto [handler, params] = router.match(glz::http_method::GET, "/files/notes/C:x");
      expect(handler != nullptr);
      expect(params["path"] == "notes/C:x");
   };

   // A "%00" decodes to a NUL byte. A capture opened as a path reaches the
   // filesystem as a C string that ends at the NUL, so "report.txt%00.pdf"
   // opens "report.txt" after an extension check on the std::string saw ".pdf".
   "param_rejects_encoded_nul"_test = [] {
      glz::http_router router;
      router.get("/download/:file", [](const glz::request&, glz::response&) {});

      auto [handler, params] = router.match(glz::http_method::GET, "/download/report.txt%00.pdf");
      expect(handler == nullptr);
   };

   "wildcard_rejects_encoded_nul"_test = [] {
      glz::http_router router;
      router.get("/files/*path", [](const glz::request&, glz::response&) {});

      auto [handler, params] = router.match(glz::http_method::GET, "/files/docs/report.txt%00.pdf");
      expect(handler == nullptr);

      auto [handler2, params2] = router.match(glz::http_method::GET, "/files/%00");
      expect(handler2 == nullptr);
   };

   "param_allows_other_encoded_bytes"_test = [] {
      glz::http_router router;
      router.get("/download/:file", [](const glz::request&, glz::response&) {});

      auto [handler, params] = router.match(glz::http_method::GET, "/download/my%20report%2B1.pdf");
      expect(handler != nullptr);
      expect(params["file"] == "my report+1.pdf");
   };
};

// Service composition test types (GitHub issue #2401)

struct Task
{
   int id{};
   std::string title{};
};

class TaskService
{
   std::vector<Task> tasks_;

  public:
   std::vector<Task> getAllTasks() { return tasks_; }
};

template <>
struct glz::meta<TaskService>
{
   using T = TaskService;
   static constexpr auto value = object(&T::getAllTasks);
};

struct Post
{
   int id{};
   std::string title{};
};

class PostService
{
   std::vector<Post> posts_;

  public:
   std::vector<Post> getAllPosts() { return posts_; }
};

template <>
struct glz::meta<PostService>
{
   using T = PostService;
   static constexpr auto value = object(&T::getAllPosts);
};

struct Config
{
   int id{};
   std::string title{};
};

class ConfigService
{
   std::vector<Config> configs_;

  public:
   std::vector<Config> getAllConfigs() { return configs_; }
};

template <>
struct glz::meta<ConfigService>
{
   using T = ConfigService;
   static constexpr auto value = object(&T::getAllConfigs);
};

suite trailing_dot_or_space_capture_tests = [] {
   "wildcard_rejects_parent_with_trailing_space"_test = [] {
      glz::http_router router;
      router.get("/files/*path", [](const glz::request&, glz::response& res) { res.body("ok"); });
      auto [handler, params] = router.match(glz::http_method::GET, "/files/..%20");
      expect(handler == nullptr);
   };

   "wildcard_rejects_parent_with_trailing_space_and_dot"_test = [] {
      glz::http_router router;
      router.get("/files/*path", [](const glz::request&, glz::response& res) { res.body("ok"); });
      auto [handler, params] = router.match(glz::http_method::GET, "/files/..%20%2e");
      expect(handler == nullptr);
   };

   "param_rejects_file_with_trailing_dot"_test = [] {
      glz::http_router router;
      router.get("/download/:name", [](const glz::request&, glz::response& res) { res.body("ok"); });
      auto [handler, params] = router.match(glz::http_method::GET, "/download/report.txt%2e");
      expect(handler == nullptr);
   };

   "param_rejects_file_with_trailing_space"_test = [] {
      glz::http_router router;
      router.get("/download/:name", [](const glz::request&, glz::response& res) { res.body("ok"); });
      auto [handler, params] = router.match(glz::http_method::GET, "/download/report.txt%20");
      expect(handler == nullptr);
   };

   "wildcard_rejects_nested_file_with_trailing_space_and_dot"_test = [] {
      glz::http_router router;
      router.get("/files/*path", [](const glz::request&, glz::response& res) { res.body("ok"); });
      auto [handler, params] = router.match(glz::http_method::GET, "/files/docs/report.txt%20%2e");
      expect(handler == nullptr);
      auto [control_handler, control_params] = router.match(glz::http_method::GET, "/files/docs/my%20report.txt");
      expect(control_handler != nullptr);
      expect(control_params.at("path") == "docs/my report.txt");
   };

   "match_pattern_unmatched_wildcard_terminates"_test = [] {
      expect(!glz::match_pattern("aaaaaaaa", "*z"));
      expect(!glz::match_pattern("aaaaaaaa", "*a*a*a*z"));
      expect(glz::match_pattern("aaaaaaaa", "*a"));
      expect(glz::match_pattern("aaaaaaaa", "*"));
      expect(glz::match_pattern("a1", "*[0-9]"));
      expect(glz::match_pattern("aa", "*a$"));
      expect(glz::match_pattern("", "**"));
      expect(glz::match_pattern("", "*$"));
   };
};

suite route_replacement_tests = [] {
   "duplicate_direct_route_replaces_handler"_test = [] {
      glz::http_router router;

      router.get("", [](const glz::request&, glz::response& res) { res.body("first"); });
      router.get("", [](const glz::request&, glz::response& res) { res.body("second"); });

      auto [handler, params] = router.match(glz::http_method::GET, "");
      expect(handler != nullptr);

      glz::request req{.method = glz::http_method::GET, .target = ""};
      glz::response res;
      handler(req, res);
      expect(res.response_body == "second") << "Last registered handler should win";
   };

   "duplicate_route_different_methods_coexist"_test = [] {
      glz::http_router router;

      router.get("/path", [](const glz::request&, glz::response& res) { res.body("get"); });
      router.put("/path", [](const glz::request&, glz::response& res) { res.body("put"); });
      router.get("/path", [](const glz::request&, glz::response& res) { res.body("get2"); });

      auto [get_handler, get_params] = router.match(glz::http_method::GET, "/path");
      auto [put_handler, put_params] = router.match(glz::http_method::PUT, "/path");
      expect(get_handler != nullptr);
      expect(put_handler != nullptr);

      glz::request req{.method = glz::http_method::GET, .target = "/path"};
      glz::response get_res, put_res;
      get_handler(req, get_res);
      put_handler(req, put_res);
      expect(get_res.response_body == "get2") << "Replaced GET should use new handler";
      expect(put_res.response_body == "put") << "PUT should be unchanged";
   };
};

suite service_composition_tests = [] {
   "multiple_services_on_single_registry"_test = [] {
      TaskService taskService;
      PostService postService;
      ConfigService configService;

      glz::registry<glz::opts{}, glz::REST> registry;

      // Registering multiple services should not produce errors
      registry.on(taskService);
      registry.on(postService);
      registry.on(configService);

      auto check = [&](const std::string& path, bool should_exist) {
         auto [handler, params] = registry.endpoints.match(glz::http_method::GET, path);
         expect((handler != nullptr) == should_exist) << path;
      };

      // Each service's endpoints should be accessible
      check("/getAllTasks", true);
      check("/getAllPosts", true);
      check("/getAllConfigs", true);

      // Root endpoint should exist (last registered service wins)
      check("", true);
   };

   "single_service_root_endpoint_works"_test = [] {
      TaskService taskService;

      glz::registry<glz::opts{}, glz::REST> registry;
      registry.on(taskService);

      // Root should have both GET and PUT
      auto [get_handler, get_params] = registry.endpoints.match(glz::http_method::GET, "");
      auto [put_handler, put_params] = registry.endpoints.match(glz::http_method::PUT, "");
      expect(get_handler != nullptr);
      expect(put_handler != nullptr);

      // Sub-endpoint should work
      auto [tasks_handler, tasks_params] = registry.endpoints.match(glz::http_method::GET, "/getAllTasks");
      expect(tasks_handler != nullptr);
   };
};

// Schema generation uses the registry's options (GitHub issue #3080)

struct SchemaPair
{
   int first{};
   int second{};
};

struct SchemaOrder
{
   SchemaPair pair{};
   std::optional<std::string> note{};
};

struct SchemaService
{
   SchemaOrder echo(SchemaOrder order) { return order; }
};

template <>
struct glz::meta<SchemaService>
{
   using T = SchemaService;
   static constexpr auto value = object(&T::echo);
};

// A custom options type derived from glz::opts, with a field of its own
struct schema_derived_opts : glz::opts
{
   bool custom_flag = true;
};

// A standalone options type that does not derive from glz::opts
struct schema_standalone_opts
{
   uint32_t format = glz::JSON;
   bool null_terminated = true;
   bool comments = false;
   bool error_on_unknown_keys = true;
   bool skip_null_members = true;
   bool prettify = false;
   bool minified = false;
   bool error_on_missing_keys = true;
   bool partial_read = false;
   uint32_t internal{};
};

template <auto Opts>
void expect_registry_schemas_use_opts()
{
   SchemaService service;
   glz::registry<Opts, glz::REST> registry;
   registry.on(service);
   const auto& spec = registry.endpoints.normal_routes.routes.at("/echo").at(glz::http_method::POST).spec;
   const auto expected = glz::write_json_schema<SchemaOrder, Opts>().value();
   expect(expected != glz::write_json_schema<SchemaOrder>().value()); // the options change the schema
   expect(spec.request_body_schema == expected);
   expect(spec.response_schema == expected);
}

suite rest_schema_options_tests = [] {
   "rest_schemas_use_derived_registry_opts"_test = [] {
      expect_registry_schemas_use_opts<schema_derived_opts{{.error_on_missing_keys = true}}>();
   };

   "rest_schemas_use_standalone_registry_opts"_test = [] {
      expect_registry_schemas_use_opts<schema_standalone_opts{}>();
   };
};

// A write the registry rejects must leave the registered value as it was. The read assigns each
// member as it goes, so before this was staged a failing self_constraint or a parse error
// answered with an error yet kept every member read ahead of the failure.
struct guarded_account
{
   std::string username = "alice";
   std::string password = "correct horse battery";
   std::string confirm_password = "correct horse battery";
   int age = 30;
};

template <>
struct glz::meta<guarded_account>
{
   using T = guarded_account;
   static constexpr auto strong = [](const T& v) {
      return v.password.size() >= 12 && v.password == v.confirm_password;
   };
   static constexpr auto value = object(&T::username, &T::password, &T::confirm_password, &T::age);
   static constexpr auto self_constraint = glz::self_constraint<strong, "Weak or mismatched password">;
};

struct guarded_service
{
   guarded_account account{};
};

suite rest_rejected_write_tests = [] {
   "rejected_put_keeps_value"_test = [] {
      glz::registry<glz::opts{}, glz::REST> registry;
      guarded_service service{};
      registry.on(service);

      auto put = [&](std::string body) {
         auto [handler, params] = registry.endpoints.match(glz::http_method::PUT, "/account");
         expect(handler != nullptr);
         glz::request req{};
         req.method = glz::http_method::PUT;
         req.target = "/account";
         req.body = std::move(body);
         glz::response res{};
         handler(req, res);
         return res.status_code;
      };

      expect(put(R"({"password":"short","confirm_password":"other"})") == 400);
      expect(service.account.password == "correct horse battery") << service.account.password;
      expect(service.account.confirm_password == "correct horse battery") << service.account.confirm_password;

      expect(put(R"({"username":"mallory","age":"old"})") == 400);
      expect(service.account.username == "alice") << service.account.username;

      // A valid write still lands
      expect(put(R"({"username":"bob","age":40})") == 204);
      expect(service.account.username == "bob");
      expect(service.account.age == 40);
   };
};

// A member that cannot really be copied (a container of std::unique_ptr) is read in place rather than failing to
// compile.
struct move_only_store
{
   std::vector<std::unique_ptr<int>> items{};
   int count{};
};

struct move_only_service
{
   move_only_store store{};
};

suite rest_move_only_tests = [] {
   "move_only_members_register"_test = [] {
      glz::registry<glz::opts{}, glz::REST> registry;
      move_only_service service{};
      registry.on(service);

      auto [handler, params] = registry.endpoints.match(glz::http_method::PUT, "/store");
      expect(handler != nullptr);
      glz::request req{};
      req.method = glz::http_method::PUT;
      req.target = "/store";
      req.body = R"({"count":8})";
      glz::response res{};
      handler(req, res);
      expect(res.status_code == 204);
      expect(service.store.count == 8);
   };
};

int main() {}
