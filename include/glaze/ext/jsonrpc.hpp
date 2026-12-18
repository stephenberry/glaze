// Glaze Library
// For the license information refer to glaze.hpp

#pragma once

#include <glaze/core/tuple.hpp>
#include <glaze/glaze.hpp>
#include <glaze/util/expected.hpp>
#include <unordered_map>
#include <utility>

namespace glz::rpc
{
   enum struct error_e : int {
      no_error = 0,
      server_error_lower = -32000,
      server_error_upper = -32099,
      invalid_request = -32600,
      method_not_found = -32601,
      invalid_params = -32602,
      internal = -32603,
      parse_error = -32700,
   };

   inline constexpr std::string_view code_as_sv(const error_e error_code) noexcept
   {
      switch (error_code) {
      case error_e::no_error:
         return "No error";
      case error_e::parse_error:
         return "Parse error";
      case error_e::server_error_lower:
      case error_e::server_error_upper:
         return "Server error";
      case error_e::invalid_request:
         return "Invalid request";
      case error_e::method_not_found:
         return "Method not found";
      case error_e::invalid_params:
         return "Invalid params";
      case error_e::internal:
         return "Internal error";
      }
      return "Unknown";
   }
}

// jsonrpc
namespace glz::rpc
{
   using id_t = std::variant<glz::generic::null_t, std::string_view, std::int64_t>;
   inline constexpr std::string_view supported_version{"2.0"};

   // Ceiling on what one batch may answer with. A batch response past this is already outside what
   // a JSON RPC service does in normal operation -- it is roughly sixteen thousand kilobyte
   // responses -- while still being small enough that a request built to be answered expensively is
   // stopped while it is cheap. A service whose legitimate batches are larger raises it; both
   // servers expose it as a per-instance setting.
   inline constexpr size_t default_max_batch_response_size{16u * 1024u * 1024u};

   struct error final
   {
      error_e code{error_e::no_error};
      std::optional<std::string> data{}; // Optional detailed error information
      std::string message{code_as_sv(code)}; // string reflection of member variable code

      // TODO: remove all these constructors when MSVC is fixed
      error() = default;
      error(error_e code) : code(code) {}
      error(error_e code, const std::optional<std::string>& data) : code(code), data(data) {}
      error(error_e code, const std::optional<std::string>& data, const std::string& message)
         : code(code), data(data), message(message)
      {}
      error(const error&) = default;
      error(error&&) = default;
      error& operator=(const error&) = default;
      error& operator=(error&&) = default;

      static error invalid(const error_ctx& pe, auto& buffer)
      {
         std::string format_err{format_error(pe, buffer)};
         return {error_e::invalid_request, format_err.empty() ? std::nullopt : std::optional{format_err},
                 std::string(code_as_sv(error_e::invalid_request))};
      }
      // The envelope was well formed but its `params` could not be read as the method's type.
      // That is a parameter error (-32602), not a malformed request (-32600).
      static error invalid_params(const error_ctx& pe, auto& buffer)
      {
         std::string format_err{format_error(pe, buffer)};
         return {error_e::invalid_params, format_err.empty() ? std::nullopt : std::optional{format_err},
                 std::string(code_as_sv(error_e::invalid_params))};
      }
      static error version(std::string_view presumed_version)
      {
         return {error_e::invalid_request,
                 "Invalid version: " + std::string(presumed_version) + " only supported version is " +
                    std::string(rpc::supported_version),
                 std::string(code_as_sv(error_e::invalid_request))};
      }
      static error method(std::string_view presumed_method)
      {
         return {error_e::method_not_found, "Method: '" + std::string(presumed_method) + "' not found",
                 std::string(code_as_sv(error_e::method_not_found))};
      }
      static error missing_member(std::string_view member)
      {
         return {error_e::invalid_request, "Missing '" + std::string(member) + "' member",
                 std::string(code_as_sv(error_e::invalid_request))};
      }

      operator bool() const noexcept { return code != rpc::error_e::no_error; }

      bool operator==(const rpc::error_e err) const noexcept { return code == err; }

      struct glaze
      {
         using T = error;
         static constexpr auto value = glz::object(&T::code, &T::message, &T::data);
      };
   };

   template <class Params>
   struct request_t
   {
      id_t id{};
      std::string_view method{};
      Params params{};
      std::string_view version{rpc::supported_version};

      struct glaze
      {
         using T = request_t;
         static constexpr auto value = glz::object("jsonrpc", &T::version, //
                                                   &T::method, //
                                                   &T::params, //
                                                   &T::id);
      };
   };

   template <class Params>
   request_t(id_t&&, std::string_view, Params&&) -> request_t<std::decay_t<Params>>;

   using generic_request_t = request_t<glz::raw_json_view>;

   // The request as received, for validating the envelope before any default stands in for a member
   // that was never sent.
   //
   // request_t defaults `jsonrpc` to "2.0" and `method` to "", so a request that omits either reads
   // back indistinguishable from one that sent the default: a missing version passes for 2.0, and a
   // missing method names "" -- which is a live endpoint in the registry, where it addresses the
   // root object. JSON RPC 2.0 requires both members, so absence has to stay separable from
   // present-and-empty. Params are left raw; they are read against the target's own type once the
   // envelope is known to be well formed.
   struct request_envelope_t
   {
      id_t id{};
      std::optional<std::string_view> method{};
      glz::raw_json_view params{};
      std::optional<std::string_view> version{};

      struct glaze
      {
         using T = request_envelope_t;
         static constexpr auto value = glz::object("jsonrpc", &T::version, //
                                                   &T::method, //
                                                   &T::params, //
                                                   &T::id);
      };
   };

   template <class Result>
   struct response_t
   {
      using result_t = Result;

      response_t() = default;
      explicit response_t(rpc::error&& err) : error(std::move(err)) {}
      response_t(id_t&& id, result_t&& result) : id(std::move(id)), result(std::move(result)) {}
      response_t(id_t&& id, rpc::error&& err) : id(std::move(id)), error(std::move(err)) {}

      id_t id{};
      std::optional<result_t> result{}; // todo can this be instead expected<result_t, error>
      std::optional<rpc::error> error{};
      std::string version{rpc::supported_version};

      struct glaze
      {
         using T = response_t;
         static constexpr auto value{glz::object("jsonrpc", &T::version, &T::result, &T::error, &T::id)};
      };
   };
   using generic_response_t = response_t<glz::raw_json_view>;

   template <string_literal Name, class Params, class Result>
   struct method
   {
      static constexpr std::string_view name_v{Name};
      using params_t = Params;
      using result_t = Result;
   };

   namespace concepts
   {
      template <class T>
      concept method_type = requires(T) {
         T::name_v;
         { std::same_as<decltype(T::name_v), std::string_view> };
         typename T::params_t;
         typename T::result_t;
      };

      template <class call_return_t>
      concept call_return_type =
         requires { requires glz::is_any_of<call_return_t, std::string, std::vector<response_t<glz::raw_json>>>; };
   }

   template <concepts::method_type Method>
   struct server_method_t
   {
      static constexpr std::string_view name_v = Method::name_v;
      using params_t = typename Method::params_t;
      using result_t = typename Method::result_t;
      using request_t = rpc::request_t<params_t>;
      using response_t = rpc::response_t<result_t>;
      std::function<expected<result_t, rpc::error>(const params_t&)> callback{
         [](const auto&) { return glz::unexpected{rpc::error{rpc::error_e::internal, "Not implemented"}}; }};
   };

   template <concepts::method_type Method>
   struct client_method_t
   {
      static constexpr std::string_view name_v = Method::name_v;
      using params_t = typename Method::params_t;
      using result_t = typename Method::result_t;
      using request_t = rpc::request_t<params_t>;
      using response_t = rpc::response_t<result_t>;
      using callback_t = std::function<void(const glz::expected<result_t, rpc::error>&, const id_t&)>;
      std::unordered_map<id_t, callback_t> pending_requests;
   };

   namespace detail
   {
      template <string_literal name, class... Method>
      inline constexpr void set_callback(glz::tuple<Method...>& methods, const auto& callback)
      {
         constexpr bool method_found = ((Method::name_v == name) || ...);
         static_assert(method_found, "Method not settable in given tuple.");

         methods.any([&](auto&& method) -> bool {
            using M = std::decay_t<decltype(method)>;
            if constexpr (name == M::name_v) {
               using result_t = typename M::result_t;
               using params_t = typename M::params_t;
               using expected_t = expected<result_t, rpc::error>;
               if constexpr (std::is_invocable_v<decltype(callback), const params_t&>) {
                  using invoke_result_t = std::invoke_result_t<decltype(callback), const params_t&>;
                  if constexpr (std::same_as<std::decay_t<invoke_result_t>, rpc::error>) {
                     method.callback = [=](const params_t& params) -> expected_t {
                        return glz::unexpected{callback(params)};
                     };
                  }
                  else if constexpr (std::is_constructible_v<expected_t, invoke_result_t>) {
                     method.callback = [=](const params_t& params) -> expected_t { return callback(params); };
                  }
                  else {
                     static_assert(false_v<result_t>, "Method return cannot construct expected<result_t, rpc::error>");
                  }
               }
               else {
                  static_assert(false_v<M>, "Method supplied is not invocable with registered types");
               }
               return true;
            }
            else {
               return false;
            }
         });
      }

      // Utility to get index of name_v inside method_t
      template <class T, T value, class... Ts>
      struct index_of_name;

      template <class T, T value, class... Ts>
      struct index_of_name<T, value, T, Ts...>
      {
         static constexpr std::size_t index = 0;
      };

      template <class T, T value, class U, class... Ts>
      struct index_of_name<T, value, U, Ts...>
      {
         static constexpr std::size_t index = (value == U::name_v) ? 0 : 1 + index_of_name<T, value, Ts...>::index;
      };

      template <class T, T value>
      struct index_of_name<T, value>
      {
         static constexpr std::size_t index = (std::numeric_limits<size_t>::max)();
      };

      template <class Map, string_literal Name, class... Method>
      auto get_request_map(glz::tuple<Method...>& methods) -> Map&
      {
         constexpr bool method_found = ((Method::name_v == Name) || ...);
         static_assert(method_found, "Method not declared in client.");

         Map* return_ptr{nullptr};

         methods.any([&return_ptr](auto&& method) -> bool {
            using meth_t = std::remove_reference_t<decltype(method)>;
            if constexpr (Name == meth_t::name_v) {
               return_ptr = &method.pending_requests;
               return true; // break methods loop
            }
            else {
               return false;
            }
         });

         return *return_ptr; // static_assert above should guarantee return_ptr is never null
      }
   }

   template <concepts::method_type... Method>
   struct server
   {
      using raw_response_t = response_t<glz::raw_json>;

      glz::tuple<server_method_t<Method>...> methods{};

      // See rpc::default_max_batch_response_size. A batch answers every element it holds, so a
      // bounded request can ask for an unbounded answer; only the server can cap that.
      size_t max_batch_response_size{rpc::default_max_batch_response_size};

      template <string_literal name>
      constexpr void on(const auto& callback) // std::function<expected<result_t, rpc::error>(params_t const&)>
      {
         detail::set_callback<name>(methods, callback);
      }

      using raw_call_return_t = std::vector<raw_response_t>;
      // Return JSON stringified std::vector<response_t> meaning it can both be error and non-error and batch request
      // response. If `id` is null in json_request a response will not be generated
      // If you would like to handle errors for each request:
      // auto response_vector = server.call<decltype(server_instance)::raw_call_return_t>("...");
      // std::string response = glz::write_json(response_vector);
      template <concepts::call_return_type return_t = std::string>
      return_t call(std::string_view json_request)
      {
         constexpr auto return_helper = []<class Input>(Input&& response) -> auto {
            if constexpr (std::same_as<return_t, std::string>) {
               return glz::write_json(std::forward<Input>(response)).value_or(R"("write error")");
            }
            else if constexpr (std::same_as<Input, raw_response_t>) {
               return std::vector<raw_response_t>{std::forward<Input>(response)};
            }
            else {
               return std::forward<Input>(response);
            }
         };

         if (auto parse_err{glz::validate_json(json_request)}) {
            return return_helper(
               raw_response_t{rpc::error{error_e::parse_error, format_error(parse_err, json_request)}});
         }

         auto batch_requests{glz::read_json<std::vector<glz::raw_json_view>>(json_request)};
         if (batch_requests.has_value() && batch_requests.value().empty()) {
            return return_helper(raw_response_t{rpc::error{error_e::invalid_request}});
         }
         if (batch_requests.has_value()) {
            auto responses{batch_request(batch_requests.value())};
            if (responses.empty()) {
               // A batch made only of notifications has no responses. The spec forbids answering
               // it with an empty array: nothing is what the server sends.
               return {};
            }
            return return_helper(std::move(responses));
         }

         // At this point we are with a single request
         auto response{per_request(json_request)};
         if (response.has_value()) {
            return return_helper(std::move(response.value()));
         }
         return {};
      }

     private:
      auto per_request(std::string_view json_request) -> std::optional<response_t<glz::raw_json>>
      {
         expected<request_envelope_t, glz::error_ctx> request{glz::read_json<request_envelope_t>(json_request)};

         if (!request.has_value()) {
            // Failed, but let's try to extract the `id`
            auto id{glz::get_as_json<id_t, "/id">(json_request)};
            if (!id.has_value()) {
               return raw_response_t{rpc::error::invalid(request.error(), json_request)};
            }
            return raw_response_t{std::move(id.value()), rpc::error::invalid(request.error(), json_request)};
         }

         auto& req{request.value()};
         // A request without an `id` is a notification, and JSON RPC 2.0 forbids answering one on
         // any path -- including a batch element. The checks below are for a caller that sent a
         // request; `respond` is what keeps an error from producing a response to a notification.
         const bool notification = std::holds_alternative<glz::generic::null_t>(req.id);
         const auto respond =
            [&req, notification](rpc::error&& err) -> std::optional<response_t<glz::raw_json>> {
            if (notification) {
               return std::nullopt;
            }
            return raw_response_t{std::move(req.id), std::move(err)};
         };

         // `jsonrpc` and `method` are both required. Neither may fall through to a default: an
         // absent version would pass for 2.0, and an absent method would be matched against the
         // registered names as if the caller had asked for "".
         if (!req.version) {
            return respond(rpc::error::missing_member("jsonrpc"));
         }
         if (*req.version != rpc::supported_version) {
            return respond(rpc::error::version(*req.version));
         }
         if (!req.method) {
            return respond(rpc::error::missing_member("method"));
         }
         const std::string_view method_name{*req.method};

         std::optional<response_t<glz::raw_json>> return_v{};
         bool method_found = methods.any([&json_request, &req, &respond, notification, method_name,
                                          &return_v](auto&& method) -> bool {
            using meth_t = std::remove_reference_t<decltype(method)>;
            if (method_name != meth_t::name_v) {
               return false;
            }
            const auto& params_request{glz::read_json<typename meth_t::request_t>(json_request)};
            if (params_request.has_value()) {
               expected<typename meth_t::result_t, rpc::error> result{
                  std::invoke(method.callback, params_request->params)};
               if (result.has_value()) {
                  auto json_result = glz::write_json(result);
                  if (json_result) {
                     if (!notification) {
                        return_v = raw_response_t{std::move(req.id), std::move(json_result.value())};
                     }
                  }
                  else {
                     return_v = respond(rpc::error{error_e::parse_error, format_error(json_result.error())});
                  }
               }
               else {
                  return_v = respond(std::move(result.error()));
               }
            }
            else {
               // The envelope parsed, so the request is well formed; it is the parameters that do
               // not match what the method takes.
               return_v = respond(rpc::error::invalid_params(params_request.error(), json_request));
            }
            return true;
         });
         if (!method_found) {
            return respond(rpc::error::method(method_name));
         }
         return return_v;
      };

      // What a response will cost once written. The registry can sum finished strings; here the
      // responses are still structured, so this has to account for every part the caller can grow.
      // Three of them can: the result body, the error text, and -- the one that is easy to miss --
      // the id, which is echoed back verbatim from the request and is not otherwise bounded.
      //
      // Escaping is not modelled. A result body is raw JSON and is written as-is, but error text and
      // a string id are escaped on the way out, which can double them at worst: glaze rejects raw
      // control bytes, so the only escapes reachable from a legal request are the two-byte kind. The
      // limit therefore bounds the written response within a small constant factor rather than
      // exactly, which is what it is for.
      static size_t response_cost(const raw_response_t& response)
      {
         size_t cost = 64; // envelope: version and the surrounding punctuation
         if (auto* id = std::get_if<std::string_view>(&response.id)) {
            cost += id->size();
         }
         if (response.result) {
            cost += response.result->str.size();
         }
         if (response.error) {
            cost += response.error->message.size();
            if (response.error->data) {
               cost += response.error->data->size();
            }
         }
         return cost;
      }

      auto batch_request(const std::vector<glz::raw_json_view>& batch_requests)
      {
         std::vector<response_t<glz::raw_json>> return_vec;
         return_vec.reserve(batch_requests.size());
         size_t total_size{2}; // []
         for (auto&& request : batch_requests) {
            auto response{per_request(request.str)};
            if (response.has_value()) {
               total_size += response_cost(response.value()) + 1; // +1 for comma
               // Checked as the batch is walked, so the memory the limit bounds is never allocated.
               // The batch is abandoned rather than truncated -- a caller must not mistake a partial
               // array for a complete one.
               if (total_size > max_batch_response_size) {
                  return std::vector<response_t<glz::raw_json>>{raw_response_t{rpc::error{error_e::server_error_lower,
                                                                                          "Batch response exceeds "
                                                                                          "max_batch_response_size"}}};
               }
               return_vec.emplace_back(std::move(response.value()));
            }
         }
         return return_vec;
      }
   };

   template <concepts::method_type... Method>
   struct client
   {
      glz::tuple<client_method_t<Method>...> methods{};

      rpc::error call(std::string_view json_response)
      {
         expected<generic_response_t, glz::error_ctx> response{glz::read_json<generic_response_t>(json_response)};

         if (!response.has_value()) {
            return rpc::error{rpc::error_e::parse_error, format_error(response.error(), json_response)};
         }

         auto& res{response.value()};

         rpc::error return_v{};
         bool id_found = methods.any([&json_response, &res, &return_v](auto&& method) -> bool {
            using meth_t = std::remove_reference_t<decltype(method)>;

            if (auto it{method.pending_requests.find(res.id)}; it != std::end(method.pending_requests)) {
               auto [id, callback] = *it;

               expected<typename meth_t::response_t, glz::error_ctx> response{
                  glz::read_json<typename meth_t::response_t>(json_response)};

               if (!response.has_value()) {
                  return_v = rpc::error{rpc::error_e::parse_error, format_error(response.error(), json_response)};
               }
               else {
                  auto& res_typed{response.value()};
                  if (res_typed.result.has_value()) {
                     std::invoke(callback, res_typed.result.value(), res_typed.id);
                  }
                  else if (res_typed.error.has_value()) {
                     std::invoke(callback, unexpected(res_typed.error.value()), res_typed.id);
                  }
                  else {
                     return_v = rpc::error{rpc::error_e::parse_error, R"(Missing key "result" or "error" in response)"};
                  }
               }
               method.pending_requests.erase(it);
               return true;
            }
            return false;
         });

         if (!id_found) [[unlikely]] {
            if (!return_v) {
               if (std::holds_alternative<std::string_view>(res.id)) {
                  return_v = rpc::error{error_e::internal,
                                        "id: '" + std::string(std::get<std::string_view>(res.id)) + "' not found"};
               }
               else {
                  return_v =
                     rpc::error{error_e::internal,
                                "id: " + glz::write_json(res.id).value_or("interal write error") + " not found"};
               }
            }
         }

         return return_v;
      }

      // callback should be of type std::function<void(glz::expected<result_t, rpc::error> const&, jsonrpc_id_type
      // const&)> where result_t is the result type declared for the given method name returns the request string and
      // whether the callback was inserted into the queue if the callback was not inserted into the queue it can mean
      // that the input was a notification or more serious, conflicting id, the provided id should be unique!
      template <string_literal Name>
      [[nodiscard]] std::pair<std::string, bool> request(id_t&& id, auto&& params, auto&& callback)
      {
         constexpr bool method_found = ((Method::name_v == Name) || ...);
         static_assert(method_found, "Method not declared in client.");

         using Params = std::remove_cvref_t<decltype(params)>;
         constexpr bool params_type_found = (std::is_same_v<typename Method::params_t, Params> || ...);
         static_assert(params_type_found, "Input parameters do not match constructed client parameter types.");

         constexpr bool method_params_match =
            ((Method::name_v == Name && std::is_same_v<typename Method::params_t, Params>) || ...);
         static_assert(method_params_match, "Method name and given params type do not match.");

         rpc::request_t req{std::forward<decltype(id)>(id), Name.sv(), std::forward<decltype(params)>(params)};

         if (std::holds_alternative<glz::generic::null_t>(id)) {
            return {glz::write_json(std::move(req)).value_or(R"("write error")"), false};
         }

         // Some bookkeeping store the callback
         bool inserted{false};
         methods.any([&inserted, &req, cb = std::forward<decltype(callback)>(callback)](auto&& method) -> bool {
            using meth_t = std::remove_reference_t<decltype(method)>;
            if constexpr (Name == meth_t::name_v) {
               [[maybe_unused]] decltype(method.pending_requests.begin()) unused{}; // iterator_t
               std::tie(unused, inserted) = method.pending_requests.emplace(std::pair{req.id, cb});
               return true; // break methods loop
            }
            else {
               return false;
            }
         });

         return {glz::write_json(std::move(req)).value_or(R"("write error")"), inserted};
      }

      template <string_literal Name>
      [[nodiscard]] auto notify(auto&& params) -> std::string
      {
         auto placebo{[](auto&, auto&) {}};
         return request<Name>(glz::generic::null_t{}, params, std::move(placebo)).first;
      }

      template <string_literal Name>
      [[nodiscard]] const auto& get_request_map() const
      {
         constexpr auto idx = detail::index_of_name<decltype(Name), Name, Method...>::index;
         using method_element = glz::tuple_element_t<idx, std::tuple<client_method_t<Method>...>>;
         using request_map_t = decltype(method_element().pending_requests);
         return detail::get_request_map<request_map_t, Name>(methods);
      }

      template <string_literal Name>
      [[nodiscard]] auto& get_request_map()
      {
         constexpr auto idx = detail::index_of_name<decltype(Name), Name, Method...>::index;
         using method_element = glz::tuple_element_t<idx, std::tuple<client_method_t<Method>...>>;
         using request_map_t = decltype(method_element().pending_requests);
         return detail::get_request_map<request_map_t, Name>(methods);
      }
   };
} // namespace glz::rpc
