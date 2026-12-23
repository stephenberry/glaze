#include <algorithm>
#include <cctype>
#include <chrono>
#include <limits>
#include <map>
#include <optional>
#include <thread>
#include <utility>

#include "glaze/glaze.hpp"
#include "glaze/net/http_client.hpp"
#include "glaze/net/http_server.hpp"
#include "glaze/rpc/registry.hpp"
#include "ut/ut.hpp"

using namespace ut;

struct User
{
   int id{};
   std::string name{};
   std::string email{};
};

struct UserIdRequest
{
   int id{};
};

struct CreateUserRequest
{
   std::string name{};
   std::string email{};
};

struct ErrorResponse
{
   std::string error{};
   int code{};
};

// Define the UserService that will be exposed via REST
struct UserService
{
   // State
   std::unordered_map<int, User> users = {{1, {1, "Alice", "alice@example.com"}},
                                          {2, {2, "Bob", "bob@example.com"}},
                                          {3, {3, "Charlie", "charlie@example.com"}}};
   int next_id = 4;

   // Methods that will be exposed as REST endpoints

   // Get all users
   std::vector<User> getAllUsers()
   {
      std::vector<User> user_list;
      for (const auto& [id, user] : users) {
         user_list.push_back(user);
      }
      return user_list;
   }

   // Get user by ID
   User getUserById(const UserIdRequest& request)
   {
      auto it = users.find(request.id);
      if (it != users.end()) {
         return it->second;
      }
      // Return empty user if not found
      return User{};
   }

   // Create a new user
   User createUser(CreateUserRequest&& request)
   {
      User user{next_id++, request.name, request.email};
      users[user.id] = user;
      return user;
   }

   // Delete a user
   bool deleteUser(const UserIdRequest& request)
   {
      auto it = users.find(request.id);
      if (it != users.end()) {
         users.erase(it);
         return true;
      }
      return false;
   }
};

template <>
struct glz::meta<UserService>
{
   using T = UserService;
   static constexpr auto value = object(&T::getAllUsers, &T::getUserById, &T::createUser, &T::deleteUser);
};

namespace shop
{
   struct address
   {
      std::string city{};
   };

   struct item
   {
      std::uint64_t id{};
      std::string label{};
   };

   template <class T>
   struct page
   {
      std::vector<T> items{};
      std::int64_t total{};
   };

   struct order
   {
      address ship_to{};
      std::optional<address> bill_to{};
      std::vector<item> items{};
      std::map<std::string, item> by_label{};
   };

   struct category
   {
      std::string name{};
      std::vector<category> children{};
   };

   struct query
   {
      std::uint64_t id{};
   };

   struct service
   {
      order find(const query&) { return {}; }
      page<order> list() { return {}; }
      std::vector<item> items() { return {}; }
      category categories() { return {}; }
   };
}

template <>
struct glz::meta<shop::service>
{
   using T = shop::service;
   static constexpr auto value = object(&T::find, &T::list, &T::items, &T::categories);
};

using json_t = glz::generic_u64;

// The document for a router's routes, as a client reads it
json_t document(const glz::http_router& router)
{
   const auto text = glz::write_json(glz::detail::make_openapi(router.normal_routes.routes, "API", "1.0.0"));
   return glz::read_json<json_t>(text.value()).value();
}

// Checks the rules a client generator relies on: every reference resolves, component names use only the characters
// OpenAPI allows, and each path parameter is described by the path's operations.
void expect_usable(const json_t& spec)
{
   expect(spec["openapi"].get_string() == "3.1.0");

   glz::detail::for_each_schema_ref(spec, [&](const std::string& ref) {
      const std::string_view prefix = "#/components/schemas/";
      expect(ref.starts_with(prefix)) << ref;
      expect(ref.size() > prefix.size() && spec["components"]["schemas"].contains(ref.substr(prefix.size()))) << ref;
   });

   if (spec.contains("components")) {
      for (const auto& [name, schema] : spec["components"]["schemas"].get_object()) {
         expect(!name.empty() && std::ranges::all_of(name, [](const char c) {
            return std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' || c == '_';
         })) << name;
         expect(!schema.contains("$defs")) << name;
      }
   }

   for (const auto& [path, methods] : spec["paths"].get_object()) {
      expect(path.find('*') == std::string::npos) << path;
      for (const auto& [method, operation] : methods.get_object()) {
         const size_t described = operation.contains("parameters") ? operation["parameters"].size() : 0;
         expect(described == size_t(std::ranges::count(path, '{'))) << method << path;
         for (size_t i = 0; i < described; ++i) {
            const auto& parameter = operation["parameters"][i];
            expect(path.find('{' + parameter["name"].get_string() + '}') != std::string::npos) << path;
            expect(parameter["in"].get_string() == "path" && parameter["required"].get_boolean()) << path;
            expect(parameter["schema"].contains("type")) << path;
         }
      }
   }
}

const json_t& body_schema(const json_t& operation)
{
   return operation["requestBody"]["content"]["application/json"]["schema"];
}

const json_t& response_schema(const json_t& operation)
{
   return operation["responses"]["200"]["content"]["application/json"]["schema"];
}

const auto no_op = [](const glz::request&, glz::response&) {};

suite openapi_document_tests = [] {
   "each registered type is a component of its own"_test = [] {
      shop::service service{};
      glz::registry<glz::opts{}, glz::REST> registry;
      registry.on(service);

      const auto spec = document(registry.endpoints);
      expect_usable(spec);

      const auto& paths = spec["paths"];
      expect(body_schema(paths["/find"]["post"])["$ref"].get_string() == "#/components/schemas/shop.query");
      expect(response_schema(paths["/find"]["post"])["$ref"].get_string() == "#/components/schemas/shop.order");
      expect(response_schema(paths["/list"]["get"])["$ref"].get_string() ==
             "#/components/schemas/shop.page_shop.order");

      const auto& schemas = spec["components"]["schemas"];
      expect(schemas["shop.query"]["properties"].contains("id"));
      expect(schemas["shop.order"]["properties"].contains("ship_to"));
      expect(!schemas.contains("shop.order_2"));
      expect(schemas["shop.page_shop.order"]["properties"].contains("total"));

      // A container is written where it is used
      const auto& items = response_schema(paths["/items"]["get"]);
      expect(items["type"].get_string() == "array");
      expect(items.contains("items"));

      // 64-bit bounds are past what a double holds
      expect(schemas["uint64_t"]["maximum"].get<std::uint64_t>() == (std::numeric_limits<std::uint64_t>::max)());
      expect(schemas["int64_t"]["minimum"].get<std::int64_t>() == (std::numeric_limits<std::int64_t>::min)());
   };

   "a type that refers to itself is one component"_test = [] {
      glz::http_router router{};
      router.get("/categories", no_op, {.response_schema = glz::write_json_schema<shop::category>().value()});
      // The type is both the body and one of the definitions the body refers to
      router.get(
         "/node", no_op,
         {.response_schema =
             R"({"type":"object","properties":{"next":{"$ref":"#/$defs/node"}},"$defs":{"node":{"type":"object","properties":{"next":{"$ref":"#/$defs/node"}}}},"title":"node"})"});

      const auto spec = document(router);
      expect_usable(spec);
      const auto& schemas = spec["components"]["schemas"];
      expect(response_schema(spec["paths"]["/categories"]["get"])["$ref"].get_string() ==
             "#/components/schemas/shop.category");
      expect(schemas.contains("shop.category"));
      expect(!schemas.contains("shop.category_2"));
      expect(response_schema(spec["paths"]["/node"]["get"])["$ref"].get_string() == "#/components/schemas/node");
      expect(schemas["node"]["properties"]["next"]["$ref"].get_string() == "#/components/schemas/node");
      expect(!schemas.contains("node_2"));
   };

   "registries that describe a type differently get separate components"_test = [] {
      shop::service service{};
      glz::registry<glz::opts{}, glz::REST> lenient;
      lenient.on(service);
      glz::registry<glz::opts{.error_on_missing_keys = true}, glz::REST> strict;
      strict.on(service);

      glz::http_router router{};
      const auto add_routes = [&](const std::string& prefix, const glz::http_router& from) {
         for (const auto& [path, methods] : from.normal_routes.routes) {
            for (const auto& [method, entry] : methods) {
               router.route(method, prefix + path, entry.handle, entry.spec);
            }
         }
      };
      add_routes("/v1", lenient.endpoints);
      add_routes("/v2", strict.endpoints);

      const auto spec = document(router);
      expect_usable(spec);
      const auto component = [&](const char* path) -> const json_t& {
         const auto& ref = body_schema(spec["paths"][path]["post"])["$ref"].get_string();
         return spec["components"]["schemas"][ref.substr(ref.rfind('/') + 1)];
      };
      expect(!component("/v1/find").contains("required"));
      expect(component("/v2/find").contains("required"));
      // A type both describe the same way is shared
      expect(spec["components"]["schemas"].contains("uint64_t"));
      expect(!spec["components"]["schemas"].contains("uint64_t_2"));
   };

   "types whose names differ only in characters OpenAPI does not allow stay apart"_test = [] {
      glz::http_router router{};
      router.post(
         "/a", no_op,
         {.request_body_schema = R"({"type":"object","properties":{"a":true}})", .request_body_type_name = "x<y>"});
      router.post(
         "/b", no_op,
         {.request_body_schema = R"({"type":"object","properties":{"b":true}})", .request_body_type_name = "x y"});

      const auto spec = document(router);
      expect_usable(spec);
      expect(spec["components"]["schemas"].size() == 2);
      expect(spec["components"]["schemas"]["x_y"]["properties"].contains("a"));
      expect(spec["components"]["schemas"]["x_y_2"]["properties"].contains("b"));
   };

   "the keywords MSVC writes in type names are not part of component names"_test = [] {
      using glz::detail::openapi_component_name;
      expect(openapi_component_name("shop::page<shop::order>") == "shop.page_shop.order");
      expect(openapi_component_name("shop::pair<shop::item, shop::page<shop::color> >") ==
             "shop.pair_shop.item_shop.page_shop.color");
      // As MSVC writes them
      expect(openapi_component_name("shop::page<struct shop::order>") == "shop.page_shop.order");
      expect(openapi_component_name("shop::pair<class shop::item,struct shop::page<enum shop::color> >") ==
             "shop.pair_shop.item_shop.page_shop.color");
      expect(openapi_component_name("shop::page<const union shop::value>") == "shop.page_const_shop.value");

      // Only a whole keyword in a template's arguments is left out
      expect(openapi_component_name("shop::page<my_struct >") == "shop.page_my_struct");
      expect(openapi_component_name("shop::page<structure>") == "shop.page_structure");
      expect(openapi_component_name("first class ticket") == "first_class_ticket");
      expect(openapi_component_name("x<struct ") == "x");
   };

   "a server's document can be changed before it is served"_test = [] {
      glz::http_server server{};
      server.get("/thing/:id", no_op);

      auto spec = std::as_const(server).make_openapi("Things", "2.0.0");
      expect(spec.info.title == "Things");
      expect(spec.info.version == "2.0.0");
      spec.info.description = "Everything in stock";
      auto& operation = spec.paths.at("/thing/{id}").get.value();
      operation.summary = "Find a thing";
      operation.parameters->at(0).schema->type = std::string_view{"integer"};

      // What glz::open_api has no member for can be added to the JSON
      auto json = glz::read_json<json_t>(glz::write_json(spec).value()).value();
      json_t::array_t servers{};
      servers.emplace_back()["url"] = "https://example.com";
      json["servers"] = std::move(servers);
      server.get("/openapi.json", [text = glz::write_json(json).value()](const glz::request&, glz::response& res) {
         res.content_type("application/json").body(text);
      });

      expect_usable(json);
      expect(json["info"]["description"].get_string() == "Everything in stock");
      const auto& get = json["paths"]["/thing/{id}"]["get"];
      expect(get["summary"].get_string() == "Find a thing");
      expect(get["parameters"][0]["schema"]["type"].get_string() == "integer");
      expect(json["servers"][0]["url"].get_string() == "https://example.com");
   };

   "path parameters and wildcards are described"_test = [] {
      glz::http_router router{};
      router.get("/thing/:thing_name", no_op);
      router.get(
         "/user/:id/files/*path", no_op,
         {.constraints = {{"id", {.description = "digits", .validation = [](std::string_view) { return true; }}}}});
      router.get("/items:batch", no_op);

      const auto spec = document(router);
      expect_usable(spec);
      const auto& thing = spec["paths"]["/thing/{thing_name}"]["get"]["parameters"][0];
      expect(thing["name"].get_string() == "thing_name");
      expect(thing["schema"]["type"].get_string() == "string");

      const auto& parameters = spec["paths"]["/user/{id}/files/{path}"]["get"]["parameters"];
      expect(parameters.size() == 2);
      expect(parameters[0]["name"].get_string() == "id");
      expect(parameters[0]["description"].get_string() == "digits");
      expect(parameters[1]["name"].get_string() == "path");

      // Only a segment that starts with ':' is a parameter
      expect(spec["paths"].contains("/items:batch"));
   };

   "a schema written by hand is published as it is"_test = [] {
      const std::string schema =
         R"({"title":"code","type":"object","properties":{"value":{"type":"string","description":"say \"hi\"","pattern":"^\\d{3}$"}},"allOf":[{"$ref":"#/$defs/base"}],"$defs":{"base":{"type":"object","x-note":1}}})";
      glz::http_router router{};
      // Neither route names the type, so the first is named by its title
      router.post("/code", no_op, {.request_body_schema = schema});
      router.post("/untitled", no_op, {.request_body_schema = R"({"type":"object","properties":{"a":true}})"});
      router.post("/broken", no_op, {.request_body_schema = "{"});

      const auto spec = document(router);
      expect_usable(spec);
      const auto& code = spec["components"]["schemas"]["code"];
      expect(code["properties"]["value"]["description"].get_string() == R"(say "hi")");
      expect(code["properties"]["value"]["pattern"].get_string() == R"(^\d{3}$)");
      expect(code["allOf"][0]["$ref"].get_string() == "#/components/schemas/base");
      expect(spec["components"]["schemas"]["base"].contains("x-note"));

      expect(body_schema(spec["paths"]["/untitled"]["post"])["properties"].contains("a"));
      expect(!spec["paths"]["/broken"]["post"]["requestBody"]["content"]["application/json"].contains("schema"));
   };

   "a router without schemas has no components"_test = [] {
      glz::http_router router{};
      router.get("/health", no_op);
      const auto spec = document(router);
      expect_usable(spec);
      expect(!spec.contains("components"));
      expect(spec["paths"]["/health"]["get"]["responses"]["200"]["description"].get_string() == "OK");
   };
};

int main()
{
   "openapi_test"_test = [] {
      glz::http_server server{};

      UserService userService;

      // Create a REST registry
      glz::registry<glz::opts{}, glz::REST> registry;

      // Register the UserService with the registry using server.on pattern
      registry.on(userService);

      // Mount the registry endpoints to the server
      server.mount("/api", registry.endpoints);

      // Add some custom GET endpoints
      server.get("/health", [](const glz::request&, glz::response& res) {
         res.content_type("application/json").body(R"({"status": "healthy", "timestamp": "2025-01-01T00:00:00Z"})");
      });

      server.get("/version", [](const glz::request&, glz::response& res) {
         res.content_type("application/json")
            .body(R"({"version": "1.0.0", "service": "user-management", "build": "dev"})");
      });

      // Add some custom PUT endpoints
      server.put("/settings", [](const glz::request&, glz::response& res) {
         res.content_type("application/json").body(R"({"message": "Settings updated successfully"})");
      });

      server.put("/config/database", [](const glz::request&, glz::response& res) {
         res.content_type("application/json").body(R"({"message": "Database configuration updated", "applied": true})");
      });

      // Add a custom POST endpoint as well
      server.post("/auth/login", [](const glz::request&, glz::response& res) {
         res.content_type("application/json").body(R"({"token": "abc123", "expires_in": 3600, "user_id": 1})");
      });

      // Enable the OpenAPI specification endpoint
      server.enable_openapi_spec("/openapi.json", // The path for the spec
                                 "User Management API", // The title of the API
                                 "1.0.0" // The version of the API
      );

      // Test that the registry has registered the endpoints
      expect(registry.endpoints.normal_routes.routes.size() > 0);

      // Basic validation that endpoints were registered
      // The registry should have registered endpoints for:
      // - GET /getAllUsers
      // - POST /getUserById
      // - POST /createUser
      // - POST /deleteUser

      std::cout << "OpenAPI test completed successfully!" << std::endl;
      std::cout << "Registry has " << registry.endpoints.normal_routes.routes.size() << " endpoints registered"
                << std::endl;

      // Print registered endpoints for inspection
      for (const auto& [path, methods] : registry.endpoints.normal_routes.routes) {
         for (const auto& [method, entry] : methods) {
            std::cout << "  - " << glz::to_string(method) << " " << path << std::endl;
         }
      }

      server.bind("127.0.0.1", 0);
      const uint16_t port = server.port();

      // Start the server in a separate thread
      std::thread server_thread([&]() { server.start(); });

      // Give the server time to start
      std::this_thread::sleep_for(std::chrono::milliseconds(100));

      // Make HTTP request to get OpenAPI spec
      try {
         glz::http_client client{};
         auto response_result = client.get("http://127.0.0.1:" + std::to_string(port) + "/openapi.json");

         if (response_result.has_value()) {
            const auto& response = response_result.value();

            std::cout << "\n" << std::string(80, '=') << std::endl;
            std::cout << "OpenAPI Specification from /openapi.json:" << std::endl;
            std::cout << std::string(80, '=') << std::endl;
            std::cout << glz::prettify_json(response.response_body) << std::endl;
            std::cout << std::string(80, '=') << std::endl;

            // Basic validation that we got a valid OpenAPI response
            expect(response.status_code == 200);
            expect(response.response_body.find("openapi") != std::string::npos);
            expect(response.response_body.find("User Management API") != std::string::npos);
            expect(response.response_body.find("paths") != std::string::npos);

            const auto spec = glz::read_json<json_t>(response.response_body);
            expect(spec.has_value());
            if (spec) {
               expect_usable(*spec);
               expect((*spec)["components"]["schemas"].contains("CreateUserRequest"));
            }
         }
         else {
            std::cout << "HTTP request failed with error code: " << response_result.error().value() << std::endl;
            expect(false) << "Failed to get OpenAPI spec";
         }
      }
      catch (const std::exception& e) {
         std::cout << "Error making HTTP request: " << e.what() << std::endl;
         expect(false) << "Failed to get OpenAPI spec";
      }

      // Stop the server
      server.stop();
      if (server_thread.joinable()) {
         server_thread.join();
      }
   };

   return 0;
}
