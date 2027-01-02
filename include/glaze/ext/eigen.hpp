// Glaze Library
// For the license information refer to glaze.hpp

#pragma once

#if __has_include(<Eigen/Core>)
#include <Eigen/Core>
#else
static_assert(false, "Eigen must be included to use glaze/ext/eigen.hpp");
#endif

#include <span>

#include "glaze/api/std/array.hpp"
#include "glaze/beve/read.hpp"
#include "glaze/beve/write.hpp"
#include "glaze/cbor/read.hpp"
#include "glaze/cbor/write.hpp"
#include "glaze/core/common.hpp"
#include "glaze/core/meta.hpp"
#include "glaze/json/json_ptr.hpp"
#include "glaze/json/read.hpp"
#include "glaze/json/write.hpp"

namespace glz
{
   namespace eigen_detail
   {
      // Validates the [rows, cols] header of a dynamic matrix against what the matrix can
      // actually store, before it is handed to resize().
      //
      // A negative extent is not a dimension, and Eigen's resize() has no defined behavior for
      // one. Worse, two negatives multiply back to a positive size(), so a header like [-2, -3]
      // would otherwise produce a 6-element data span over a matrix that holds nothing.
      //
      // A dynamic matrix with a fixed maximum (Matrix<T, -1, -1, 0, MaxRows, MaxCols>) carries
      // MaxRows * MaxCols scalars of inline storage, and its resize() only records the new
      // extents in that fixed buffer -- it cannot grow. size() therefore reports the wire
      // product rather than the capacity, so nothing downstream would catch a header that
      // exceeds the buffer. Reject it here, mirroring the fixed-extent check in from<CBOR, T>.
      template <class T>
      [[nodiscard]] GLZ_ALWAYS_INLINE bool invalid_extents(const std::array<Eigen::Index, 2>& extents,
                                                           is_context auto& ctx) noexcept
      {
         if (extents[0] < 0 || extents[1] < 0) [[unlikely]] {
            ctx.error = error_code::syntax_error;
            return true;
         }
         if constexpr (T::MaxRowsAtCompileTime >= 0) {
            if (extents[0] > T::MaxRowsAtCompileTime) [[unlikely]] {
               ctx.error = error_code::exceeded_static_array_size;
               return true;
            }
         }
         if constexpr (T::MaxColsAtCompileTime >= 0) {
            if (extents[1] > T::MaxColsAtCompileTime) [[unlikely]] {
               ctx.error = error_code::exceeded_static_array_size;
               return true;
            }
         }
         return false;
      }
   }

   template <matrix_t T>
      requires(T::RowsAtCompileTime >= 0 && T::ColsAtCompileTime >= 0)
   struct from<BEVE, T>
   {
      template <auto Opts>
      static void op(auto& value, is_context auto&& ctx, auto&& it, auto end)
      {
         ++it;
         if (it >= end) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }
         constexpr uint8_t layout = uint8_t(!T::IsRowMajor);
         if (uint8_t(*it) != layout) {
            ctx.error = error_code::syntax_error;
         }
         ++it;
         std::array<Eigen::Index, 2> extents;
         parse<BEVE>::op<Opts>(extents, ctx, it, end);

         std::span<typename T::Scalar, T::RowsAtCompileTime * T::ColsAtCompileTime> view(value.data(), value.size());
         parse<BEVE>::op<Opts>(view, ctx, it, end);
      }
   };

   // A dynamic matrix in both rows and columns
   template <matrix_t T>
      requires(T::RowsAtCompileTime < 0 && T::ColsAtCompileTime < 0)
   struct from<BEVE, T>
   {
      template <auto Opts>
      static void op(auto& value, is_context auto&& ctx, auto&& it, auto end)
      {
         ++it;
         if (it >= end) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }
         constexpr uint8_t layout = uint8_t(!T::IsRowMajor);
         if (uint8_t(*it) != layout) {
            ctx.error = error_code::syntax_error;
            return;
         }
         ++it;
         std::array<Eigen::Index, 2> extents{};
         parse<BEVE>::op<Opts>(extents, ctx, it, end);
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }
         if (eigen_detail::invalid_extents<T>(extents, ctx)) [[unlikely]] {
            return;
         }

         value.resize(extents[0], extents[1]);
         // The extents were validated against the matrix's storage above, so size the data
         // span from size() rather than the wire product, matching from<CBOR, T>.
         std::span<typename T::Scalar> view(value.data(), static_cast<size_t>(value.size()));
         parse<BEVE>::op<Opts>(view, ctx, it, end);
      }
   };

   template <matrix_t T>
      requires(T::RowsAtCompileTime >= 0 && T::ColsAtCompileTime >= 0)
   struct to<BEVE, T>
   {
      template <auto Opts>
      static void op(auto&& value, is_context auto&& ctx, auto&&... args)
      {
         constexpr uint8_t matrix = 0b00010'000;
         constexpr uint8_t tag = tag::extensions | matrix;
         dump_type(ctx, tag, args...);
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }

         constexpr uint8_t layout = uint8_t(!T::IsRowMajor);
         dump_type(ctx, layout, args...);
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }

         std::array<Eigen::Index, 2> extents{T::RowsAtCompileTime, T::ColsAtCompileTime};
         serialize<BEVE>::op<Opts>(extents, ctx, args...);

         std::span<const typename T::Scalar, T::RowsAtCompileTime * T::ColsAtCompileTime> view(value.data(),
                                                                                               value.size());
         serialize<BEVE>::op<Opts>(view, ctx, args...);
      }
   };

   // A dynamic matrix in both rows and columns
   template <matrix_t T>
      requires(T::RowsAtCompileTime < 0 && T::ColsAtCompileTime < 0)
   struct to<BEVE, T>
   {
      template <auto Opts>
      static void op(auto&& value, is_context auto&& ctx, auto&&... args)
      {
         constexpr uint8_t matrix = 0b00010'000;
         constexpr uint8_t tag = tag::extensions | matrix;
         dump_type(ctx, tag, args...);
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }

         constexpr uint8_t layout = uint8_t(!T::IsRowMajor);
         dump_type(ctx, layout, args...);
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }

         std::array<Eigen::Index, 2> extents{value.rows(), value.cols()};
         serialize<BEVE>::op<Opts>(extents, ctx, args...);

         std::span<const typename T::Scalar> view(value.data(), extents[0] * extents[1]);
         serialize<BEVE>::op<Opts>(view, ctx, args...);
      }
   };

   // CBOR Eigen support (matrices and vectors)
   // Uses RFC 8746 multi-dimensional array tags:
   //   Tag 40: row-major order
   //   Tag 1040: column-major order (Eigen default)
   // Format: tag([[rows, cols], typed_array])
   template <eigen_t T>
   struct to<CBOR, T>
   {
      template <auto Opts>
      static void op(auto&& value, is_context auto&& ctx, auto&& b, auto& ix)
      {
         using Scalar = typename std::remove_cvref_t<T>::Scalar;
         using EigenType = std::remove_cvref_t<T>;

         // Write tag: 40 for row-major, 1040 for column-major
         constexpr uint64_t tag =
            EigenType::IsRowMajor ? cbor::semantic_tag::multi_dim_array : cbor::semantic_tag::multi_dim_array_col_major;
         cbor_detail::encode_arg(cbor::major::tag, tag, b, ix);

         // Write 2-element array: [dimensions, data]
         cbor_detail::encode_arg(cbor::major::array, 2, b, ix);

         // Write dimensions as array [rows, cols]
         cbor_detail::encode_arg(cbor::major::array, 2, b, ix);
         cbor_detail::encode_arg(cbor::major::uint, static_cast<uint64_t>(value.rows()), b, ix);
         cbor_detail::encode_arg(cbor::major::uint, static_cast<uint64_t>(value.cols()), b, ix);

         // Write data as typed array
         std::span<const Scalar> view(value.data(), value.size());
         serialize<CBOR>::op<Opts>(view, ctx, b, ix);
      }
   };

   // CBOR Eigen read (matrices and vectors)
   // Parses RFC 8746 multi-dimensional array format:
   //   Tag 40 or 1040 followed by [[dimensions], typed_array]
   template <eigen_t T>
   struct from<CBOR, T>
   {
      template <auto Opts>
      static void op(auto& value, is_context auto&& ctx, auto&& it, auto end)
      {
         using Scalar = typename std::remove_cvref_t<T>::Scalar;
         using EigenType = std::remove_cvref_t<T>;

         if (it >= end) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }

         // Read and verify tag (40 = row-major, 1040 = column-major)
         uint8_t initial;
         std::memcpy(&initial, it, 1);
         if (cbor::get_major_type(initial) != cbor::major::tag) [[unlikely]] {
            ctx.error = error_code::syntax_error;
            return;
         }
         ++it;
         const uint64_t tag = cbor_detail::decode_arg(ctx, it, end, cbor::get_additional_info(initial));
         if (bool(ctx.error)) [[unlikely]]
            return;

         // Verify tag matches expected layout
         constexpr uint64_t expected_tag =
            EigenType::IsRowMajor ? cbor::semantic_tag::multi_dim_array : cbor::semantic_tag::multi_dim_array_col_major;
         if (tag != expected_tag) [[unlikely]] {
            ctx.error = error_code::syntax_error;
            return;
         }

         // Read outer array header (expect 2 elements: [dimensions, data])
         if (it >= end) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }
         std::memcpy(&initial, it, 1);
         if (cbor::get_major_type(initial) != cbor::major::array) [[unlikely]] {
            ctx.error = error_code::syntax_error;
            return;
         }
         ++it;
         const auto outer_size = cbor_detail::decode_arg(ctx, it, end, cbor::get_additional_info(initial));
         if (bool(ctx.error)) [[unlikely]]
            return;
         if (outer_size != 2) [[unlikely]] {
            ctx.error = error_code::syntax_error;
            return;
         }

         // Read dimensions array [rows, cols]
         if (it >= end) [[unlikely]] {
            ctx.error = error_code::unexpected_end;
            return;
         }
         std::memcpy(&initial, it, 1);
         if (cbor::get_major_type(initial) != cbor::major::array) [[unlikely]] {
            ctx.error = error_code::syntax_error;
            return;
         }
         ++it;
         const auto dims_size = cbor_detail::decode_arg(ctx, it, end, cbor::get_additional_info(initial));
         if (bool(ctx.error)) [[unlikely]]
            return;
         if (dims_size != 2) [[unlikely]] {
            ctx.error = error_code::syntax_error;
            return;
         }

         // Read rows
         std::memcpy(&initial, it, 1);
         ++it;
         const auto rows = cbor_detail::decode_arg(ctx, it, end, cbor::get_additional_info(initial));
         if (bool(ctx.error)) [[unlikely]]
            return;

         // Read cols
         std::memcpy(&initial, it, 1);
         ++it;
         const auto cols = cbor_detail::decode_arg(ctx, it, end, cbor::get_additional_info(initial));
         if (bool(ctx.error)) [[unlikely]]
            return;

         // Resize dynamic matrices to the wire dimensions. A fixed-size matrix has exactly
         // RowsAtCompileTime * ColsAtCompileTime scalars of storage, so a larger wire dimension
         // would make the typed-array read below write past that fixed buffer; require the wire
         // dimensions to match the compile-time extents.
         if constexpr (EigenType::RowsAtCompileTime < 0 || EigenType::ColsAtCompileTime < 0) {
            value.resize(static_cast<Eigen::Index>(rows), static_cast<Eigen::Index>(cols));
         }
         else {
            if (static_cast<Eigen::Index>(rows) != value.rows() || static_cast<Eigen::Index>(cols) != value.cols())
               [[unlikely]] {
               ctx.error = error_code::syntax_error;
               return;
            }
         }

         // Read data as typed array, bounded by the matrix's own storage
         std::span<Scalar> view(value.data(), static_cast<size_t>(value.size()));
         parse<CBOR>::op<Opts>(view, ctx, it, end);
      }
   };

   template <matrix_t T>
      requires(T::RowsAtCompileTime >= 0 && T::ColsAtCompileTime >= 0)
   struct from<JSON, T>
   {
      template <auto Opts>
      static void op(auto& value, is_context auto&& ctx, auto&& it, auto end)
      {
         std::span<typename T::Scalar, T::RowsAtCompileTime * T::ColsAtCompileTime> view(value.data(), value.size());
         parse<JSON>::op<Opts>(view, ctx, it, end);
      }
   };

   template <matrix_t T>
      requires(T::RowsAtCompileTime >= 0 && T::ColsAtCompileTime >= 0)
   struct to<JSON, T>
   {
      template <auto Opts>
      static void op(auto&& value, is_context auto&& ctx, auto&& b, auto& ix)
      {
         std::span<const typename T::Scalar, T::RowsAtCompileTime * T::ColsAtCompileTime> view(value.data(),
                                                                                               value.size());
         using Value = std::remove_cvref_t<decltype(value)>;
         to<JSON, Value>::template op<Opts>(view, ctx, b, ix);
      }
   };

   // A dynamic matrix in both rows and columns
   template <matrix_t T>
      requires(T::RowsAtCompileTime < 0 && T::ColsAtCompileTime < 0)
   struct to<JSON, T>
   {
      template <auto Opts>
      static void op(auto&& value, is_context auto&& ctx, auto&& b, auto& ix)
      {
         if (!detail::emit_char(ctx, '[', b, ix)) [[unlikely]] {
            return;
         }
         using RowColT = std::array<Eigen::Index, 2>;
         RowColT extents{value.rows(), value.cols()};
         to<JSON, RowColT>::template op<Opts>(extents, ctx, b, ix);
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }
         if (!detail::emit_char(ctx, ',', b, ix)) [[unlikely]] {
            return;
         }

         std::span<const typename T::Scalar> view(value.data(), value.size());
         using Value = std::remove_cvref_t<decltype(view)>;
         to<JSON, Value>::template op<Opts>(view, ctx, b, ix);
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }
         std::ignore = detail::emit_char(ctx, ']', b, ix);
      }
   };

   // A dynamic matrix in both rows and columns
   template <matrix_t T>
      requires(T::RowsAtCompileTime < 0 && T::ColsAtCompileTime < 0)
   struct from<JSON, T>
   {
      template <auto Opts>
      static void op(auto& value, is_context auto&& ctx, auto&& it, auto end)
      {
         if (match_invalid_end<'[', Opts>(ctx, it, end)) {
            return;
         }
         std::array<Eigen::Index, 2> extents{};
         parse<JSON>::op<Opts>(extents, ctx, it, end);
         if (bool(ctx.error)) [[unlikely]] {
            return;
         }
         if (eigen_detail::invalid_extents<T>(extents, ctx)) [[unlikely]] {
            return;
         }
         value.resize(extents[0], extents[1]);
         if constexpr (not Opts.null_terminated) {
            if (it == end) [[unlikely]] {
               ctx.error = error_code::unexpected_end;
               return;
            }
         }
         if (*it == ',') {
            // we have data
            ++it;
            if constexpr (not Opts.null_terminated) {
               if (it == end) [[unlikely]] {
                  ctx.error = error_code::unexpected_end;
                  return;
               }
            }
            // The extents were validated against the matrix's storage above, so size the data
            // span from size() rather than the wire product, matching from<CBOR, T>.
            std::span<typename T::Scalar> view(value.data(), static_cast<size_t>(value.size()));
            parse<JSON>::op<Opts>(view, ctx, it, end);
            if (bool(ctx.error)) [[unlikely]] {
               return;
            }
            if constexpr (not Opts.null_terminated) {
               if (it == end) [[unlikely]] {
                  ctx.error = error_code::unexpected_end;
                  return;
               }
            }
         }
         match<']'>(ctx, it);
      }
   };

   // Options only selects alignment, so it affects neither the coefficient layout nor the size
   template <typename Scalar, int Dim, int Mode, int Options>
   struct from<JSON, Eigen::Transform<Scalar, Dim, Mode, Options>>
   {
      template <auto Opts>
      static void op(auto& value, is_context auto&& ctx, auto&& it, auto end)
      {
         constexpr auto size = Mode == Eigen::TransformTraits::AffineCompact ? (Dim + 1) * Dim : (Dim + 1) * (Dim + 1);
         std::span<Scalar, size> view(value.data(), size);
         parse<JSON>::op<Opts>(view, ctx, it, end);
      }
   };

   template <typename Scalar, int Dim, int Mode, int Options>
   struct to<JSON, Eigen::Transform<Scalar, Dim, Mode, Options>>
   {
      template <auto Opts>
      static void op(auto&& value, is_context auto&& ctx, auto&& b, auto& ix)
      {
         constexpr auto size = Mode == Eigen::TransformTraits::AffineCompact ? (Dim + 1) * Dim : (Dim + 1) * (Dim + 1);
         std::span<const Scalar, size> view(value.data(), size);
         using Value = std::remove_cvref_t<decltype(value)>;
         to<JSON, Value>::template op<Opts>(view, ctx, b, ix);
      }
   };
}

namespace glz::detail
{
   // Characters needed to spell n in decimal, counting a leading '-'.
   // Negating through long long keeps the most negative int representable.
   consteval size_t eigen_int_length(int n)
   {
      size_t count = (n < 0) ? 2 : 1;
      for (long long magnitude = (n < 0) ? -static_cast<long long>(n) : n; magnitude >= 10; magnitude /= 10) {
         ++count;
      }
      return count;
   }

   // Decimal spelling of an Eigen template parameter. glz::num_to_string only handles unsigned
   // values, and Eigen::Dynamic is -1, so dynamic extents need a signed spelling.
   template <int N>
   inline constexpr auto eigen_int_chars = [] {
      std::array<char, eigen_int_length(N) + 1> buffer{};
      size_t i = buffer.size() - 1;
      buffer[i] = '\0';
      long long magnitude = (N < 0) ? -static_cast<long long>(N) : N;
      do {
         buffer[--i] = char('0' + (magnitude % 10));
         magnitude /= 10;
      } while (magnitude);
      if constexpr (N < 0) {
         buffer[--i] = '-';
      }
      return buffer;
   }();

   template <int N>
   inline constexpr std::string_view eigen_int_v{eigen_int_chars<N>.data(), eigen_int_chars<N>.size() - 1};

   // Eigen::Transform modes are a small closed set, so spell them the way a user writes them.
   template <int Mode>
   inline constexpr std::string_view eigen_transform_mode_v = [] {
      if constexpr (Mode == Eigen::TransformTraits::Isometry) {
         return std::string_view{"Eigen::Isometry"};
      }
      else if constexpr (Mode == Eigen::TransformTraits::Affine) {
         return std::string_view{"Eigen::Affine"};
      }
      else if constexpr (Mode == Eigen::TransformTraits::AffineCompact) {
         return std::string_view{"Eigen::AffineCompact"};
      }
      else if constexpr (Mode == Eigen::TransformTraits::Projective) {
         return std::string_view{"Eigen::Projective"};
      }
      else {
         return eigen_int_v<Mode>;
      }
   }();
}

// Names for the Eigen types this extension serializes: Matrix, Array, Transform, and the Map and Ref
// views (with the stride types that appear inside their names). Without a name, glz::name_v falls
// back to a compiler-specific spelling, so JSON schema $defs keys (and glz::api type hashes) differ
// between compilers for the same type. Each name mirrors how the type is written in C++: the
// trailing template parameters are elided when they are Eigen's defaults, and written out in full
// otherwise so that distinct types never share a name.

template <class Scalar, int Rows, int Cols, int Options, int MaxRows, int MaxCols>
struct glz::meta<Eigen::Matrix<Scalar, Rows, Cols, Options, MaxRows, MaxCols>>
{
   static constexpr std::string_view name = [] {
      if constexpr (std::same_as<Eigen::Matrix<Scalar, Rows, Cols, Options, MaxRows, MaxCols>,
                                 Eigen::Matrix<Scalar, Rows, Cols>>) {
         return join_v<chars<"Eigen::Matrix<">, name_v<Scalar>, chars<",">, //
                       detail::eigen_int_v<Rows>, chars<",">, //
                       detail::eigen_int_v<Cols>, chars<">">>;
      }
      else {
         return join_v<chars<"Eigen::Matrix<">, name_v<Scalar>, chars<",">, //
                       detail::eigen_int_v<Rows>, chars<",">, //
                       detail::eigen_int_v<Cols>, chars<",">, //
                       detail::eigen_int_v<Options>, chars<",">, //
                       detail::eigen_int_v<MaxRows>, chars<",">, //
                       detail::eigen_int_v<MaxCols>, chars<">">>;
      }
   }();
};

template <class Scalar, int Rows, int Cols, int Options, int MaxRows, int MaxCols>
struct glz::meta<Eigen::Array<Scalar, Rows, Cols, Options, MaxRows, MaxCols>>
{
   static constexpr std::string_view name = [] {
      if constexpr (std::same_as<Eigen::Array<Scalar, Rows, Cols, Options, MaxRows, MaxCols>,
                                 Eigen::Array<Scalar, Rows, Cols>>) {
         return join_v<chars<"Eigen::Array<">, name_v<Scalar>, chars<",">, //
                       detail::eigen_int_v<Rows>, chars<",">, //
                       detail::eigen_int_v<Cols>, chars<">">>;
      }
      else {
         return join_v<chars<"Eigen::Array<">, name_v<Scalar>, chars<",">, //
                       detail::eigen_int_v<Rows>, chars<",">, //
                       detail::eigen_int_v<Cols>, chars<",">, //
                       detail::eigen_int_v<Options>, chars<",">, //
                       detail::eigen_int_v<MaxRows>, chars<",">, //
                       detail::eigen_int_v<MaxCols>, chars<">">>;
      }
   }();
};

template <class Scalar, int Dim, int Mode, int Options>
struct glz::meta<Eigen::Transform<Scalar, Dim, Mode, Options>>
{
   static constexpr std::string_view name = [] {
      if constexpr (std::same_as<Eigen::Transform<Scalar, Dim, Mode, Options>, Eigen::Transform<Scalar, Dim, Mode>>) {
         return join_v<chars<"Eigen::Transform<">, name_v<Scalar>, chars<",">, //
                       detail::eigen_int_v<Dim>, chars<",">, //
                       detail::eigen_transform_mode_v<Mode>, chars<">">>;
      }
      else {
         return join_v<chars<"Eigen::Transform<">, name_v<Scalar>, chars<",">, //
                       detail::eigen_int_v<Dim>, chars<",">, //
                       detail::eigen_transform_mode_v<Mode>, chars<",">, //
                       detail::eigen_int_v<Options>, chars<">">>;
      }
   }();
};

// Eigen::InnerStride and Eigen::OuterStride derive from Eigen::Stride rather than aliasing it,
// so each needs its own name. They only appear within an Eigen::Ref name.
template <int Outer, int Inner>
struct glz::meta<Eigen::Stride<Outer, Inner>>
{
   static constexpr std::string_view name = join_v<chars<"Eigen::Stride<">, detail::eigen_int_v<Outer>, chars<",">, //
                                                   detail::eigen_int_v<Inner>, chars<">">>;
};

template <int Value>
struct glz::meta<Eigen::InnerStride<Value>>
{
   static constexpr std::string_view name =
      join_v<chars<"Eigen::InnerStride<">, detail::eigen_int_v<Value>, chars<">">>;
};

template <int Value>
struct glz::meta<Eigen::OuterStride<Value>>
{
   static constexpr std::string_view name =
      join_v<chars<"Eigen::OuterStride<">, detail::eigen_int_v<Value>, chars<">">>;
};

template <class PlainObjectType, int MapOptions, class StrideType>
struct glz::meta<Eigen::Map<PlainObjectType, MapOptions, StrideType>>
{
   static constexpr std::string_view name = [] {
      if constexpr (std::same_as<Eigen::Map<PlainObjectType, MapOptions, StrideType>, Eigen::Map<PlainObjectType>>) {
         return join_v<chars<"Eigen::Map<">, name_v<PlainObjectType>, chars<">">>;
      }
      else {
         return join_v<chars<"Eigen::Map<">, name_v<PlainObjectType>, chars<",">, //
                       detail::eigen_int_v<MapOptions>, chars<",">, //
                       name_v<StrideType>, chars<">">>;
      }
   }();
};

template <class PlainObjectType, int Options, class StrideType>
struct glz::meta<Eigen::Ref<PlainObjectType, Options, StrideType>>
{
   static constexpr std::string_view name = [] {
      if constexpr (std::same_as<Eigen::Ref<PlainObjectType, Options, StrideType>, Eigen::Ref<PlainObjectType>>) {
         return join_v<chars<"Eigen::Ref<">, name_v<PlainObjectType>, chars<">">>;
      }
      else {
         return join_v<chars<"Eigen::Ref<">, name_v<PlainObjectType>, chars<",">, //
                       detail::eigen_int_v<Options>, chars<",">, //
                       name_v<StrideType>, chars<">">>;
      }
   }();
};

// Register Eigen types as having specified Glaze serialization
// This prevents P2996 automatic reflection from creating ambiguous specializations
template <typename Scalar, int Rows, int Cols, int Options, int MaxRows, int MaxCols>
struct glz::specified<Eigen::Matrix<Scalar, Rows, Cols, Options, MaxRows, MaxCols>> : std::true_type
{};

template <typename Scalar, int Rows, int Cols, int Options, int MaxRows, int MaxCols>
struct glz::specified<Eigen::Array<Scalar, Rows, Cols, Options, MaxRows, MaxCols>> : std::true_type
{};

template <typename Scalar, int Dim, int Mode, int Options>
struct glz::specified<Eigen::Transform<Scalar, Dim, Mode, Options>> : std::true_type
{};

template <typename PlainObjectType, int MapOptions, typename StrideType>
struct glz::specified<Eigen::Map<PlainObjectType, MapOptions, StrideType>> : std::true_type
{};

template <typename PlainObjectType, int Options, typename StrideType>
struct glz::specified<Eigen::Ref<PlainObjectType, Options, StrideType>> : std::true_type
{};
