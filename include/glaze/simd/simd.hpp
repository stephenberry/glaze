// Glaze Library
// For the license information refer to glaze.hpp

#pragma once

#if !defined(GLZ_DISABLE_SIMD)
#if defined(__x86_64__) || defined(_M_X64)
// Clang's <immintrin.h> pulls in every x86 intrinsic header, including all of the
// AVX-512 families, which costs roughly a second of parse time per TU even when the
// translation unit only targets baseline x86-64 (SSE2). Use the narrow headers when
// no wider feature is enabled. GCC forbids including the AVX headers directly, so
// wider targets keep <immintrin.h>.
#if defined(_MSC_VER)
#include <intrin.h>
#elif defined(__AVX2__) || defined(__AVX512BW__) || defined(__AVX__)
#include <immintrin.h>
#else
#include <emmintrin.h>
#if defined(__SSE4_1__)
#include <smmintrin.h>
#elif defined(__SSSE3__)
#include <tmmintrin.h>
#endif
#endif
#define GLZ_USE_SSE2
// SSSE3 adds _mm_shuffle_epi8 and _mm_alignr_epi8, which byte-granular table lookups need.
// MSVC has no __SSSE3__ macro; anything targeting AVX implies SSSE3 there.
#if defined(__SSSE3__) || (defined(_MSC_VER) && defined(__AVX__))
#define GLZ_USE_SSSE3
#endif
#if defined(__AVX2__)
#define GLZ_USE_AVX2
#endif
// AVX-512BW supplies the byte-granular shuffle and saturating subtract at 512 bits.
//
// The _MSC_VER arm is for MSVC, which reports AVX-512 only as __AVX512F__. clang-cl also defines
// _MSC_VER but does define __AVX512BW__, so it must not take that arm: __AVX512F__ does not imply
// __AVX512BW__, and /clang:-mavx512f would otherwise select _mm512_shuffle_epi8 without the feature
// and fail to compile. The SSSE3 fallback above needs no such guard, because __AVX__ does imply
// __SSSE3__.
//
// Covered by the simd-backends workflow, which runs the UTF-8 suite under Intel SDE.
#if defined(__AVX512BW__) || (defined(_MSC_VER) && !defined(__clang__) && defined(__AVX512F__))
#define GLZ_USE_AVX512BW
#endif
#elif defined(__aarch64__) || defined(_M_ARM64) || defined(__ARM_NEON)
#include <arm_neon.h>
#define GLZ_USE_NEON
// vqtbl1q_u8 (a full 16 byte table lookup) is AArch64 only; 32 bit NEON has no equivalent.
#if defined(__aarch64__) || defined(_M_ARM64)
#define GLZ_USE_NEON64
#endif
#elif defined(__wasm_simd128__)
#include <wasm_simd128.h>
#define GLZ_USE_WASM_SIMD128
#endif
#endif
