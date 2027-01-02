// Glaze Library
// For the license information refer to glaze.hpp

#pragma once

#include <array>
#include <cctype>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "glaze/core/common.hpp"
#include "glaze/util/parse.hpp"
#include "glaze/yaml/opts.hpp"

namespace glz::yaml
{
   // Resolving an alias re-parses its anchor's text, so a read charges every replay against a
   // budget of replayed source bytes: the larger of default_max_alias_expansion_factor (in
   // yaml/opts.hpp; a read can change it with the max_alias_expansion_factor option) times the
   // input, and this floor. What the budget buys is measured, not assumed: a replayed byte
   // materializes up to about 17 bytes of nodes (a run of one-digit numbers in glz::generic) and
   // costs up to about 75 ns at -O2.
   //
   // The floor is what small inputs read against, and small inputs are where the exponential shape
   // lives: 323 bytes of nine anchors, each referencing the previous one nine times, expand to
   // hundreds of millions of nodes. At 2 MiB the floor caps any such input at about 35 MB and a
   // quarter of a second, while staying far above what a hand-written document replays.
   inline constexpr size_t min_alias_expansion_bytes = 2 << 20;

   // The charge for each replay on top of its bytes. Every replay materializes at least one node
   // and pays the reader's dispatch however short the anchor's text is, so a chain of aliases to a
   // one-byte scalar costs far more per byte than its text suggests: charged by bytes alone, that
   // shape reached 116 MB and 0.7 s inside the budget; with this charge it stops at 7 MB.
   inline constexpr size_t alias_replay_overhead = 16;

   // How many times over the input a read may materialize complex-key text, and the floor it
   // reads against. A mapping key that is not a scalar is stored by its JSON form, and JSON
   // escaping is multiplicative under nesting: every level that carries the previous one as its
   // key doubles that level's backslashes, so each `? ` in `? ? ? ...` doubles the key while
   // adding two bytes to the input. 52 bytes of input reach a 134 MB key, 72 bytes reach more
   // memory than a machine has, and nothing about the shape looks unusual on the way down --
   // nesting is linear in the input, so the recursion guard is no help: by its 84-level limit the
   // key would be 2^84 bytes.
   // Bounding materialized bytes is what the memory and the time both track. A complex key's JSON
   // form is comparable to the YAML that produced it, so any multiple of the document stops growth
   // that does not track the document at all, and the floor is what ordinary documents actually
   // read against.
   inline constexpr size_t max_key_expansion_factor = 64;
   inline constexpr size_t min_key_expansion_bytes = 8 << 20;

   // How deeply a YAML document may nest. Lower than the shared `max_recursive_depth_limit`
   // because the cap is a stack budget rather than a statement about documents, and a YAML level
   // is not a JSON level: a generic value routes through the variant reader, which speculatively
   // parses an alternative before committing to it, so one level of nesting is a chain of large
   // frames (variant op -> block-mapping probe -> map op -> value) instead of a single small one.
   // Measured on the generic reader, a block-mapping level costs ~6x what a JSON one does, which
   // put 256 levels past an 8 MB stack in an unoptimized sanitizer build -- the depth guard
   // reported the limit, but only after the stack was already gone. This cap keeps the deepest
   // accepted YAML document inside roughly the same stack that the shared cap buys JSON, and it
   // stays far above what real documents nest.
   //
   // As in JSON, every sequence and mapping is a level and a scalar is not, so a document of exactly
   // this many nested collections parses whatever sits at the bottom. An anchor or tag that the
   // variant reader has to re-dispatch past, and each alias replay, costs a level as well.
   inline constexpr size_t max_yaml_recursive_depth = 64;

   // How far ahead a probe may look while deciding whether the text at a position is an implicit
   // mapping key, that is, whether a ':' separator follows it. YAML 1.2.2 bounds this for exactly
   // the same reason these probes need it bounded: "To limit the amount of lookahead required, the
   // ':' indicator must appear at most 1024 Unicode characters beyond the start of the key"
   // (7.4.2, 8.2.2). Unbounded, each probe is O(line), and the block reader runs one per entry per
   // nesting level, so a document written as one very long line parses in quadratic time -- 220 KB
   // on a single line spent 300 million bytes of scanning inside one of these probes alone.
   //
   // Counted in bytes rather than characters so the scan needs no UTF-8 decoding. A conforming
   // 1024-character key is at most 4096 bytes wide, which puts its ':' at offset 4096, so the
   // budget has to reach that byte -- hence the + 1, and hence nothing the spec permits is cut
   // short. Beyond it a ':' no longer reads as a mapping separator, so a document that puts one
   // there, which the spec does not allow, reads as the plain scalar the line now is.
   inline constexpr size_t max_implicit_key_lookahead = 4 * 1024 + 1;

   // End position for an implicit-key probe: `end`, or `max_implicit_key_lookahead` bytes past
   // `it`, whichever comes first. Returned as an iterator of `it`'s own type so a scan can swap it
   // in for `end` in its loop conditions unchanged. A scan must still test the real `end` where it
   // asks "is there a character after this one" -- the returned position is only a scan bound, and
   // dereferencing it is safe whenever it differs from `end`.
   template <class It, class End>
   inline It implicit_key_scan_end(It it, End end)
   {
      const size_t remaining = size_t(end - it);
      return it + (remaining < max_implicit_key_lookahead ? remaining : max_implicit_key_lookahead);
   }

   // YAML-specific context extending the base context
   // Adds indent tracking needed for block-style parsing
   struct yaml_context : context
   {
      // Indent stack for block-style parsing.
      // Empty stack == top level (equivalent to indent of -1).
      // back() gives the current block indent level.
      std::vector<int16_t> indent_stack = [] {
         std::vector<int16_t> v;
         v.reserve(max_yaml_recursive_depth);
         return v;
      }();

      int32_t current_indent() const noexcept { return indent_stack.empty() ? int32_t(-1) : indent_stack.back(); }

      bool push_indent(int32_t indent) noexcept
      {
         if (indent_stack.size() >= max_yaml_recursive_depth) [[unlikely]] {
            error = error_code::exceeded_max_recursive_depth;
            return false;
         }
         indent_stack.push_back(static_cast<int16_t>(indent));
         return true;
      }

      void pop_indent() noexcept
      {
         if (!indent_stack.empty()) {
            indent_stack.pop_back();
         }
      }

      // Anchor/alias support: maps anchor name -> source span
      struct anchor_span
      {
         const char* begin{};
         const char* end{};
         int32_t base_indent{};
      };

      struct transparent_string_hash
      {
         using is_transparent = void;

         size_t operator()(std::string_view key) const noexcept { return std::hash<std::string_view>{}(key); }
      };

      struct transparent_string_equal
      {
         using is_transparent = void;

         bool operator()(std::string_view lhs, std::string_view rhs) const noexcept { return lhs == rhs; }
      };

      std::unordered_map<std::string, anchor_span, transparent_string_hash, transparent_string_equal> anchors{};

      // Anchor spans an alias is currently replaying, innermost last. An anchor is invisible to
      // itself while it expands: a mapping key's anchor is registered over the key text before
      // that text is parsed, so the span can hold an alias back to the name being defined, and
      // replaying it would expand forever. Spans point into the input buffer, which outlives the
      // read, so they stay valid even though `anchors` itself is replaced during speculation.
      std::vector<std::pair<const char*, const char*>> active_alias_spans{};

      bool alias_span_is_replaying(const char* begin, const char* end) const noexcept
      {
         for (const auto& [b, e] : active_alias_spans) {
            if (b == begin && e == end) return true;
         }
         return false;
      }

      // Source bytes an alias may still replay. Resolving one re-parses the anchor's text, so
      // anchors that each reference the previous one several times expand exponentially without
      // nesting: eight levels of eightfold reuse turn 348 bytes of input into gigabytes of nodes,
      // and neither the depth guard nor the indent stack sees anything unusual. The bound is on
      // total replayed bytes rather than on how often a name is reused or how deeply anchors
      // nest, because replayed bytes are what the time and the memory both track.
      // Seeded per read from the input; 0 means unbudgeted (a nested or hand-rolled parse).
      size_t alias_expansion_budget = 0;

      // Charge `bytes` of alias replay. Returns false once the budget is spent, at which point
      // the caller must stop expanding. A spent budget latches at 1 rather than reaching 0,
      // which would read as "unbudgeted" and hand the document a fresh allowance.
      [[nodiscard]] bool charge_alias_expansion(size_t bytes) noexcept
      {
         if (alias_expansion_budget == 0) {
            return true; // unbudgeted
         }
         bytes += alias_replay_overhead;
         if (bytes >= alias_expansion_budget) {
            alias_expansion_budget = 1; // latch: spent, and still not "unbudgeted"
            return false;
         }
         alias_expansion_budget -= bytes;
         return true;
      }

      // Bytes of complex-key text this read may still materialize. Seeded per read from the
      // input; 0 means unbudgeted (a nested or hand-rolled parse), matching the alias budget.
      size_t key_expansion_budget = 0;

      // Charge `bytes` of materialized key text. Returns false once the budget is spent, at which
      // point the caller must stop and report exceeded_max_expansion. Latches at 1 rather than
      // 0, which would read as "unbudgeted" and hand the document a fresh allowance.
      [[nodiscard]] bool charge_key_expansion(const size_t bytes) noexcept
      {
         if (key_expansion_budget == 0) {
            return true; // unbudgeted
         }
         if (bytes >= key_expansion_budget) {
            key_expansion_budget = 1; // latch: spent, and still not "unbudgeted"
            return false;
         }
         key_expansion_budget -= bytes;
         return true;
      }

      // True while parsing the value payload of a "- item" block-sequence entry.
      // Used to distinguish indentless-sequence continuation from next sibling items.
      bool sequence_item_value_context = false;

      // One-shot known indent for the next block mapping. Set by the tagged-variant reader
      // when handing a custom alternative's body (which sits at the variant's own column,
      // not nested deeper) to a discover-mode reader such as the map reader. -1 == unset.
      // Consumed (and reset) by the first parse_block_mapping_loop that observes it.
      int32_t forced_block_mapping_indent = -1;

      // Column of the enclosing block-sequence '-' indicator (-1 when not inside
      // a block sequence item).  Used by plain-scalar multiline folding to decide
      // whether a continuation-line '- ' is a sibling entry (terminate) or plain
      // content (continue).
      int32_t sequence_dash_indent = -1;

      // True while parsing an explicit block mapping key ("? key").
      // Used by plain-scalar folding to terminate on explicit key/value indicators.
      bool explicit_mapping_key_context = false;

      // Enables one parse step where a same-indent "- item" is valid as the node
      // content (used for anchor before indentless sequence).
      bool allow_indentless_sequence = false;

      // Start of the YAML buffer, set by top-level parse entry.
      const char* stream_begin = nullptr;

      // What lies between a position and the start of its line: how far along the line it sits,
      // whether a tab precedes it (never legal in indentation), and whether anything other than
      // indentation does (which makes it a mid-line position rather than the start of content).
      struct line_prefix
      {
         int32_t column{};
         bool has_tab{};
         bool has_content{};
      };

      // Memo over one line of the buffer: `memo_line_begin` is a known line start, no line break
      // lies in [memo_line_begin, memo_verified_end), and the last two pointers hold where that
      // span's first tab and first non-indentation character were found (null for neither).
      // Positions rather than flags, so a query covering less of the line than an earlier one
      // still gets its own answer. All four are derived purely from the buffer, so they are safe
      // to copy into a speculative context and safe to discard with one.
      mutable const char* memo_line_begin = nullptr;
      mutable const char* memo_verified_end = nullptr;
      mutable const char* memo_first_tab = nullptr;
      mutable const char* memo_first_content = nullptr;

      // Bring the memo up to `p`, which must point into the buffer beginning at `stream_begin`.
      //
      // Block parsing needs to know where a position sits on its line often -- to judge a key's
      // visual indent, to place a sequence dash, to tell content from indentation, to reject a tab
      // used as one -- and each of those walks back to the preceding line break. That walk is
      // O(line length), paid once per entry per nesting level, so a document written as one very
      // long line costs quadratic time before any of it is parsed. Memoizing turns a query that has
      // moved forward into a walk over only the bytes parsing advanced past since the last one,
      // which makes the total linear; a query that moves backward off the memo falls back to the
      // plain walk and re-seeds it. The walk collects the tab and the content position on its way,
      // since it reads exactly the bytes they are found in.
      void memoize_line(const char* p) const noexcept
      {
         if (memo_line_begin && p >= memo_line_begin && p <= memo_verified_end) {
            return;
         }
         // A query past the memoized span only has to walk the new bytes; one before it (or with
         // no memo yet) walks all the way back.
         const bool extends = memo_line_begin && p > memo_verified_end;
         const char* const floor = extends ? memo_verified_end : stream_begin;
         const char* first_tab = nullptr;
         const char* first_content = nullptr;
         const char* q = p;
         while (q > floor) {
            const char c = *(q - 1);
            if (c == '\n' || c == '\r') break;
            --q;
            // Walking backward, the last one seen is the earliest one on the line.
            if (c == '\t')
               first_tab = q;
            else if (c != ' ')
               first_content = q;
         }
         if (extends && q == floor) {
            // The new bytes continue the memoized line, so anything it already found is earlier.
            if (memo_first_tab) first_tab = memo_first_tab;
            if (memo_first_content) first_content = memo_first_content;
         }
         else {
            memo_line_begin = q;
         }
         memo_verified_end = p;
         memo_first_tab = first_tab;
         memo_first_content = first_content;
      }

      // Start of the line containing `p` (`p` itself when there is no buffer to walk).
      const char* line_begin_of(const char* p) const noexcept
      {
         if (!stream_begin || p < stream_begin) {
            return p;
         }
         memoize_line(p);
         return memo_line_begin;
      }

      line_prefix line_prefix_before(const char* p) const noexcept
      {
         const char* const begin = line_begin_of(p);
         if (begin >= p) {
            return {};
         }
         return {int32_t(p - begin), memo_first_tab && memo_first_tab < p,
                 memo_first_content && memo_first_content < p};
      }

      // Drop the memo. Every pointer in it addresses the buffer of the read that filled it, so a
      // context reused for a second document must not carry it into one; the outermost parse calls
      // this as it takes ownership of a new buffer.
      void reset_line_memo() const noexcept
      {
         memo_line_begin = nullptr;
         memo_verified_end = nullptr;
         memo_first_tab = nullptr;
         memo_first_content = nullptr;
      }

      // Makes a buffer other than the document the stream for one nested parse, and gives the
      // document back when it goes out of scope. Line queries walk back from a position towards
      // `stream_begin`, so parsing a separate buffer under the document's stream compares pointers
      // into two unrelated arrays and can walk off the start of the one being parsed.
      class scoped_stream
      {
        public:
         scoped_stream(yaml_context& ctx, const char* begin) noexcept
            : ctx_(ctx),
              stream_begin_(ctx.stream_begin),
              memo_line_begin_(ctx.memo_line_begin),
              memo_verified_end_(ctx.memo_verified_end),
              memo_first_tab_(ctx.memo_first_tab),
              memo_first_content_(ctx.memo_first_content)
         {
            ctx.stream_begin = begin;
            ctx.reset_line_memo();
         }

         ~scoped_stream()
         {
            ctx_.stream_begin = stream_begin_;
            ctx_.memo_line_begin = memo_line_begin_;
            ctx_.memo_verified_end = memo_verified_end_;
            ctx_.memo_first_tab = memo_first_tab_;
            ctx_.memo_first_content = memo_first_content_;
         }

         scoped_stream(const scoped_stream&) = delete;
         scoped_stream& operator=(const scoped_stream&) = delete;

        private:
         yaml_context& ctx_;
         const char* stream_begin_;
         const char* memo_line_begin_;
         const char* memo_verified_end_;
         const char* memo_first_tab_;
         const char* memo_first_content_;
      };

      // Drop everything a previous read left that describes its document rather than how to read
      // one; the outermost parse calls this as it takes ownership of a new buffer. Anchors and the
      // alias spans being replayed point into the previous read's buffer, so carried over they let
      // a document resolve an alias it never defined, from bytes that may no longer exist. The rest
      // is block-parsing state that a failed read can abandon mid-flight. Containers are cleared
      // rather than replaced so a reused context keeps their storage.
      void reset_read_state() noexcept
      {
         indent_stack.clear();
         anchors.clear();
         active_alias_spans.clear();
         sequence_item_value_context = false;
         forced_block_mapping_indent = -1;
         sequence_dash_indent = -1;
         explicit_mapping_key_context = false;
         allow_indentless_sequence = false;
         reset_line_memo();
      }

      // Set when `%TAG !! ...` remaps the secondary handle away from the core schema.
      // In that case `!!foo` must not be treated as built-in core tags.
      bool secondary_tag_handle_overridden = false;

      // Create a speculative copy for tentative parsing (e.g. variant type probing).
      // Error state starts clean; all YAML state is copied so speculative paths
      // see the same context as the caller.
      yaml_context make_speculative() const
      {
         yaml_context c{};
         c.indent_stack = indent_stack;
         c.anchors = anchors;
         c.active_alias_spans = active_alias_spans;
         // Speculative work is real work: a probe that expands aliases spends the same budget,
         // and the sites that adopt a probe's anchors adopt what it spent along with them.
         c.alias_expansion_budget = alias_expansion_budget;
         // Likewise for key text: a probe that built a complex key did the work whether or not
         // its alternative is adopted, and an attempt that is never billed can be repeated free.
         c.key_expansion_budget = key_expansion_budget;
         c.sequence_item_value_context = sequence_item_value_context;
         c.sequence_dash_indent = sequence_dash_indent;
         c.explicit_mapping_key_context = explicit_mapping_key_context;
         c.allow_indentless_sequence = allow_indentless_sequence;
         c.stream_begin = stream_begin;
         // The line memo only records what the buffer says, so a probe may keep using it.
         c.memo_line_begin = memo_line_begin;
         c.memo_verified_end = memo_verified_end;
         c.memo_first_tab = memo_first_tab;
         c.memo_first_content = memo_first_content;
         c.secondary_tag_handle_overridden = secondary_tag_handle_overridden;
         // Carry the recursion depth so a speculative type-probe shares the parent's budget
         // and can't reset the stack-overflow guard partway down a deeply nested value.
         c.depth = depth;
         return c;
      }
   };
} // namespace glz::yaml

template <>
struct glz::format_context<glz::YAML>
{
   using type = glz::yaml::yaml_context;
};

namespace glz::yaml
{
   // Lookup table for characters that can start a plain scalar in flow context
   // In flow context, these are NOT allowed: [ ] { } , : # ' " | > @ ` \n \r
   inline constexpr std::array<bool, 256> can_start_plain_flow_table = [] {
      std::array<bool, 256> t{};
      // Initialize all printable ASCII to true, then disable specific chars
      for (int i = 0x20; i <= 0x7E; ++i) {
         t[i] = true;
      }
      // Also allow high bytes (UTF-8 continuation/start)
      for (int i = 0x80; i <= 0xFF; ++i) {
         t[i] = true;
      }
      // Disable forbidden characters
      t['['] = false;
      t[']'] = false;
      t['{'] = false;
      t['}'] = false;
      t[','] = false;
      t[':'] = false;
      t['#'] = false;
      t['\''] = false;
      t['"'] = false;
      t['|'] = false;
      t['>'] = false;
      t['@'] = false;
      t['`'] = false;
      // Control characters already false by default
      return t;
   }();

   // Lookup table for characters that can start a plain scalar in block context
   // In block context, fewer restrictions: # ' " | > @ ` [ { \n \r
   inline constexpr std::array<bool, 256> can_start_plain_block_table = [] {
      std::array<bool, 256> t{};
      // Initialize all printable ASCII to true
      for (int i = 0x20; i <= 0x7E; ++i) {
         t[i] = true;
      }
      // Also allow high bytes (UTF-8)
      for (int i = 0x80; i <= 0xFF; ++i) {
         t[i] = true;
      }
      // Disable forbidden characters
      t['#'] = false;
      t['\''] = false;
      t['"'] = false;
      t['|'] = false;
      t['>'] = false;
      t['@'] = false;
      t['`'] = false;
      t['['] = false;
      t['{'] = false;
      // Control characters already false by default
      return t;
   }();

   // Lookup table for YAML indicator characters that need quoting
   inline constexpr std::array<bool, 256> yaml_indicator_table = [] {
      std::array<bool, 256> t{};
      t['-'] = true;
      t['?'] = true;
      t[':'] = true;
      t[','] = true;
      t['['] = true;
      t[']'] = true;
      t['{'] = true;
      t['}'] = true;
      t['#'] = true;
      t['&'] = true;
      t['*'] = true;
      t['!'] = true;
      t['|'] = true;
      t['>'] = true;
      t['\''] = true;
      t['"'] = true;
      t['%'] = true;
      t['@'] = true;
      t['`'] = true;
      return t;
   }();

   // YAML escape character table for double-quoted strings
   // Maps escape char to its actual value
   inline constexpr std::array<char, 256> yaml_unescape_table = [] {
      std::array<char, 256> t{};
      t['"'] = '"';
      t['\\'] = '\\';
      t['/'] = '/';
      t['a'] = '\a'; // bell
      t['b'] = '\b'; // backspace
      t['t'] = '\t'; // tab
      t['\t'] = '\t'; // YAML spec: backslash + literal tab (0x09) also produces tab
      t['n'] = '\n'; // newline
      t['v'] = '\v'; // vertical tab
      t['f'] = '\f'; // form feed
      t['r'] = '\r'; // carriage return
      t['e'] = '\x1B'; // escape
      t[' '] = ' '; // space
      t['0'] = '\0'; // null
      // Note: x, u, U require special handling (hex parsing)
      // Note: N, _, L, P require special handling (multi-byte UTF-8)
      return t;
   }();

   // Table indicating which YAML escapes are simple (single-byte output)
   // Separate from unescape_table because \0 maps to '\0' which is falsy
   inline constexpr std::array<bool, 256> yaml_escape_is_simple = [] {
      std::array<bool, 256> t{};
      t['"'] = true;
      t['\\'] = true;
      t['/'] = true;
      t['a'] = true;
      t['b'] = true;
      t['t'] = true;
      t['\t'] = true; // backslash + literal tab character
      t['n'] = true;
      t['v'] = true;
      t['f'] = true;
      t['r'] = true;
      t['e'] = true;
      t[' '] = true;
      t['0'] = true;
      return t;
   }();

   // Table indicating which YAML escapes need special multi-byte handling
   // N (U+0085), _ (U+00A0), L (U+2028), P (U+2029)
   inline constexpr std::array<bool, 256> yaml_escape_needs_special = [] {
      std::array<bool, 256> t{};
      t['x'] = true; // \xXX
      t['u'] = true; // \uXXXX
      t['U'] = true; // \UXXXXXXXX
      t['N'] = true; // next line U+0085
      t['_'] = true; // non-breaking space U+00A0
      t['L'] = true; // line separator U+2028
      t['P'] = true; // paragraph separator U+2029
      return t;
   }();

   // Table for characters that terminate a plain scalar in flow context
   // Terminators: space, tab, newline, carriage return, colon, comma, [ ] { } #
   // Control characters YAML's c-printable set excludes outright: the C0 range apart from
   // tab, line feed and carriage return, plus DEL. A reader must reject these; they are
   // the bytes the writer escapes when escape_control_characters is enabled.
   inline constexpr bool is_yaml_forbidden_control(char c) noexcept
   {
      const auto u = uint8_t(c);
      return (u < 0x20 && u != 0x09 && u != 0x0a && u != 0x0d) || u == 0x7f;
   }

   inline constexpr std::array<bool, 256> plain_scalar_end_table = [] {
      std::array<bool, 256> t{};
      t[' '] = true;
      t['\t'] = true;
      t['\n'] = true;
      t['\r'] = true;
      t[':'] = true;
      t[','] = true;
      t['['] = true;
      t[']'] = true;
      t['{'] = true;
      t['}'] = true;
      t['#'] = true;
      return t;
   }();

   // Bytes that end a plain scalar's ordinary run and need the full dispatch: line
   // breaks, the indicators that may terminate the scalar, and the control bytes a
   // reader must reject. Everything else is content and can be copied in bulk, so the
   // control-character check costs nothing per byte.
   inline constexpr std::array<bool, 256> plain_scalar_dispatch_table = [] {
      std::array<bool, 256> t{};
      t['\n'] = true;
      t['\r'] = true;
      t['#'] = true;
      t[':'] = true;
      t[','] = true;
      t[']'] = true;
      t['}'] = true;
      for (size_t i = 0; i < 256; ++i) {
         if (is_yaml_forbidden_control(char(uint8_t(i)))) {
            t[i] = true;
         }
      }
      return t;
   }();

   // The block-context form of plain_scalar_dispatch_table. Flow indicators do not end
   // a plain scalar outside a flow collection, so they stay part of the bulk-copied run.
   inline constexpr std::array<bool, 256> plain_scalar_block_dispatch_table = [] {
      std::array<bool, 256> t{};
      t['\n'] = true;
      t['\r'] = true;
      t['#'] = true;
      t[':'] = true;
      for (size_t i = 0; i < 256; ++i) {
         if (is_yaml_forbidden_control(char(uint8_t(i)))) {
            t[i] = true;
         }
      }
      return t;
   }();

   // Line terminators plus the control bytes a comment may not contain. Scanning a
   // comment with this table costs no more than the two compares it replaces, and makes
   // the scan stop on an invalid byte instead of swallowing it to end of line.
   inline constexpr std::array<bool, 256> comment_end_or_control_table = [] {
      std::array<bool, 256> t{};
      t['\n'] = true;
      t['\r'] = true;
      for (size_t i = 0; i < 256; ++i) {
         if (is_yaml_forbidden_control(char(uint8_t(i)))) {
            t[i] = true;
         }
      }
      return t;
   }();

   // O(1) lookup for the reject predicate, for the scalar parsers that are char-by-char
   // state machines rather than table-driven scans.
   inline constexpr std::array<bool, 256> forbidden_control_table = [] {
      std::array<bool, 256> t{};
      for (size_t i = 0; i < 256; ++i) {
         t[i] = is_yaml_forbidden_control(char(uint8_t(i)));
      }
      return t;
   }();

   // plain_scalar_end_table plus the control bytes a reader must reject. Scanning with
   // this table makes the rejection free: the loop already performs the lookup, so it
   // stops on a forbidden byte and the caller raises the error at the stop point.
   inline constexpr std::array<bool, 256> plain_scalar_end_or_control_table = [] {
      auto t = plain_scalar_end_table;
      for (size_t i = 0; i < 256; ++i) {
         if (is_yaml_forbidden_control(char(uint8_t(i)))) {
            t[i] = true;
         }
      }
      return t;
   }();

   // Table for whitespace and line ending characters
   // Characters: space, tab, newline, carriage return
   inline constexpr std::array<bool, 256> whitespace_or_line_end_table = [] {
      std::array<bool, 256> t{};
      t[' '] = true;
      t['\t'] = true;
      t['\n'] = true;
      t['\r'] = true;
      return t;
   }();

   // Table for line ending or comment characters
   // Characters: newline, carriage return, #
   inline constexpr std::array<bool, 256> line_end_or_comment_table = [] {
      std::array<bool, 256> t{};
      t['\n'] = true;
      t['\r'] = true;
      t['#'] = true;
      return t;
   }();

   // Table for flow context ending characters (line end + flow terminators)
   // Characters: newline, carriage return, comma, ] }
   inline constexpr std::array<bool, 256> flow_context_end_table = [] {
      std::array<bool, 256> t{};
      t['\n'] = true;
      t['\r'] = true;
      t[','] = true;
      t[']'] = true;
      t['}'] = true;
      return t;
   }();

   // Table for characters that terminate block mapping key scanning
   // Characters: newline, carriage return, flow indicators { [ ] } ,
   inline constexpr std::array<bool, 256> block_mapping_end_table = [] {
      std::array<bool, 256> t{};
      t['\n'] = true;
      t['\r'] = true;
      t['{'] = true;
      t['['] = true;
      t[']'] = true;
      t['}'] = true;
      t[','] = true;
      return t;
   }();

   // Scalar style detection
   enum struct scalar_style : uint8_t {
      plain, // unquoted
      single_quoted, // 'string'
      double_quoted, // "string"
      literal_block, // |
      folded_block, // >
   };

   // YAML core schema tags
   enum struct yaml_tag : uint8_t {
      none, // No tag present (or unrecognized custom tag — silently ignored)
      str, // !!str
      int_tag, // !!int
      float_tag, // !!float
      bool_tag, // !!bool
      null_tag, // !!null
      map, // !!map
      seq, // !!seq
      unknown // Malformed tag (parse error)
   };

   inline constexpr bool malformed_tag_token(std::string_view token) noexcept
   {
      // Reject obviously malformed tag tokens used by conformance tests.
      // Unknown-but-well-formed tags are still ignored.
      for (const char c : token) {
         if (c == '{' || c == '}') return true;
      }
      return false;
   }

   inline constexpr bool malformed_tag_termination(char c) noexcept
   {
      return !(c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '#' || c == ',' || c == ']' || c == '}');
   }

   // Parse a YAML tag if present
   // Tags start with ! and can be:
   // - Verbatim: !<tag:yaml.org,2002:str>
   // - Shorthand: !!str (equivalent to !<tag:yaml.org,2002:str>)
   // - Named: !mytag
   // Returns the tag type and advances iterator past the tag
   template <class It, class End>
   inline yaml_tag parse_yaml_tag(It& it, End end, const bool allow_core_schema_secondary_handle) noexcept
   {
      if (it == end || *it != '!') {
         return yaml_tag::none;
      }

      ++it; // skip first !

      if (it == end) {
         return yaml_tag::unknown;
      }

      // Check for !! (shorthand tag)
      if (*it == '!') {
         ++it; // skip second !

         // Read tag name
         auto tag_start = it;
         while (it != end && !plain_scalar_end_table[static_cast<uint8_t>(*it)]) {
            ++it;
         }

         std::string_view tag_name(tag_start, static_cast<size_t>(it - tag_start));
         if (tag_name.empty() || malformed_tag_token(tag_name)) {
            return yaml_tag::unknown;
         }
         if (it != end && malformed_tag_termination(*it)) {
            return yaml_tag::unknown;
         }

         // Skip whitespace after tag
         while (it != end && (*it == ' ' || *it == '\t')) {
            ++it;
         }

         if (!allow_core_schema_secondary_handle) {
            return yaml_tag::none;
         }

         // Match known tags
         if (tag_name == "str") return yaml_tag::str;
         if (tag_name == "int") return yaml_tag::int_tag;
         if (tag_name == "float") return yaml_tag::float_tag;
         if (tag_name == "bool") return yaml_tag::bool_tag;
         if (tag_name == "null") return yaml_tag::null_tag;
         if (tag_name == "map") return yaml_tag::map;
         if (tag_name == "seq") return yaml_tag::seq;

         // Unrecognized shorthand tag (e.g., !!omap) — ignore and parse value normally
         return yaml_tag::none;
      }

      // Check for verbatim tag !<...>
      if (*it == '<') {
         ++it;
         auto tag_start = it;
         while (it != end && *it != '>') {
            ++it;
         }
         if (it == end) {
            return yaml_tag::unknown;
         }

         std::string_view tag_uri(tag_start, static_cast<size_t>(it - tag_start));
         if (tag_uri.empty() || malformed_tag_token(tag_uri)) {
            return yaml_tag::unknown;
         }
         ++it; // skip >
         if (it != end && malformed_tag_termination(*it)) {
            return yaml_tag::unknown;
         }

         // Skip whitespace after tag
         while (it != end && (*it == ' ' || *it == '\t')) {
            ++it;
         }

         // Match known YAML 1.2 URIs
         if (tag_uri == "tag:yaml.org,2002:str") return yaml_tag::str;
         if (tag_uri == "tag:yaml.org,2002:int") return yaml_tag::int_tag;
         if (tag_uri == "tag:yaml.org,2002:float") return yaml_tag::float_tag;
         if (tag_uri == "tag:yaml.org,2002:bool") return yaml_tag::bool_tag;
         if (tag_uri == "tag:yaml.org,2002:null") return yaml_tag::null_tag;
         if (tag_uri == "tag:yaml.org,2002:map") return yaml_tag::map;
         if (tag_uri == "tag:yaml.org,2002:seq") return yaml_tag::seq;

         // Unrecognized verbatim tag — ignore and parse value normally
         return yaml_tag::none;
      }

      // Named tag !name - skip it and read name
      auto tag_start = it;
      while (it != end && !plain_scalar_end_table[static_cast<uint8_t>(*it)]) {
         ++it;
      }
      std::string_view tag_name(tag_start, static_cast<size_t>(it - tag_start));
      if (!tag_name.empty() && malformed_tag_token(tag_name)) {
         return yaml_tag::unknown;
      }
      if (!tag_name.empty() && it != end && malformed_tag_termination(*it)) {
         return yaml_tag::unknown;
      }

      // Skip whitespace after tag
      while (it != end && (*it == ' ' || *it == '\t')) {
         ++it;
      }

      // Unrecognized named tag — ignore and parse value normally
      return yaml_tag::none;
   }

   template <class It, class End>
   inline yaml_tag parse_yaml_tag(It& it, End end) noexcept
   {
      return parse_yaml_tag(it, end, true);
   }

   template <class It, class End, class Ctx>
   inline yaml_tag parse_yaml_tag(It& it, End end, const Ctx& ctx) noexcept
   {
      return parse_yaml_tag(it, end, !ctx.secondary_tag_handle_overridden);
   }

   // Check if a tag is valid for string types
   inline constexpr bool tag_valid_for_string(yaml_tag tag) noexcept
   {
      return tag == yaml_tag::none || tag == yaml_tag::str;
   }

   // Check if a tag is valid for integer types
   inline constexpr bool tag_valid_for_int(yaml_tag tag) noexcept
   {
      return tag == yaml_tag::none || tag == yaml_tag::int_tag;
   }

   // Check if a tag is valid for floating-point types
   inline constexpr bool tag_valid_for_float(yaml_tag tag) noexcept
   {
      return tag == yaml_tag::none || tag == yaml_tag::float_tag || tag == yaml_tag::int_tag;
   }

   // Check if a tag is valid for boolean types
   inline constexpr bool tag_valid_for_bool(yaml_tag tag) noexcept
   {
      return tag == yaml_tag::none || tag == yaml_tag::bool_tag;
   }

   // Check if a tag is valid for null/nullable types
   inline constexpr bool tag_valid_for_null(yaml_tag tag) noexcept
   {
      return tag == yaml_tag::none || tag == yaml_tag::null_tag;
   }

   // Check if a tag is valid for sequence types
   inline constexpr bool tag_valid_for_seq(yaml_tag tag) noexcept
   {
      return tag == yaml_tag::none || tag == yaml_tag::seq;
   }

   // Check if a tag is valid for mapping types
   inline constexpr bool tag_valid_for_map(yaml_tag tag) noexcept
   {
      return tag == yaml_tag::none || tag == yaml_tag::map;
   }

   // Skip inline whitespace (spaces and tabs only - NOT newlines)
   template <class It, class End>
   inline void skip_inline_ws(It&& it, End end) noexcept
   {
      while (it != end && (*it == ' ' || *it == '\t')) {
         ++it;
      }
   }

   // Skip a comment to end of line (does not consume the newline)
   template <class It, class End>
   inline void skip_comment(It&& it, End end) noexcept
   {
      if (it != end && *it == '#') {
         // Stops on a forbidden control byte rather than consuming it, leaving the
         // caller's line-end validation to reject the document.
         while (it != end && !comment_end_or_control_table[static_cast<uint8_t>(*it)]) {
            ++it;
         }
      }
   }

   // Skip inline whitespace and any trailing comment
   template <class It, class End>
   inline void skip_ws_and_comment(It&& it, End end) noexcept
   {
      skip_inline_ws(it, end);
      skip_comment(it, end);
   }

   // Skip a newline sequence (handles \n, \r, \r\n)
   template <class It, class End>
   inline bool skip_newline(It&& it, End end) noexcept
   {
      if (it == end) return false;

      if (*it == '\r') {
         ++it;
         if (it != end && *it == '\n') {
            ++it;
         }
         return true;
      }
      else if (*it == '\n') {
         ++it;
         return true;
      }
      return false;
   }

   // Skip all whitespace including newlines (spaces, tabs, \n, \r)
   template <class It, class End>
   inline void skip_ws_and_newlines(It&& it, End end) noexcept
   {
      while (it != end && (*it == ' ' || *it == '\t' || *it == '\n' || *it == '\r')) {
         if (*it == '\n' || *it == '\r') {
            skip_newline(it, end);
         }
         else {
            ++it;
         }
      }
   }

   // Skip all whitespace, newlines, and comments until reaching actual content
   // This is used at the start of parsing and between top-level elements
   template <class It, class End>
   inline void skip_ws_newlines_comments(It&& it, End end) noexcept
   {
      while (it != end) {
         if (*it == ' ' || *it == '\t') {
            ++it;
         }
         else if (*it == '\n' || *it == '\r') {
            skip_newline(it, end);
         }
         else if (*it == '#') {
            skip_comment(it, end);
         }
         else {
            break;
         }
      }
   }

   // Check if at newline or end
   template <class It, class End>
   inline bool at_newline_or_end(It&& it, End end) noexcept
   {
      return it == end || *it == '\n' || *it == '\r';
   }

   // Check if position starts with a document marker (--- or ...) followed by whitespace/newline/end.
   // Per YAML spec, these markers are only valid at the start of a line with zero indentation.
   template <class It, class End>
   inline bool starts_with_document_marker(It src, End src_end) noexcept
   {
      if (src >= src_end) return false;
      if ((src_end - src) >= 3) {
         if (src[0] == '-' && src[1] == '-' && src[2] == '-') {
            const auto* after = src + 3;
            return after == src_end || *after == ' ' || *after == '\t' || *after == '\n' || *after == '\r' ||
                   *after == '#';
         }
         if (src[0] == '.' && src[1] == '.' && src[2] == '.') {
            const auto* after = src + 3;
            return after == src_end || *after == ' ' || *after == '\t' || *after == '\n' || *after == '\r' ||
                   *after == '#';
         }
      }
      return false;
   }

   // Skip leading whitespace/tabs on a folded continuation line inside a quoted string.
   // Validates indentation constraints and optionally reports the measured indent.
   // Returns false and sets ctx.error on indentation violations.
   template <class Ctx>
   inline bool skip_folded_line_indent(const char*& src, const char* src_end, Ctx& ctx,
                                       int* indent_out = nullptr) noexcept
   {
      bool saw_space = false;
      int indent_count = 0;
      while (src < src_end && (*src == ' ' || *src == '\t')) {
         // In nested block contexts, a tab at indentation column 0 is invalid.
         if (*src == '\t' && !saw_space && ctx.current_indent() >= 0) {
            ctx.error = error_code::syntax_error;
            return false;
         }
         if (*src == ' ') saw_space = true;
         ++indent_count;
         ++src;
      }
      if (ctx.current_indent() >= 0 && src < src_end && *src != '\n' && *src != '\r' &&
          indent_count < ctx.current_indent()) {
         ctx.error = error_code::syntax_error;
         return false;
      }
      if (indent_out) *indent_out = indent_count;
      return true;
   }

   // Advances `it` past the quoted scalar whose opening quote it points at, for the implicit-key
   // probes. Returns false when the scalar does not close before `stop`, or when it runs into a
   // line break: an implicit key must fit on one line, so either way the text under the probe is
   // not one.
   //
   // The single-quoted case is the reason this is shared. `''` is the only escape a single-quoted
   // scalar has, and a probe that misses it mistakes the first quote of the pair for the closing
   // one, resumes scanning inside the scalar, and reads a ':' that is content as a separator.
   template <class It, class End>
   inline bool skip_probe_quoted_scalar(It& it, End stop)
   {
      const char quote = *it;
      ++it;
      while (it != stop) {
         const char c = *it;
         if (c == '\n' || c == '\r') {
            return false;
         }
         if (c == quote) {
            ++it;
            if (quote == '\'' && it != stop && *it == '\'') {
               ++it; // '' is an escaped quote, not the end of the scalar
               continue;
            }
            // A closing quote on the last byte of the window reports closed, though the byte past
            // it could have made the pair an escape. Harmless: `it` is then `stop`, so the caller's
            // loop ends and the probe answers false either way.
            return true;
         }
         if (c == '\\' && quote == '"') {
            ++it; // Skip escape character
            if (it == stop) {
               return false;
            }
            if (*it == '\n' || *it == '\r') {
               return false;
            }
         }
         ++it;
      }
      return false;
   }

   // A node's properties (`&anchor`, `!tag`) and the explicit key indicator `? ` precede the node
   // proper, so a node is still starting after one. Advances `it` past one such token and reports
   // whether it consumed one. `it` must be where a node can begin, which is what makes `&`, `!`
   // and `?` indicators here rather than the plain content they would be inside a scalar.
   template <class It, class End>
   inline bool skip_probe_node_property(It& it, End stop)
   {
      const char c = *it;
      if (c == '&' || c == '!') {
         // An anchor name and a tag shorthand both run to the next whitespace or flow indicator.
         ++it;
         while (it != stop && *it != ' ' && *it != '\t' && *it != ',' && *it != '[' && *it != ']' && *it != '{' &&
                *it != '}' && *it != '\n' && *it != '\r') {
            ++it;
         }
         return true;
      }
      // Only "? " is the explicit key indicator; "?foo" is an ordinary plain scalar.
      if (c == '?') {
         const auto next = it + 1;
         if (next != stop && (*next == ' ' || *next == '\t')) {
            ++it;
            return true;
         }
      }
      return false;
   }

   // Quick check if current line contains a colon that could indicate a block mapping key.
   // Scans no further than the end of the line or `max_implicit_key_lookahead` bytes, whichever
   // comes first, so the cost of a probe is bounded by a constant rather than by the line.
   // Returns false for obvious non-mappings to avoid expensive full parse attempts.
   template <class It, class End>
   inline bool line_could_be_block_mapping(It it, End end)
   {
      const auto stop = implicit_key_scan_end(it, end);
      // A quote is an indicator only where a node can begin. Once a plain scalar is under way it
      // runs to the end of the line, and the spaces and quotes inside it are content ("a 'b'" is
      // one plain scalar, "a '''" likewise), so the guard is whether a node starts here rather
      // than what the preceding character was. A node starts at the beginning of the scan, after
      // an indicator that ends the node before it, and after the properties that precede one. The
      // other implicit-key probes carry the same model and point here for it.
      bool at_node_start = true;
      bool prev_was_whitespace = true; // For the '#' rule, which is about the preceding character
      int flow_depth = 0;
      while (it != stop) {
         const char c = *it;
         if (c == '\n' || c == '\r') {
            return false;
         }
         if (c == ' ' || c == '\t') {
            prev_was_whitespace = true; // Whitespace separates nodes, it does not end one
            ++it;
            continue;
         }
         // Past here `c` is an indicator or content. Either way it ends a run of whitespace, and
         // unless a branch below says otherwise it begins a plain scalar that owns the rest of the
         // line, so both flags clear by default and a branch opts back in.
         const bool after_whitespace = std::exchange(prev_was_whitespace, false);
         const bool node_start = std::exchange(at_node_start, false);

         if (c == ':' && flow_depth == 0) {
            ++it;
            // Colon followed by space, newline, or end indicates a mapping key
            if (it == end || *it == ' ' || *it == '\t' || *it == '\n' || *it == '\r') {
               return true;
            }
            // Otherwise this ':' is part of plain content (e.g., "::", "http://").
            // Continue scanning for a later mapping separator on the same line.
            continue;
         }
         // Per YAML spec: # only starts a comment when preceded by whitespace
         // Stop scanning if we hit a comment - any colon after is not a key indicator
         if (c == '#' && flow_depth == 0 && after_whitespace) {
            return false;
         }
         if ((c == '"' || c == '\'') && node_start) {
            if (not skip_probe_quoted_scalar(it, stop)) {
               return false;
            }
            continue;
         }
         // A flow collection opens only where a node can begin, and thereafter every bracket is
         // an indicator because ns-plain-safe-in excludes them. In block context a plain scalar
         // already under way swallows them instead: "a['][]" is one plain key.
         if ((c == '[' || c == '{') && (node_start || flow_depth > 0)) {
            ++flow_depth;
            at_node_start = true;
            ++it;
            continue;
         }
         if ((c == ']' || c == '}') && flow_depth > 0) {
            --flow_depth; // A closing bracket ends a node; it never starts one
            ++it;
            continue;
         }
         // Inside a flow collection ',' separates entries and ':' ends a key, so a node begins
         // after either. Outside one both are ordinary plain content -- ns-plain-safe-out admits
         // them, which is why "a,'b: c" is a single plain key and "a[b]'c: d" another.
         if (flow_depth > 0 && (c == ',' || c == ':')) {
            at_node_start = true;
            ++it;
            continue;
         }
         if (node_start && skip_probe_node_property(it, stop)) {
            at_node_start = true; // Properties precede the node, so it is still starting
            continue;
         }
         ++it;
      }
      return false;
   }

   // Skip YAML directives (%YAML, %TAG, etc.) and document start marker (---)
   // YAML directives are lines starting with % that appear before ---
   // Handles: %YAML 1.2\n---\ndata, %TAG...\n---\ndata, ---, ---\n, --- comment\n, etc.
   //
   // Per YAML 1.2.2 spec:
   // - It is an error to specify more than one %YAML directive for the same document
   // - Documents with %YAML major version > 1 should be rejected
   // - Unknown directives should be ignored (with warning, but we silently skip)
   template <class It, class End, class Ctx>
   inline void skip_document_start(It&& it, End end, Ctx& ctx) noexcept
   {
      ctx.secondary_tag_handle_overridden = false;

      // Skip leading blank/comment-only lines before directives or document start.
      while (it != end) {
         auto line = it;
         skip_inline_ws(line, end);
         if (line == end) {
            it = line;
            break;
         }
         if (*line == '#') {
            it = line;
            skip_comment(it, end);
            skip_newline(it, end);
            continue;
         }
         if (*line == '\n' || *line == '\r') {
            it = line;
            skip_newline(it, end);
            continue;
         }
         it = line;
         break;
      }

      // Track if we've seen a %YAML directive (duplicates are an error per spec)
      bool seen_yaml_directive = false;
      bool saw_any_directive = false;
      bool consumed_document_start = false;

      // Process YAML directives (lines starting with %) until we hit --- or content
      // Directives must appear at the start of a line and before ---
      while (it != end && *it == '%') {
         saw_any_directive = true;
         ++it; // Skip the '%'

         // Parse directive name
         auto name_start = it;
         while (it != end && *it != ' ' && *it != '\t' && *it != '\n' && *it != '\r') {
            ++it;
         }
         std::string_view directive_name(name_start, static_cast<size_t>(it - name_start));

         // Check for %YAML directive
         if (directive_name == "YAML") {
            // Error on duplicate %YAML directive (per spec: "It is an error to specify
            // more than one YAML directive for the same document")
            if (seen_yaml_directive) {
               ctx.error = error_code::syntax_error;
               return;
            }
            seen_yaml_directive = true;

            // Skip whitespace before version
            while (it != end && (*it == ' ' || *it == '\t')) {
               ++it;
            }

            // Parse major.minor version and reject malformed forms.
            if (it == end || *it < '0' || *it > '9') {
               ctx.error = error_code::syntax_error;
               return;
            }
            // Clamp rather than accumulate without bound. An int accumulator overflows on a long
            // digit run -- undefined behavior, and in practice a wrap that carries a huge version
            // back into the accepted range, so "%YAML 4294967296.0" was read as major version 0.
            //
            // Clamping is safe because the accumulator only grows: it stops updating once it has
            // already reached max_tracked_version, so a clamped value is always at least that
            // large, and the clamp is far above the threshold checked below. A version big enough
            // to freeze the accumulator therefore still compares greater and is still rejected.
            // The bound is deliberately independent of that threshold, so raising the threshold
            // later cannot quietly reintroduce the wrap. Peak value is 999, well inside int.
            constexpr int max_tracked_version = 100;
            int major_version = 0;
            while (it != end && *it >= '0' && *it <= '9') {
               if (major_version < max_tracked_version) {
                  major_version = major_version * 10 + (*it - '0');
               }
               ++it;
            }
            if (it == end || *it != '.') {
               ctx.error = error_code::syntax_error;
               return;
            }
            ++it; // skip '.'
            if (it == end || *it < '0' || *it > '9') {
               ctx.error = error_code::syntax_error;
               return;
            }
            while (it != end && *it >= '0' && *it <= '9') {
               ++it;
            }

            // Check for major version > 1 (per spec: should be rejected)
            if (major_version > 1) {
               ctx.error = error_code::syntax_error;
               return;
            }

            // After the version, only spaces/tabs and optional comment are allowed.
            // A '#' must be separated by at least one space.
            if (it != end && *it == '#') {
               ctx.error = error_code::syntax_error;
               return;
            }
            while (it != end && (*it == ' ' || *it == '\t')) {
               ++it;
            }
            if (it != end && *it != '\n' && *it != '\r' && *it != '#') {
               ctx.error = error_code::syntax_error;
               return;
            }
         }
         else if (directive_name == "TAG") {
            while (it != end && (*it == ' ' || *it == '\t')) {
               ++it;
            }

            auto handle_start = it;
            while (it != end && *it != ' ' && *it != '\t' && *it != '\n' && *it != '\r') {
               ++it;
            }
            const std::string_view handle(handle_start, static_cast<size_t>(it - handle_start));

            while (it != end && (*it == ' ' || *it == '\t')) {
               ++it;
            }

            auto prefix_start = it;
            while (it != end && *it != ' ' && *it != '\t' && *it != '\n' && *it != '\r') {
               ++it;
            }
            const std::string_view prefix(prefix_start, static_cast<size_t>(it - prefix_start));

            if (handle.empty() || prefix.empty()) {
               ctx.error = error_code::syntax_error;
               return;
            }

            if (handle == "!!") {
               ctx.secondary_tag_handle_overridden = (prefix != "tag:yaml.org,2002:");
            }
         }
         // %TAG and other directives are silently skipped (per spec: should be ignored)

         // Skip to end of directive line
         while (it != end && *it != '\n' && *it != '\r') {
            ++it;
         }
         // Skip the newline
         skip_newline(it, end);
         // Skip blank and comment-only lines between directives and document start.
         while (it != end) {
            auto line = it;
            skip_inline_ws(line, end);
            if (line == end) {
               it = line;
               break;
            }
            if (*line == '#') {
               it = line;
               skip_comment(it, end);
               skip_newline(it, end);
               continue;
            }
            if (*line == '\n' || *line == '\r') {
               it = line;
               skip_newline(it, end);
               continue;
            }
            break;
         }
      }

      // Check for ---
      if (end - it >= 3 && it[0] == '-' && it[1] == '-' && it[2] == '-') {
         auto after = it + 3;
         // Must be followed by whitespace, newline, or end
         if (after == end || *after == ' ' || *after == '\t' || *after == '\n' || *after == '\r' || *after == '#') {
            auto content = after;
            while (content != end && (*content == ' ' || *content == '\t')) {
               ++content;
            }
            // Per yaml-test-suite, block mappings cannot begin on the same line as '---'.
            if (content != end && *content != '\n' && *content != '\r' && *content != '#' &&
                line_could_be_block_mapping(content, end)) {
               ctx.error = error_code::syntax_error;
               return;
            }
            consumed_document_start = true;
            it = after;
            // Skip rest of line (whitespace and optional comment)
            skip_ws_and_comment(it, end);
            skip_newline(it, end);
         }
      }

      // A directives section must be followed by a document start marker.
      if (saw_any_directive && !consumed_document_start) {
         ctx.error = error_code::syntax_error;
         return;
      }
   }

   // Check if at document start marker (---)
   // Returns true if at --- followed by whitespace/newline/end
   template <class It, class End>
   inline bool at_document_start(It&& it, End end) noexcept
   {
      if (end - it >= 3 && it[0] == '-' && it[1] == '-' && it[2] == '-') {
         auto after = it + 3;
         return after == end || *after == ' ' || *after == '\t' || *after == '\n' || *after == '\r';
      }
      return false;
   }

   // Check if at document end marker (...)
   // Returns true if at ... followed by whitespace/newline/end
   template <class It, class End>
   inline bool at_document_end(It&& it, End end) noexcept
   {
      if (end - it >= 3 && it[0] == '.' && it[1] == '.' && it[2] == '.') {
         auto after = it + 3;
         while (after != end && (*after == ' ' || *after == '\t')) ++after;
         return after == end || *after == '\n' || *after == '\r' || *after == '#';
      }
      return false;
   }

   // Measure indentation at current position (assumes at start of line)
   // Returns number of spaces.
   // error_on_tab=true (default): errors on ANY tab after spaces — for block mappings/sequences
   //   where tabs in the indentation area are always invalid.
   // error_on_tab=false: only errors on tab at position 0 (pure tab indentation) — for block
   //   scalars where tabs after indentation spaces are valid content characters.
   template <bool error_on_tab = true, class It, class End, class Ctx>
   inline int32_t measure_indent(It&& it, End end, Ctx& ctx) noexcept
   {
      int32_t indent = 0;
      while (it != end && *it == ' ') {
         ++indent;
         ++it;
      }
      // YAML spec: "Tab characters must not be used for indentation"
      if constexpr (error_on_tab) {
         if (it != end && *it == '\t') {
            ctx.error = error_code::syntax_error;
         }
      }
      else {
         // In block scalar context: tabs after spaces are content, not indentation.
         // Only error when tab is the first character (pure tab indentation).
         if (indent == 0 && it != end && *it == '\t') {
            ctx.error = error_code::syntax_error;
         }
      }
      return indent;
   }

   // Skip to next line and return new indentation level
   template <class It, class End, class Ctx>
   inline int32_t skip_to_next_content_line(It&& it, End end, Ctx& ctx) noexcept
   {
      while (it != end) {
         // Skip to end of current line
         while (it != end && *it != '\n' && *it != '\r') {
            ++it;
         }

         // Skip newline
         if (!skip_newline(it, end)) {
            return -1; // EOF
         }

         // Measure indent of new line
         auto start = it;
         int32_t indent = measure_indent(it, end, ctx);
         if (bool(ctx.error)) return -1;

         // Check if this is a content line (not blank, not comment-only)
         skip_inline_ws(it, end);
         if (it != end && !line_end_or_comment_table[static_cast<uint8_t>(*it)]) {
            it = start; // Reset to start of line
            return indent;
         }

         // Skip blank/comment lines
         skip_comment(it, end);
      }
      return -1; // EOF
   }

   // Check for unsupported YAML features (anchors & and aliases *)
   // Returns true if an unsupported feature is detected and sets error
   template <class Ctx>
   inline bool check_unsupported_feature(char c, Ctx& ctx) noexcept
   {
      if (c == '&' || c == '*') {
         ctx.error = error_code::feature_not_supported;
         return true;
      }
      return false;
   }

   // Parse an anchor or alias name. Advances iterator past the name.
   // Anchor/alias names end at whitespace, flow indicators, or colon.
   template <class It, class End>
   inline std::string_view parse_anchor_name(It& it, End end) noexcept
   {
      auto start = it;
      if (start == end) return {};
      while (it != end) {
         const char c = *it;
         // Per YAML, anchor names end at whitespace or flow indicators.
         // Colon is allowed in anchor names.
         if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == ',' || c == '[' || c == ']' || c == '{' ||
             c == '}') {
            break;
         }
         ++it;
      }
      return std::string_view(&*start, static_cast<size_t>(it - start));
   }

   // Detect scalar style from first character
   inline constexpr scalar_style detect_scalar_style(char c) noexcept
   {
      switch (c) {
      case '"':
         return scalar_style::double_quoted;
      case '\'':
         return scalar_style::single_quoted;
      case '|':
         return scalar_style::literal_block;
      case '>':
         return scalar_style::folded_block;
      default:
         return scalar_style::plain;
      }
   }

   // Check if character can start a plain scalar in flow context
   inline constexpr bool can_start_plain_flow(char c) noexcept
   {
      return can_start_plain_flow_table[static_cast<uint8_t>(c)];
   }

   // Check if character can start a plain scalar in block context
   inline constexpr bool can_start_plain_block(char c) noexcept
   {
      return can_start_plain_block_table[static_cast<uint8_t>(c)];
   }

   // Check if string looks like a boolean
   inline bool is_yaml_bool(std::string_view s) noexcept
   {
      return s == "true" || s == "false" || s == "True" || s == "False" || s == "TRUE" || s == "FALSE";
   }

   // Check if string looks like null
   inline bool is_yaml_null(std::string_view s) noexcept
   {
      return s == "null" || s == "Null" || s == "NULL" || s == "~" || s.empty();
   }

   // Check if character is a YAML indicator that needs quoting
   inline constexpr bool is_yaml_indicator(char c) noexcept { return yaml_indicator_table[static_cast<uint8_t>(c)]; }

   // Check if a byte is a control character that YAML's c-printable set excludes:
   // the C0 range and DEL. Such a byte cannot appear literally in a plain, single-quoted
   // or block scalar, so it forces the double-quoted style, which escapes it as \xXX.
   // Tab, line feed and carriage return are C0 controls that some styles do permit, so
   // callers exempt those individually where the style allows them.
   inline constexpr bool is_yaml_control(char c) noexcept
   {
      const auto u = uint8_t(c);
      return u < 0x20 || u == 0x7f;
   }

   // Check if string needs quoting when written.
   // EscapeControls mirrors glz::opts::escape_control_characters. When it is off (the
   // default) only the line breaks and tab that would structurally break a plain scalar
   // force quoting, so the common path pays nothing for control-character conformance;
   // rejecting a spec-invalid control byte is the reader's job. When it is on, any byte
   // outside YAML's c-printable set forces a quoted style and gets escaped as \xXX.
   // InFlow is set inside a flow collection, where a bracket or brace anywhere in a plain
   // scalar ends it (ns-plain-safe excludes the flow indicators there).
   template <bool EscapeControls = false, bool InFlow = false>
   inline bool needs_quoting(std::string_view s) noexcept
   {
      if (s.empty()) return true;

      // Check first character
      char first = s[0];
      if (is_yaml_indicator(first) || first == ' ' || first == '\t') {
         return true;
      }

      // Check last character - trailing whitespace is stripped by plain scalar parser
      char last = s.back();
      if (last == ' ' || last == '\t') {
         return true;
      }

      // Check if it looks like a special value
      if (is_yaml_bool(s) || is_yaml_null(s)) {
         return true;
      }

      // Check for characters that require quoting.
      for (char c : s) {
         if (c == ':' || c == '#' || c == ',') {
            return true;
         }
         if constexpr (InFlow) {
            if (c == '[' || c == ']' || c == '{' || c == '}') {
               return true;
            }
         }
         if constexpr (EscapeControls) {
            // Subsumes \n, \r and \t, which are themselves control characters.
            if (is_yaml_control(c)) {
               return true;
            }
         }
         else {
            // A raw line break ends a plain scalar and a tab is stripped by the plain
            // parser, so these break the round trip regardless of the escaping option.
            if (c == '\n' || c == '\r' || c == '\t') {
               return true;
            }
         }
      }

      // Check if it looks like a number
      if (std::isdigit(static_cast<unsigned char>(first)) || first == '-' || first == '+' || first == '.') {
         return true;
      }

      return false;
   }

   // Write indentation
   template <class B>
   inline void write_indent(B&& b, auto& ix, int32_t level, uint8_t width = 2)
   {
      const int32_t spaces = level * width;
      for (int32_t i = 0; i < spaces; ++i) {
         b[ix++] = ' ';
      }
   }

} // namespace glz::yaml
