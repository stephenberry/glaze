// Glaze Library - For the license information refer to glaze.hpp
#pragma once

#include <algorithm>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "glaze/json.hpp"
#include "glaze/json/schema.hpp"
#include "glaze/net/http_router.hpp"

// To deconflict Windows.h, which defines a DELETE macro that collides with http_method::DELETE. The undef in
// http_router.hpp is include-guarded, so it does not re-run when asio pulls in Windows.h after that header.
#ifdef DELETE
#undef DELETE
#endif

namespace glz
{
   struct openapi_info
   {
      std::string title = "API";
      std::string version = "1.0.0";
      std::optional<std::string> description{};
   };

   struct openapi_schema_ref
   {
      std::string ref{}; // Reference to schema like "#/components/schemas/TypeName"
   };

   struct openapi_media_type
   {
      // JSON rather than a glz::schema, so that a route's schema is published as it was written, with any keyword
      // glz::schema does not have
      std::optional<glz::generic_u64> schema{};
      std::optional<std::string> example{};
   };

   struct openapi_request_body
   {
      std::optional<std::string> description{};
      std::unordered_map<std::string, openapi_media_type> content{};
      bool required = false;
   };

   struct openapi_parameter
   {
      std::string name{};
      std::string in{}; // "path", "query", "header", or "cookie"
      std::optional<std::string> description{};
      bool required = false;
      std::optional<glz::schema> schema{};
   };

   struct openapi_response
   {
      std::string description{};
      std::optional<std::unordered_map<std::string, openapi_media_type>> content{};
   };

   struct openapi_components
   {
      std::optional<std::unordered_map<std::string, glz::generic_u64>> schemas{};
   };

   struct openapi_operation
   {
      std::optional<std::vector<std::string>> tags{};
      std::optional<std::string> summary{};
      std::optional<std::string> operationId{};
      std::optional<std::vector<openapi_parameter>> parameters{};
      std::optional<openapi_request_body> requestBody{};
      std::unordered_map<std::string, openapi_response> responses{};
   };

   struct openapi_path_item
   {
      std::optional<openapi_operation> get{};
      std::optional<openapi_operation> put{};
      std::optional<openapi_operation> post{};
      std::optional<openapi_operation> del{}; // Mapped to "delete" in JSON
      std::optional<openapi_operation> patch{};
   };

   struct open_api
   {
      std::string openapi = "3.1.0"; // the first version whose schemas are JSON Schema 2020-12, as Glaze writes them
      openapi_info info{};
      std::optional<openapi_components> components{};
      std::unordered_map<std::string, openapi_path_item> paths{};
   };
}

template <>
struct glz::meta<glz::openapi_path_item>
{
   using T = glz::openapi_path_item;
   static constexpr auto value = glz::object(&T::get, &T::put, &T::post, "delete", &T::del, &T::patch);
};

namespace glz::detail
{
   // The length of the keyword that MSVC writes before a class or enum in a template's arguments, as in
   // "page<struct item>", or zero if there is none at pos
   inline size_t type_keyword_size(const std::string_view type_name, const size_t pos)
   {
      if (pos > 0 && (type_name[pos - 1] == '<' || type_name[pos - 1] == ',' || type_name[pos - 1] == ' ') &&
          type_name.find('<') < pos) {
         for (const std::string_view keyword : {"struct ", "class ", "enum ", "union "}) {
            if (type_name.substr(pos).starts_with(keyword)) {
               return keyword.size();
            }
         }
      }
      return 0;
   }

   // A component name may hold only letters, digits, '.', '-' and '_', so "ns::page<ns::item>" is "ns.page_ns.item"
   inline std::string openapi_component_name(const std::string_view type_name)
   {
      std::string name{};
      for (size_t i = 0; i < type_name.size(); ++i) {
         i += type_keyword_size(type_name, i); // not part of the name on other compilers
         if (i == type_name.size()) {
            break;
         }
         const char c = type_name[i];
         if (type_name.substr(i).starts_with("::")) {
            name += '.';
            ++i;
         }
         else if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-') {
            name += c;
         }
         else if (c == '_' || (!name.empty() && name.back() != '_')) {
            name += '_';
         }
      }
      while (!name.empty() && (name.back() == '_' || name.back() == '.')) {
         name.pop_back();
      }
      return name.empty() ? "schema" : name;
   }

   // Calls f with each "$ref" in a schema
   template <class Schema, class F>
   void for_each_schema_ref(Schema& node, const F& f)
   {
      if (auto* object = node.template get_if<generic_u64::object_t>()) {
         for (auto& [key, value] : *object) {
            if (auto* ref = value.template get_if<std::string>(); ref && key == "$ref") {
               f(*ref);
            }
            else {
               for_each_schema_ref(value, f);
            }
         }
      }
      else if (auto* array = node.template get_if<generic_u64::array_t>()) {
         for (auto& value : *array) {
            for_each_schema_ref(value, f);
         }
      }
   }

   // Whether a schema describes an object or an enum, the types a client generator should name
   inline bool is_named_openapi_schema(const generic_u64::object_t& schema)
   {
      if (schema.contains("properties") || schema.contains("enum")) {
         return true;
      }
      const auto one_of = schema.find("oneOf");
      const auto* branches = one_of == schema.end() ? nullptr : one_of->second.get_if<generic_u64::array_t>();
      return branches && !branches->empty() && std::all_of(branches->begin(), branches->end(), [](const auto& branch) {
                return branch.contains("const");
             });
   }

   // Gathers the types that route schemas define into the components of one OpenAPI document. A "$ref" to "#/$defs/..."
   // resolves against the root of the document, which has no "$defs", so each definition becomes a component.
   // A template so that only a program that serves a document compiles the reading and writing of Json.
   template <class Json>
   struct openapi_components_builder
   {
      using object_t = typename Json::object_t;

      static constexpr std::string_view defs_prefix = "#/$defs/";
      static constexpr std::string_view components_prefix = "#/components/schemas/";

      struct definition
      {
         std::string text{}; // the schema as its route wrote it
         std::string component{};
      };

      // Within a scope a type has one schema. Registries with different options can describe a type differently, and a
      // schema that disagrees with every scope so far starts another, whose components get names of their own.
      using scope = std::map<std::string, definition, std::less<>>;

      std::unordered_map<std::string, Json> components{};
      std::vector<scope> scopes{};

      // Returns what to publish for a body with the given schema: a reference to its component if it is an object or
      // enum with a name, and otherwise the schema itself. Returns nothing if the schema is not JSON.
      std::optional<Json> publish(const std::string& schema, const std::optional<std::string>& type_name)
      {
         auto body = read_json<Json>(schema);
         if (!body) {
            return std::nullopt;
         }
         auto* root = body->template get_if<object_t>();
         if (!root) {
            return std::move(*body);
         }

         object_t types{};
         if (const auto defs = root->find("$defs"); defs != root->end()) {
            if (auto* object = defs->second.template get_if<object_t>()) {
               types = std::move(*object);
               root->erase("$defs");
            }
         }

         std::string name = type_name.value_or("");
         if (const auto title = root->find("title");
             name.empty() && title != root->end() && title->second.is_string()) {
            name = title->second.get_string();
         }
         bool is_component = !name.empty() && is_named_openapi_schema(*root);
         if (is_component) {
            Json type = *body;
            type.get_object().erase("title"); // a definition has none
            // A type that refers to itself is among its own definitions
            const auto [it, inserted] = types.try_emplace(name, type);
            is_component = inserted || text_of(it->second) == text_of(type);
         }

         const auto& known = add(std::move(types));
         if (is_component) {
            Json reference{};
            reference["$ref"] = std::string{components_prefix} + known.find(name)->second.component;
            return reference;
         }
         refer_to_components(*body, known);
         return std::move(*body);
      }

     private:
      static std::string text_of(const Json& schema) { return write_json(schema).value_or(""); }

      static void refer_to_components(Json& schema, const scope& known)
      {
         for_each_schema_ref(schema, [&](std::string& ref) {
            if (ref.starts_with(defs_prefix)) {
               if (const auto it = known.find(std::string_view{ref}.substr(defs_prefix.size())); it != known.end()) {
                  ref = std::string{components_prefix} + it->second.component;
               }
            }
         });
      }

      // Adds the types that are not components yet, and returns the scope that holds them all
      const scope& add(object_t types)
      {
         scope found{};
         for (const auto& [name, schema] : types) {
            found.try_emplace(std::string{name}, definition{.text = text_of(schema)});
         }

         auto known = std::find_if(scopes.begin(), scopes.end(), [&](const scope& candidate) {
            return std::all_of(found.begin(), found.end(), [&](const auto& type) {
               const auto it = candidate.find(type.first);
               return it == candidate.end() || it->second.text == type.second.text;
            });
         });
         if (known == scopes.end()) {
            known = scopes.emplace(scopes.end());
         }

         std::vector<std::string_view> added{};
         for (auto& [name, type] : found) {
            if (known->contains(name)) {
               continue;
            }
            type.component = shared_component(name, type.text);
            if (type.component.empty()) {
               type.component = unused_name(openapi_component_name(name));
               components.try_emplace(type.component);
               added.emplace_back(name);
            }
            known->emplace(name, type);
         }
         // Once every type has a component, their references to each other can be rewritten
         for (const auto name : added) {
            auto& schema = types.find(name)->second;
            refer_to_components(schema, *known);
            components[known->find(name)->second.component] = std::move(schema);
         }
         return *known;
      }

      // The component of an identical type in another scope, if the type refers to no others that could differ
      std::string shared_component(const std::string_view name, const std::string_view text) const
      {
         if (text.find(defs_prefix) == std::string_view::npos) {
            for (const auto& other : scopes) {
               if (const auto it = other.find(name); it != other.end() && it->second.text == text) {
                  return it->second.component;
               }
            }
         }
         return {};
      }

      std::string unused_name(const std::string& name) const
      {
         std::string candidate = name;
         for (size_t n = 2; components.contains(candidate); ++n) {
            candidate = name + '_' + std::to_string(n);
         }
         return candidate;
      }
   };

   // Turns a route such as "/user/:id/files/*path" into the OpenAPI path "/user/{id}/files/{path}"
   inline std::string openapi_path(const std::string_view route, std::vector<std::string>& parameters)
   {
      std::string path{};
      for (size_t i = 0; i < route.size();) {
         if ((route[i] == ':' || route[i] == '*') && (i == 0 || route[i - 1] == '/')) {
            const size_t end = (std::min)(route.find('/', i), route.size());
            parameters.emplace_back(route.substr(i + 1, end - i - 1));
            path += '{' + parameters.back() + '}';
            i = end;
         }
         else {
            path += route[i];
            ++i;
         }
      }
      return path;
   }

   // Describes the routes of a route_table
   template <class Routes>
   open_api make_openapi(const Routes& routes, const std::string_view title, const std::string_view version)
   {
      open_api spec{};
      spec.info.title = title;
      spec.info.version = version;

      openapi_components_builder<generic_u64> builder{};

      // In order, so that component names do not depend on how the routes are hashed
      std::map<std::string_view, const typename Routes::mapped_type*> ordered_routes{};
      for (const auto& [route, methods] : routes) {
         ordered_routes.emplace(route, &methods);
      }

      for (const auto& [route, methods] : ordered_routes) {
         std::vector<std::string> parameters{};
         auto& path_item = spec.paths[openapi_path(route, parameters)];

         std::map<http_method, const route_spec*> ordered_methods{};
         for (const auto& [method, entry] : *methods) {
            ordered_methods.emplace(method, &entry.spec);
         }

         for (const auto& [method, described] : ordered_methods) {
            openapi_operation op{};
            op.summary = described->description;
            if (!described->tags.empty()) {
               op.tags = described->tags;
            }
            op.operationId = std::string(to_string(method)).append(route);

            for (const auto& name : parameters) {
               if (!op.parameters) op.parameters.emplace();
               auto& parameter = op.parameters->emplace_back();
               parameter.name = name;
               parameter.in = "path";
               parameter.required = true;
               parameter.schema.emplace().type = std::string_view{"string"};
               if (const auto it = described->constraints.find(name); it != described->constraints.end()) {
                  parameter.description = it->second.description;
               }
            }

            if (described->request_body_schema) {
               auto& body = op.requestBody.emplace();
               body.required = true;
               body.content["application/json"].schema =
                  builder.publish(*described->request_body_schema, described->request_body_type_name);
            }

            auto& ok = op.responses["200"];
            ok.description = "OK";
            if (described->response_schema) {
               ok.description = "Successful response";
               ok.content.emplace()["application/json"].schema =
                  builder.publish(*described->response_schema, described->response_type_name);
            }

            switch (method) {
            case http_method::GET:
               path_item.get = std::move(op);
               break;
            case http_method::POST:
               path_item.post = std::move(op);
               break;
            case http_method::PUT:
               path_item.put = std::move(op);
               break;
            case http_method::DELETE:
               path_item.del = std::move(op);
               break;
            case http_method::PATCH:
               path_item.patch = std::move(op);
               break;
            default:
               break;
            }
         }
      }

      if (!builder.components.empty()) {
         spec.components.emplace().schemas = std::move(builder.components);
      }
      return spec;
   }
}
