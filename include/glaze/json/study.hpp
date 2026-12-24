// Glaze Library
// For the license information refer to glaze.hpp

#pragma once

#include <algorithm>
#include <cmath>
#include <concepts>
#include <limits>
#include <numeric>
#include <random>

#include "glaze/core/common.hpp"
#include "glaze/json/json_ptr.hpp"
#include "glaze/json/read.hpp"
#include "glaze/json/write.hpp"
#include "glaze/thread/threadpool.hpp"
#include "glaze/util/expected.hpp"
#include "glaze/util/type_traits.hpp"

namespace glz
{
   using basic = std::variant<bool, char, char8_t, unsigned char, signed char, short, unsigned short, float, int,
                              unsigned int, long, unsigned long, double, long long, unsigned long long, std::string>;

   // Explicitly defining basic_ptr to avoid additional template instantiations
   using basic_ptr =
      std::variant<bool*, char*, char8_t*, unsigned char*, signed char*, short*, unsigned short*, float*, int*,
                   unsigned int*, long*, unsigned long*, double*, long long*, unsigned long long*, std::string*>;

   namespace study
   {
      struct param
      {
         std::string ptr{};
         std::string distribution{}; // TODO: make an enum
         std::vector<raw_json> range{};
      };

      struct design
      {
         std::vector<param> params{}; //!< study parameters
         std::vector<std::unordered_map<std::string, raw_json>>
            states{}; //!< map of pointer syntax and json representation
         std::unordered_map<std::string, raw_json> overwrite{}; //!< pointer syntax and json representation
         std::default_random_engine::result_type seed{}; //!< Seed for randomized study
         size_t random_samples{}; //!< Number of runs to perform in randomized study.
                                  //! If zero it will run a full
                                  //!< factorial ignoring random distributions
                                  //!< instead instead of a randomized study
      };
   } // namespace study

   template <>
   struct meta<study::param>
   {
      using T = study::param;
      static constexpr auto value = object("ptr", &T::ptr, "dist", &T::distribution, "values", &T::range);
   };

   template <>
   struct meta<study::design>
   {
      using T = study::design;
      static constexpr auto value = object("params", &T::params, "states", &T::states, "overwrite", &T::overwrite,
                                           "seed", &T::seed, "random_samples", &T::random_samples);
   };

   namespace study
   {
      void overwrite(auto& state, const std::unordered_map<std::string, raw_json>& overwrites)
      {
         for (auto&& [json_ptr, raw_json_str] : overwrites) {
            read_as_json(state, json_ptr, raw_json_str.str);
         }
      }

      struct param_set
      {
         basic_ptr param_ptr{}; // to only seek once
         std::vector<basic> elements{};
      };

      // Whether a double fits in an integer type once its fraction is dropped. Converting one that does not is
      // undefined.
      template <std::integral V>
      [[nodiscard]] bool fits_integer(const double value)
      {
         // The largest value of the type may not be exact as a double, but the power of two above it is
         const double limit = std::ldexp(1.0, std::numeric_limits<V>::digits);
         const double truncated = std::trunc(value);
         return truncated < limit && truncated >= (std::is_signed_v<V> ? -limit : 0.0);
      }

      // Distributions other than "elements" produce doubles, which are converted to the parameter's type
      [[nodiscard]] inline error_code assign_param(const basic_ptr& param_ptr, const basic& element)
      {
         return std::visit(
            [&](auto&& ptr) {
               using V = std::remove_pointer_t<std::decay_t<decltype(ptr)>>;

               if (auto* value = std::get_if<V>(&element)) {
                  *ptr = *value;
                  return error_code::none;
               }
               if constexpr (std::is_convertible_v<double, V>) {
                  if (auto* value = std::get_if<double>(&element)) {
                     if constexpr (std::integral<V> && !std::same_as<V, bool>) {
                        if (!fits_integer<V>(*value)) {
                           return error_code::elements_not_convertible_to_design;
                        }
                     }
                     *ptr = static_cast<V>(*value);
                     return error_code::none;
                  }
               }
               return error_code::elements_not_convertible_to_design;
            },
            param_ptr);
      }

      template <class State>
      struct full_factorial
      {
         State state{};
         std::vector<param_set> param_sets;
         std::size_t index{};
         std::size_t max_index{};
         error_ctx error{}; //!< Set if the design is invalid, in which case generate() returns this error

         full_factorial(State _state, const design& design) : state(std::move(_state))
         {
            max_index = design.params.empty() ? 0 : 1;

            overwrite(state, design.overwrite);

            for (auto& param : design.params) {
               auto pe = param_set_from_dist(param);
               if (!pe) {
                  error = pe.error();
                  max_index = 1; // so that iterating over the study reports the error
                  return;
               }
               max_index *= pe->elements.size();
               param_sets.emplace_back(std::move(*pe));
            }
         }

         bool done() const { return index >= max_index; }

         std::size_t size() const { return max_index; }

         [[nodiscard]] expected<State, error_code> generate(const size_t i)
         {
            if (error) {
               return unexpected(error.ec);
            }

            size_t deconst_index = i;
            for (auto& param_set : param_sets) {
               const auto this_size = (std::max)(param_set.elements.size(), size_t{1});
               const auto this_index = deconst_index % this_size;
               deconst_index /= this_size;
               const auto ec = assign_param(param_set.param_ptr, param_set.elements[this_index]);
               if (bool(ec)) {
                  return unexpected(ec);
               }
            }

            return state;
         }

         [[nodiscard]] expected<State, error_code> generate() { return generate(index++); }

         expected<param_set, error_ctx> param_set_from_dist(const param& dist)
         {
            param_set param_set;

            error_ctx pe{};
            bool found = seek(
               [&](auto&& val) {
                  if constexpr (std::is_assignable_v<basic, std::decay_t<decltype(val)>>) {
                     param_set.param_ptr = &val;
                  }
                  else {
                     pe.ec = error_code::no_matching_variant_type; // Study params only support basic types like
                                                                   // double, int, bool, or std::string
                  }
               },
               state, dist.ptr);
            if (!found) {
               pe.ec = error_code::nonexistent_json_ptr;
               return unexpected(pe);
            }

            if (pe) {
               return unexpected(pe);
            }

            if (dist.distribution == "elements") {
               if (dist.range.empty()) {
                  return unexpected(error_ctx{0, error_code::invalid_distribution_elements});
               }
               std::visit(
                  [&](auto&& param_ptr) {
                     for (auto&& j : dist.range) {
                        auto elem = *param_ptr;
                        pe = read_json(elem, j.str);
                        if (pe) {
                           return;
                        }
                        param_set.elements.emplace_back(elem);
                     }
                  },
                  param_set.param_ptr);
               if (pe) {
                  return unexpected(pe);
               }
            }
            else if (dist.distribution == "linspace") {
               if (dist.range.size() != 3) {
                  return unexpected(error_ctx{
                     0, error_code::invalid_distribution_elements}); // distribution's range must have 3 elements
               }

               double start{};
               double step{};
               double stop{};

               if (auto ec = read_json(start, dist.range[0].str)) {
                  return unexpected(ec);
               }
               if (auto ec = read_json(step, dist.range[1].str)) {
                  return unexpected(ec);
               }
               if (auto ec = read_json(stop, dist.range[2].str)) {
                  return unexpected(ec);
               }

               if (start > stop) {
                  std::swap(start, stop);
               }

               // A step that is not positive, or that is lost to rounding, would never reach stop
               const double largest = (std::max)(std::abs(start), std::abs(stop));
               if (!(step > 0.0 && largest + step > largest)) {
                  return unexpected(error_ctx{0, error_code::invalid_distribution_elements});
               }

               for (; start <= stop; start += step) {
                  param_set.elements.emplace_back(start);
               }
            }
            else {
               return unexpected(error_ctx{0, error_code::unknown_distribution});
            }

            return param_set;
         }
      };

      template <class T>
      concept generator = requires(T g) {
         g.generate();
         g.done();
      };

      // Takes a state generator and a function on which to invoke the state
      void run_study(generator auto& g, auto&& f)
      {
         glz::pool pool{};
         size_t job_num = 0;
         while (!g.done()) {
            // generate mutates
            // TODO: maybe save states and mutate them across threads
            pool.emplace_back([=, state = g.generate()](const auto) { f(std::move(state), job_num); });
            ++job_num;
         }
         pool.wait();
      }

      template <class T>
         requires range<T>
      void run_study(T& states, auto&& f)
      {
         glz::pool pool{};
         const auto n = states.size();
         for (size_t i = 0; i < n; ++i) {
            pool.emplace_back([=, state = states[i]](const auto) { f(std::move(state), i); });
         }
         pool.wait();
      }

      struct random_param
      {
         basic_ptr param_ptr{};
         basic value{};
         std::function<basic()> gen{};
         [[nodiscard]] error_code apply() { return assign_param(param_ptr, value); }
      };

      template <class State>
      struct random_doe
      {
         State state{};

         std::default_random_engine::result_type seed{};
         size_t random_samples{};

         std::default_random_engine engine{};
         std::vector<size_t> resample_indices{};
         size_t index = 0;

         std::vector<std::vector<random_param>> params_per_state{};
         error_ctx error{}; //!< Set if the design is invalid, in which case generate() returns this error

         random_doe(State _state, const design& design)
            : state(std::move(_state)), seed(design.seed), random_samples(design.random_samples)
         {
            overwrite(state, design.overwrite);

            engine.seed(seed);
            resample_indices.resize(random_samples);
            std::iota(std::begin(resample_indices), std::end(resample_indices), 0);

            std::vector<random_param> params{};
            for (auto& param : design.params) {
               auto pe = param_from_dist(param);
               if (!pe) {
                  error = pe.error();
                  params_per_state.resize(1); // so that iterating over the study reports the error
                  resample_indices.assign(1, 0);
                  return;
               }
               params.emplace_back(std::move(*pe));
            }
            params_per_state.assign(random_samples, params);

            resample(1.0);
         }

         bool done() const { return index >= params_per_state.size(); }

         [[nodiscard]] expected<State, error_code> generate(const size_t i)
         {
            if (error) {
               return unexpected(error.ec);
            }

            if (i >= params_per_state.size()) {
               return unexpected(error_code::array_element_not_found);
            }

            auto& params = params_per_state[i];
            for (auto& param : params) {
               if (const auto ec = param.apply(); bool(ec)) {
                  return unexpected(ec);
               }
            }

            return state;
         }

         [[nodiscard]] expected<State, error_code> generate() { return generate(index++); }

         void reset() { index = 0; }

         std::size_t size() { return params_per_state.size(); }

         // Draws new values for a ratio of the runs, from 0 to 1
         void resample(double ratio)
         {
            ratio = std::clamp(ratio, 0.0, 1.0);
            std::shuffle(std::begin(resample_indices), std::end(resample_indices), engine);
            std::size_t to_resample = static_cast<std::size_t>(std::ceil(ratio * params_per_state.size()));

            for (std::size_t i = 0; i < to_resample; ++i) {
               auto& params = params_per_state[resample_indices[i]];
               for (auto& param : params) {
                  param.value = param.gen();
               }
            }

            reset();
         }

         // Draws evenly from start to stop. For a bool or an integer these are the whole numbers in the range,
         // including both ends. Returns false if there are none.
         [[nodiscard]] bool draw_uniformly(random_param& param, double start, double stop)
         {
            if (start > stop) {
               std::swap(start, stop);
            }

            const bool is_integral =
               std::visit([](auto&& ptr) { return std::integral<std::remove_pointer_t<std::decay_t<decltype(ptr)>>>; },
                          param.param_ptr);
            if (!is_integral) {
               param.gen = [this, dist = std::uniform_real_distribution<double>(start, stop)]() mutable {
                  return dist(this->engine);
               };
               return true;
            }

            start = std::ceil(start);
            stop = std::floor(stop);
            if (start > stop) {
               return false;
            }
            // Rounding can make the distribution return its upper bound, hence the min
            param.gen = [this, stop, dist = std::uniform_real_distribution<double>(start, stop + 1.0)]() mutable {
               return (std::min)(std::floor(dist(this->engine)), stop);
            };
            return true;
         }

         expected<random_param, error_ctx> param_from_dist(const param& dist)
         {
            random_param result{};

            error_ctx pe{};
            bool found = seek(
               [&](auto&& val) {
                  if constexpr (std::is_assignable_v<basic, std::decay_t<decltype(val)>>) {
                     result.param_ptr = &val;
                  }
                  else {
                     pe.ec = error_code::no_matching_variant_type; // Study params only support basic types like
                                                                   // double, int, bool, or std::string
                  }
               },
               state, dist.ptr);
            if (!found) {
               pe.ec = error_code::nonexistent_json_ptr;
               return unexpected(pe);
            }

            if (pe) {
               return unexpected(pe);
            }

            if (dist.distribution == "elements") {
               if (dist.range.size() == 0) {
                  return unexpected(error_ctx{0, error_code::invalid_distribution_elements});
               }
               std::vector<basic> elements{};
               std::visit(
                  [&](auto&& param_ptr) {
                     for (auto&& json : dist.range) {
                        auto elem = *param_ptr;
                        pe = read_json(elem, json.str);
                        if (pe) {
                           return;
                        }
                        elements.emplace_back(elem);
                     }
                  },
                  result.param_ptr);
               if (pe) {
                  return unexpected(pe);
               }
               result.gen = [this, dist = std::uniform_int_distribution<std::size_t>(0, dist.range.size() - 1),
                             elements = std::move(elements)]() mutable {
                  std::size_t element_index = dist(this->engine);
                  return elements[element_index];
               };
            }
            else if (dist.distribution == "linspace") {
               if (dist.range.size() != 3) {
                  return unexpected(error_ctx{
                     0, error_code::invalid_distribution_elements}); // distribution's range must have 3 elements
               }

               double start{};
               double stop{};

               if (auto ec = read_json(start, dist.range[0].str)) {
                  return unexpected(ec);
               }
               if (auto ec = read_json(stop, dist.range[2].str)) {
                  return unexpected(ec);
               }

               if (!draw_uniformly(result, start, stop)) {
                  return unexpected(error_ctx{0, error_code::invalid_distribution_elements});
               }
            }
            else if (dist.distribution == "uniform") {
               if (dist.range.size() != 2) {
                  return unexpected(error_ctx{
                     0, error_code::invalid_distribution_elements}); // distribution's range must have 3 elements
               }

               double start{};
               double stop{};

               if (auto ec = read_json(start, dist.range[0].str)) {
                  return unexpected(ec);
               }
               if (auto ec = read_json(stop, dist.range[1].str)) {
                  return unexpected(ec);
               }

               if (!draw_uniformly(result, start, stop)) {
                  return unexpected(error_ctx{0, error_code::invalid_distribution_elements});
               }
            }
            else if (dist.distribution == "normal") {
               if (dist.range.size() != 2) {
                  return unexpected(error_ctx{
                     0, error_code::invalid_distribution_elements}); // distribution's range must have 3 elements
               }

               double mean{};
               double std_dev{};

               if (auto ec = read_json(mean, dist.range[0].str)) {
                  return unexpected(ec);
               }
               if (auto ec = read_json(std_dev, dist.range[1].str)) {
                  return unexpected(ec);
               }
               if (!(std_dev > 0.0)) {
                  return unexpected(error_ctx{0, error_code::invalid_distribution_elements});
               }

               result.gen = [this, dist = std::normal_distribution<double>(mean, std_dev)]() mutable {
                  return dist(this->engine);
               };
            }
            else {
               return unexpected(error_ctx{0, error_code::unknown_distribution});
            }

            return result;
         }
      };
   }
}
