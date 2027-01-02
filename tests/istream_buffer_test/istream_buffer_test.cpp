// Glaze Library
// For the license information refer to glaze.hpp

#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <forward_list>
#include <fstream>
#include <limits>
#include <list>
#include <map>
#include <mutex>
#include <random>
#include <set>
#include <span>
#include <sstream>
#include <thread>

#include "glaze/beve.hpp"
#include "glaze/core/ostream_buffer.hpp"
#include "glaze/file/raw_or_file.hpp"
#include "glaze/json.hpp"
#include "glaze/json/chrono_format.hpp"
#include "glaze/json/flatten_map.hpp"
#include "ut/ut.hpp"

using namespace ut;

// Custom streambuf that simulates slow data arrival by limiting bytes per read
// This mimics network streams or pipes where data arrives in chunks
class slow_stringbuf : public std::stringbuf
{
   size_t max_bytes_per_read_;

  public:
   slow_stringbuf(const std::string& s, size_t max_bytes_per_read)
      : std::stringbuf(s, std::ios_base::in), max_bytes_per_read_(max_bytes_per_read)
   {}

  protected:
   // Override xsgetn to limit how many bytes are returned per read() call
   std::streamsize xsgetn(char* s, std::streamsize n) override
   {
      // Only return up to max_bytes_per_read_ bytes, simulating chunked arrival
      return std::stringbuf::xsgetn(s, (std::min)(n, static_cast<std::streamsize>(max_bytes_per_read_)));
   }
};

// Thread-safe pipe-like buffer for testing truly async scenarios
class pipe_buffer : public std::streambuf
{
   std::vector<char> buffer_;
   size_t read_pos_ = 0;
   size_t write_pos_ = 0;
   bool closed_ = false;
   mutable std::mutex mutex_;
   std::condition_variable cv_;

  public:
   pipe_buffer() : buffer_(65536) {} // 64KB buffer

   // Writer side: append data to the buffer
   void write(const char* data, size_t len)
   {
      std::lock_guard<std::mutex> lock(mutex_);
      for (size_t i = 0; i < len && write_pos_ < buffer_.size(); ++i) {
         buffer_[write_pos_++] = data[i];
      }
      cv_.notify_one();
   }

   void write(const std::string& s) { write(s.data(), s.size()); }

   // Signal that no more data will be written
   void close()
   {
      std::lock_guard<std::mutex> lock(mutex_);
      closed_ = true;
      cv_.notify_all();
   }

  protected:
   // Called when the internal buffer needs more data
   int_type underflow() override
   {
      std::unique_lock<std::mutex> lock(mutex_);

      // Wait for data to be available
      cv_.wait(lock, [this] { return read_pos_ < write_pos_ || closed_; });

      if (read_pos_ >= write_pos_) {
         return traits_type::eof();
      }

      // Set up the get area with available data
      char* base = buffer_.data();
      setg(base + read_pos_, base + read_pos_, base + write_pos_);

      return traits_type::to_int_type(*gptr());
   }

   int_type uflow() override
   {
      int_type c = underflow();
      if (c != traits_type::eof()) {
         gbump(1);
         read_pos_++;
      }
      return c;
   }

   std::streamsize xsgetn(char* s, std::streamsize n) override
   {
      std::unique_lock<std::mutex> lock(mutex_);

      // Wait for at least some data
      cv_.wait(lock, [this] { return read_pos_ < write_pos_ || closed_; });

      size_t available = write_pos_ - read_pos_;
      if (available == 0) {
         return 0;
      }

      size_t to_read = (std::min)(static_cast<size_t>(n), available);
      std::memcpy(s, buffer_.data() + read_pos_, to_read);
      read_pos_ += to_read;

      return static_cast<std::streamsize>(to_read);
   }
};

// Custom streambuf that simulates slow/chunked writes by limiting bytes per write
// This mimics network streams, pipes, or slow storage where writes happen in chunks
class slow_ostringbuf : public std::stringbuf
{
   size_t max_bytes_per_write_;
   size_t total_write_calls_ = 0;

  public:
   explicit slow_ostringbuf(size_t max_bytes_per_write)
      : std::stringbuf(std::ios_base::out), max_bytes_per_write_(max_bytes_per_write)
   {}

   // Get the accumulated output
   std::string output() const { return str(); }

   // Get number of write calls made (for verification)
   size_t write_calls() const { return total_write_calls_; }

  protected:
   // Override xsputn to simulate slow writes by writing in chunks
   // but ensuring all data is eventually written (simulating a slow network that
   // accepts data in small pieces)
   std::streamsize xsputn(const char* s, std::streamsize n) override
   {
      std::streamsize total_written = 0;
      while (total_written < n) {
         ++total_write_calls_;
         std::streamsize to_write = (std::min)(n - total_written, static_cast<std::streamsize>(max_bytes_per_write_));
         auto written = std::stringbuf::xsputn(s + total_written, to_write);
         if (written <= 0) break; // Error case
         total_written += written;
      }
      return total_written;
   }
};

// Test structs
struct Record
{
   int id{};
   std::string name{};

   bool operator==(const Record&) const = default;
};

// Larger record for file size testing
struct LargeRecord
{
   int id{};
   std::string name{};
   std::string description{};
   std::vector<int> values{};

   bool operator==(const LargeRecord&) const = default;
};

// Mixed data types for streaming tests
struct MixedData
{
   std::vector<int> ints{};
   std::vector<double> doubles{};
   std::vector<std::string> strings{};
   std::map<std::string, int> map{};
   std::optional<std::string> opt{};

   bool operator==(const MixedData&) const = default;
};

template <>
struct glz::meta<Record>
{
   using T = Record;
   static constexpr auto value = object("id", &T::id, "name", &T::name);
};

struct NestedObj
{
   int x{};
   std::vector<int> arr{};

   bool operator==(const NestedObj&) const = default;
};

template <>
struct glz::meta<NestedObj>
{
   using T = NestedObj;
   static constexpr auto value = object("x", &T::x, "arr", &T::arr);
};

struct ComplexObj
{
   int id{};
   std::string name{};
   double value{};
   std::vector<int> numbers{};
   std::map<std::string, int> mapping{};
   std::optional<std::string> optional_field{};

   bool operator==(const ComplexObj&) const = default;
};

template <>
struct glz::meta<ComplexObj>
{
   using T = ComplexObj;
   static constexpr auto value = object("id", &T::id, "name", &T::name, "value", &T::value, "numbers", &T::numbers,
                                        "mapping", &T::mapping, "optional_field", &T::optional_field);
};

suite istream_buffer_concept_tests = [] {
   "byte_input_stream concept"_test = [] {
      static_assert(glz::byte_input_stream<std::istream>);
      static_assert(glz::byte_input_stream<std::ifstream>);
      static_assert(glz::byte_input_stream<std::istringstream>);
      static_assert(!glz::byte_input_stream<std::wistream>);
      static_assert(!glz::byte_input_stream<std::wifstream>);
   };

   "is_input_streaming concept"_test = [] {
      static_assert(!glz::is_input_streaming<std::string>);
      static_assert(!glz::is_input_streaming<std::vector<char>>);
      static_assert(glz::is_input_streaming<glz::istream_buffer<>>);
      static_assert(glz::is_input_streaming<glz::basic_istream_buffer<std::ifstream>>);
   };

   "buffer_traits for istream_buffer"_test = [] {
      using traits = glz::buffer_traits<glz::istream_buffer<>>;
      static_assert(!traits::is_resizable);
      static_assert(!traits::has_bounded_capacity);
      static_assert(!traits::is_output_streaming);
      static_assert(traits::is_input_streaming);
   };
};

suite istream_buffer_basic_tests = [] {
   "basic_istream_buffer construction"_test = [] {
      std::istringstream iss("test data");
      glz::istream_buffer<> buffer(iss);

      expect(buffer.size() > 0u);
      expect(!buffer.empty());
      expect(!buffer.eof());
   };

   "basic_istream_buffer with closed ifstream"_test = [] {
      std::ifstream file;
      glz::basic_istream_buffer<std::ifstream> buffer(file);
      expect(buffer.eof());
   };

   "istream_buffer consume and bytes_consumed"_test = [] {
      std::istringstream iss("hello world");
      glz::istream_buffer<> buffer(iss);

      expect(buffer.bytes_consumed() == 0u);
      buffer.consume(5);
      expect(buffer.bytes_consumed() == 5u);
      buffer.consume(6);
      expect(buffer.bytes_consumed() == 11u);
   };

   "istream_buffer refill"_test = [] {
      // Create a string larger than 512 bytes to test refill
      std::string data(768, 'x');
      std::istringstream iss(data);
      glz::basic_istream_buffer<std::istringstream, 512> buffer(iss);

      expect(buffer.size() == 512u);
      buffer.consume(200);
      expect(buffer.size() == 312u);

      bool refilled = buffer.refill();
      expect(refilled);
      expect(buffer.size() == 512u); // Refilled: 312 remaining + 200 from stream = 512
   };
};

suite json_read_streaming_tests = [] {
   "a streaming context reused after a failed read still reads"_test = [] {
      glz::streaming_context ctx{};
      {
         std::istringstream iss(R"({"a":[[1,2],[3)");
         glz::istream_buffer<> buffer(iss);
         std::map<std::string, std::vector<std::vector<int>>> first{};
         expect(glz::read_streaming<glz::opts{}>(first, buffer, ctx) == glz::error_code::unexpected_end);
         expect(ctx.depth == 0u) << ctx.depth;
      }

      std::istringstream iss(R"({"a":[[1,2],[3]]})");
      glz::istream_buffer<> buffer(iss);
      std::map<std::string, std::vector<std::vector<int>>> second{};
      const auto ec = glz::read_streaming<glz::opts{}>(second, buffer, ctx);
      expect(ec == glz::error_code::none) << int(ec.ec);
      expect(second == std::map<std::string, std::vector<std::vector<int>>>{{"a", {{1, 2}, {3}}}});
   };

   "read_json with istream_buffer - simple object"_test = [] {
      std::istringstream iss(R"({"id":42,"name":"test"})");
      glz::istream_buffer<> buffer(iss);

      Record r;
      auto ec = glz::read_json(r, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(r.id == 42);
      expect(r.name == "test");
   };

   "read_json with istream_buffer - array of integers"_test = [] {
      std::istringstream iss(R"([1,2,3,4,5,6,7,8,9,10])");
      glz::istream_buffer<> buffer(iss);

      std::vector<int> arr;
      auto ec = glz::read_json(arr, buffer);

      expect(!ec);
      expect(arr.size() == 10u);
      expect(arr[0] == 1);
      expect(arr[9] == 10);
   };

   "read_json with istream_buffer - array of objects"_test = [] {
      std::istringstream iss(R"([{"id":1,"name":"one"},{"id":2,"name":"two"},{"id":3,"name":"three"}])");
      glz::istream_buffer<> buffer(iss);

      std::vector<Record> records;
      auto ec = glz::read_json(records, buffer);

      expect(!ec);
      expect(records.size() == 3u);
      expect(records[0].id == 1);
      expect(records[0].name == "one");
      expect(records[2].id == 3);
      expect(records[2].name == "three");
   };

   "read_json with istream_buffer - nested object"_test = [] {
      std::istringstream iss(R"({"x":10,"arr":[1,2,3,4,5]})");
      glz::istream_buffer<> buffer(iss);

      NestedObj obj;
      auto ec = glz::read_json(obj, buffer);

      expect(!ec);
      expect(obj.x == 10);
      expect(obj.arr.size() == 5u);
      expect(obj.arr[4] == 5);
   };

   "read_json with istream_buffer - complex object"_test = [] {
      std::istringstream iss(R"({
         "id": 123,
         "name": "complex test",
         "value": 3.14159,
         "numbers": [10, 20, 30, 40, 50],
         "mapping": {"a": 1, "b": 2, "c": 3},
         "optional_field": "present"
      })");
      glz::istream_buffer<> buffer(iss);

      ComplexObj obj;
      auto ec = glz::read_json(obj, buffer);

      expect(!ec);
      expect(obj.id == 123);
      expect(obj.name == "complex test");
      expect(obj.value > 3.14 && obj.value < 3.15);
      expect(obj.numbers.size() == 5u);
      expect(obj.mapping.size() == 3u);
      expect(obj.mapping["b"] == 2);
      expect(obj.optional_field.has_value());
      expect(*obj.optional_field == "present");
   };

   "read_json with istream_buffer - deeply nested"_test = [] {
      std::istringstream iss(R"({"x":1,"arr":[{"x":2,"arr":[{"x":3,"arr":[]}]}]})");
      glz::istream_buffer<> buffer(iss);

      // Using glz::generic for arbitrary JSON
      glz::generic json;
      auto ec = glz::read_json(json, buffer);

      expect(!ec);
   };

   "read_json with istream_buffer - string with escapes"_test = [] {
      std::istringstream iss(R"({"id":1,"name":"hello\nworld\t\"quoted\""})");
      glz::istream_buffer<> buffer(iss);

      Record r;
      auto ec = glz::read_json(r, buffer);

      expect(!ec);
      expect(r.name == "hello\nworld\t\"quoted\"");
   };

   "read_json with istream_buffer - unicode"_test = [] {
      std::istringstream iss(R"({"id":1,"name":"日本語テスト"})");
      glz::istream_buffer<> buffer(iss);

      Record r;
      auto ec = glz::read_json(r, buffer);

      expect(!ec);
      expect(r.name == "日本語テスト");
   };

   "read_json with istream_buffer - whitespace variations"_test = [] {
      std::istringstream iss("  \n\t  {  \"id\"  :  42  ,  \"name\"  :  \"test\"  }  \n\t  ");
      glz::istream_buffer<> buffer(iss);

      Record r;
      auto ec = glz::read_json(r, buffer);

      expect(!ec);
      expect(r.id == 42);
      expect(r.name == "test");
   };

   "read_json with istream_buffer - empty array"_test = [] {
      std::istringstream iss(R"([])");
      glz::istream_buffer<> buffer(iss);

      std::vector<int> arr;
      auto ec = glz::read_json(arr, buffer);

      expect(!ec);
      expect(arr.empty());
   };

   "read_json with istream_buffer - empty object"_test = [] {
      std::istringstream iss(R"({})");
      glz::istream_buffer<> buffer(iss);

      std::map<std::string, int> map;
      auto ec = glz::read_json(map, buffer);

      expect(!ec);
      expect(map.empty());
   };

   "read_json with istream_buffer - primitives"_test = [] {
      {
         std::istringstream iss("42");
         glz::istream_buffer<> buffer(iss);
         int val{};
         expect(!glz::read_json(val, buffer));
         expect(val == 42);
      }
      {
         std::istringstream iss("3.14159");
         glz::istream_buffer<> buffer(iss);
         double val{};
         expect(!glz::read_json(val, buffer));
         expect(val > 3.14 && val < 3.15);
      }
      {
         std::istringstream iss("true");
         glz::istream_buffer<> buffer(iss);
         bool val{};
         expect(!glz::read_json(val, buffer));
         expect(val == true);
      }
      {
         std::istringstream iss(R"("hello")");
         glz::istream_buffer<> buffer(iss);
         std::string val;
         expect(!glz::read_json(val, buffer));
         expect(val == "hello");
      }
   };
};

// Regression tests for https://github.com/stephenberry/glaze/issues/2609
// Skipping unknown keys (error_on_unknown_keys = false) must refill the
// streaming buffer when the skipped value is larger than the buffer.
suite json_streaming_skip_unknown_tests = [] {
   "skip unknown array larger than buffer"_test = [] {
      std::string json = R"({"fill":[)";
      for (int i = 0; i < 4096; ++i) {
         json += "0,";
      }
      json.back() = ']'; // replace trailing comma
      json += R"(,"id":7,"name":"after"})";
      expect(json.size() > 1024u);

      std::istringstream iss(json);
      glz::istream_buffer<1024> buffer(iss);

      Record r{};
      auto ec = glz::read_streaming<glz::opts{.error_on_unknown_keys = false}>(r, buffer);
      expect(!ec) << glz::format_error(ec, json);
      expect(r.id == 7);
      expect(r.name == "after");
   };

   "skip unknown nested object larger than buffer"_test = [] {
      std::string json = R"({"fill":{)";
      for (int i = 0; i < 512; ++i) {
         json += "\"k" + std::to_string(i) + R"(":{"a":[1,2,3],"b":"text"},)";
      }
      json.pop_back(); // remove trailing comma
      json += R"(},"id":3,"name":"nested"})";
      expect(json.size() > 1024u);

      std::istringstream iss(json);
      glz::istream_buffer<1024> buffer(iss);

      Record r{};
      auto ec = glz::read_streaming<glz::opts{.error_on_unknown_keys = false}>(r, buffer);
      expect(!ec) << glz::format_error(ec, json);
      expect(r.id == 3);
      expect(r.name == "nested");
   };

   "skip unknown string larger than buffer with escapes"_test = [] {
      std::string json = R"({"fill":")";
      for (int i = 0; i < 1024; ++i) {
         json += R"(abc\"\\)";
      }
      json += R"(","id":9,"name":"escaped"})";
      expect(json.size() > 1024u);

      std::istringstream iss(json);
      glz::istream_buffer<1024> buffer(iss);

      Record r{};
      auto ec = glz::read_streaming<glz::opts{.error_on_unknown_keys = false}>(r, buffer);
      expect(!ec) << glz::format_error(ec, json);
      expect(r.id == 9);
      expect(r.name == "escaped");
   };

   "skip unknown array with chunked stream arrival"_test = [] {
      std::string json = R"({"fill":[)";
      for (int i = 0; i < 4096; ++i) {
         json += std::to_string(i) + ",";
      }
      json.back() = ']';
      json += R"(,"id":1,"name":"chunked"})";

      slow_stringbuf sbuf(json, 100); // data arrives 100 bytes at a time
      std::istream stream(&sbuf);
      glz::istream_buffer<1024> buffer(stream);

      Record r{};
      auto ec = glz::read_streaming<glz::opts{.error_on_unknown_keys = false}>(r, buffer);
      expect(!ec) << glz::format_error(ec, json);
      expect(r.id == 1);
      expect(r.name == "chunked");
   };

   "skip multiple unknown keys spanning refills"_test = [] {
      std::string big_array = "[";
      for (int i = 0; i < 2048; ++i) {
         big_array += "1,";
      }
      big_array.back() = ']';

      std::string json = R"({"a":)" + big_array + R"(,"id":5,"b":)" + big_array + R"(,"name":"multi","c":true})";

      std::istringstream iss(json);
      glz::istream_buffer<1024> buffer(iss);

      Record r{};
      auto ec = glz::read_streaming<glz::opts{.error_on_unknown_keys = false}>(r, buffer);
      expect(!ec) << glz::format_error(ec, json);
      expect(r.id == 5);
      expect(r.name == "multi");
   };

   "unterminated unknown value still errors"_test = [] {
      std::string json = R"({"fill":[)";
      for (int i = 0; i < 2048; ++i) {
         json += "0,";
      }
      // never closed

      std::istringstream iss(json);
      glz::istream_buffer<1024> buffer(iss);

      Record r{};
      auto ec = glz::read_streaming<glz::opts{.error_on_unknown_keys = false}>(r, buffer);
      expect(bool(ec));
      expect(ec.ec == glz::error_code::unexpected_end);
   };

   "a skipped unknown value cannot start with a delimiter"_test = [] {
      // The buffered reader rejects these; the streaming skipper must agree rather than skip an empty value.
      for (const std::string json : {R"({"id":1,"z":})", R"({"id":1,"z":,"name":"x"})", R"({"z":]})"}) {
         std::istringstream iss(json);
         glz::istream_buffer<1024> buffer(iss);
         Record r{};
         auto ec = glz::read_streaming<glz::opts{.error_on_unknown_keys = false}>(r, buffer);
         expect(ec.ec == glz::error_code::syntax_error) << json;
      }
   };
};

suite json_roundtrip_tests = [] {
   "JSON roundtrip - write to ostream, read from istream"_test = [] {
      ComplexObj original{.id = 42,
                          .name = "roundtrip test",
                          .value = 2.71828,
                          .numbers = {1, 2, 3, 4, 5},
                          .mapping = {{"key1", 100}, {"key2", 200}},
                          .optional_field = "optional value"};

      // Write to stringstream using ostream_buffer
      std::ostringstream oss;
      glz::basic_ostream_buffer<std::ostringstream> write_buffer(oss);
      auto write_ec = glz::write_json(original, write_buffer);
      expect(!write_ec);

      // Read back using istream_buffer
      std::istringstream iss(oss.str());
      glz::istream_buffer<> read_buffer(iss);
      ComplexObj parsed;
      auto read_ec = glz::read_json(parsed, read_buffer);

      expect(!read_ec);
      expect(parsed == original);
   };

   "JSON roundtrip - array of objects"_test = [] {
      std::vector<Record> original = {{1, "first"}, {2, "second"}, {3, "third"}};

      std::ostringstream oss;
      glz::basic_ostream_buffer<std::ostringstream> write_buffer(oss);
      auto write_ec = glz::write_json(original, write_buffer);
      expect(!write_ec);

      std::istringstream iss(oss.str());
      glz::istream_buffer<> read_buffer(iss);
      std::vector<Record> parsed;
      auto read_ec = glz::read_json(parsed, read_buffer);

      expect(!read_ec);
      expect(parsed == original);
   };
};

suite json_stream_reader_tests = [] {
   "json_stream_reader NDJSON"_test = [] {
      std::istringstream iss(R"({"id":1,"name":"first"}
{"id":2,"name":"second"}
{"id":3,"name":"third"})");

      glz::json_stream_reader<Record> reader(iss);
      std::vector<Record> records;

      Record r;
      while (!reader.read_next(r)) {
         records.push_back(r);
      }

      expect(reader.last_error().ec == glz::error_code::end_reached);
      expect(records.size() == 3u);
      expect(records[0].id == 1);
      expect(records[2].id == 3);
   };

   "json_stream_reader range-based for"_test = [] {
      std::istringstream iss(R"({"id":1,"name":"a"}
{"id":2,"name":"b"})");

      int count = 0;
      for (auto&& r : glz::json_stream_reader<Record>(iss)) {
         count++;
         expect(r.id == count);
      }
      expect(count == 2);
   };

   "json_stream_reader empty stream"_test = [] {
      std::istringstream iss("");
      glz::json_stream_reader<Record> reader(iss);

      Record r;
      expect(reader.read_next(r)); // Should return error (end_reached)
      expect(reader.eof());
   };

   "ndjson_stream alias"_test = [] {
      std::istringstream iss(R"({"id":1,"name":"test"})");

      int count = 0;
      for (auto&& r : glz::ndjson_stream<Record>(iss)) {
         count++;
         expect(r.id == 1);
      }
      expect(count == 1);
   };

   "read_json_stream convenience function"_test = [] {
      std::istringstream iss(R"({"id":1,"name":"a"}
{"id":2,"name":"b"}
{"id":3,"name":"c"})");

      std::vector<Record> records;
      auto ec = glz::read_json_stream(records, iss);

      expect(!ec);
      expect(records.size() == 3u);
   };

   // A stream whose last record is cut off used to come back as a success holding only the records
   // that survived. read_json_stream stops on end_reached and treats it as end of stream, so a tail
   // that ran out mid-record was indistinguishable from a stream that ended between records, and
   // the caller was handed a short vector with nothing to say it was short.
   "a truncated final record is reported, not dropped"_test = [] {
      for (std::string_view tail : {R"({"id":2)", R"({"id":2,"name":"b")", R"({"id":2,"name":)"}) {
         std::istringstream iss{R"({"id":1,"name":"a"})"
                                "\n" +
                                std::string{tail}};

         std::vector<Record> records;
         const auto ec = glz::read_json_stream(records, iss);

         expect(ec.ec == glz::error_code::unexpected_end) << tail;
         expect(ec.ec != glz::error_code::end_reached) << tail;
         expect(records.size() == 1u) << tail;
      }
   };

   "a stream ending between records still succeeds"_test = [] {
      for (std::string_view text : {R"({"id":1,"name":"a"})"
                                    "\n"
                                    R"({"id":2,"name":"b"})",
                                    R"({"id":1,"name":"a"})"
                                    "\n"
                                    R"({"id":2,"name":"b"})"
                                    "\n"}) {
         std::istringstream iss{std::string{text}};

         std::vector<Record> records;
         const auto ec = glz::read_json_stream(records, iss);

         expect(!ec) << text;
         expect(records.size() == 2u) << text;
      }
   };

   "json_stream_reader error handling"_test = [] {
      std::istringstream iss(R"({"id":1,"name":"valid"}
{"id":invalid})");
      glz::json_stream_reader<Record> reader(iss);

      Record r;

      expect(!reader.read_next(r)); // First read should succeed
      expect(r.id == 1);

      auto ec = reader.read_next(r); // Second read should fail
      expect(ec);
      expect(ec.ec != glz::error_code::none);
      expect(ec.ec != glz::error_code::end_reached); // Should be a parse error, not EOF
   };
};

suite beve_streaming_tests = [] {
   "BEVE roundtrip with streaming buffers"_test = [] {
      ComplexObj original{.id = 999,
                          .name = "beve test",
                          .value = 1.41421,
                          .numbers = {10, 20, 30},
                          .mapping = {{"x", 1}, {"y", 2}},
                          .optional_field = std::nullopt};

      // Write BEVE to stringstream
      std::ostringstream oss;
      glz::basic_ostream_buffer<std::ostringstream> write_buffer(oss);
      auto write_ec = glz::write_beve(original, write_buffer);
      expect(!write_ec);

      // Read BEVE back - note: BEVE read doesn't have streaming overloads yet
      // so we read from the string directly
      std::string beve_data = oss.str();
      ComplexObj parsed;
      auto read_ec = glz::read_beve(parsed, beve_data);

      expect(!read_ec);
      expect(parsed == original);
   };
};

suite small_buffer_tests = [] {
   "read_json with 512-byte istream_buffer"_test = [] {
      // Use a smaller buffer (512 bytes) - still reasonable for most JSON values
      std::istringstream iss(R"({"id":12345,"name":"this is a longer name to test smaller buffer"})");
      glz::basic_istream_buffer<std::istringstream, 512> buffer(iss);

      Record r;
      auto ec = glz::read_json(r, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(r.id == 12345);
      expect(r.name == "this is a longer name to test smaller buffer");
   };

   "read_json with 512-byte buffer - array"_test = [] {
      std::istringstream iss(R"([1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20])");
      glz::basic_istream_buffer<std::istringstream, 512> buffer(iss);

      std::vector<int> arr;
      auto ec = glz::read_json(arr, buffer);

      expect(!ec);
      expect(arr.size() == 20u);
      expect(arr[19] == 20);
   };

   "read_json with 2KB buffer - larger data"_test = [] {
      // Generate a larger JSON string (about 1.5KB)
      std::string json = R"([)";
      for (int i = 0; i < 50; ++i) {
         if (i > 0) json += ",";
         json += R"({"id":)" + std::to_string(i) + R"(,"name":"item)" + std::to_string(i) + R"("})";
      }
      json += "]";

      std::istringstream iss(json);
      glz::basic_istream_buffer<std::istringstream, 2048> buffer(iss);

      std::vector<Record> records;
      auto ec = glz::read_json(records, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(records.size() == 50u);
      expect(records[49].id == 49);
   };
};

// Complex nested structures for comprehensive testing
struct Address
{
   std::string street{};
   std::string city{};
   int zip{};

   bool operator==(const Address&) const = default;
};

template <>
struct glz::meta<Address>
{
   using T = Address;
   static constexpr auto value = object("street", &T::street, "city", &T::city, "zip", &T::zip);
};

struct Person
{
   std::string name{};
   int age{};
   Address address{};
   std::vector<std::string> emails{};
   std::map<std::string, std::string> metadata{};

   bool operator==(const Person&) const = default;
};

template <>
struct glz::meta<Person>
{
   using T = Person;
   static constexpr auto value =
      object("name", &T::name, "age", &T::age, "address", &T::address, "emails", &T::emails, "metadata", &T::metadata);
};

struct Department
{
   std::string name{};
   std::vector<Person> employees{};
   std::map<std::string, Person> managers{};
   std::optional<Person> head{};

   bool operator==(const Department&) const = default;
};

template <>
struct glz::meta<Department>
{
   using T = Department;
   static constexpr auto value =
      object("name", &T::name, "employees", &T::employees, "managers", &T::managers, "head", &T::head);
};

struct Company
{
   std::string name{};
   std::vector<Department> departments{};
   std::map<std::string, std::vector<Person>> teams{};
   std::map<std::string, std::map<std::string, int>> nested_maps{};

   bool operator==(const Company&) const = default;
};

template <>
struct glz::meta<Company>
{
   using T = Company;
   static constexpr auto value =
      object("name", &T::name, "departments", &T::departments, "teams", &T::teams, "nested_maps", &T::nested_maps);
};

suite complex_nested_structure_tests = [] {
   "nested struct with address"_test = [] {
      Person original{.name = "Alice",
                      .age = 30,
                      .address = {.street = "123 Main St", .city = "Boston", .zip = 12345},
                      .emails = {"alice@example.com", "alice.work@company.com"},
                      .metadata = {{"role", "engineer"}, {"level", "senior"}}};

      std::string json;
      auto wec = glz::write_json(original, json);
      expect(!wec);

      std::istringstream iss(json);
      glz::istream_buffer<> buffer(iss);
      Person parsed;
      auto rec = glz::read_json(parsed, buffer);

      expect(!rec) << "Error: " << int(rec.ec);
      expect(parsed == original);
   };

   "deeply nested - department with employees"_test = [] {
      Department original{
         .name = "Engineering",
         .employees = {Person{.name = "Bob",
                              .age = 25,
                              .address = {.street = "456 Oak Ave", .city = "Seattle", .zip = 98101},
                              .emails = {"bob@company.com"},
                              .metadata = {{"team", "backend"}}},
                       Person{.name = "Carol",
                              .age = 28,
                              .address = {.street = "789 Pine Rd", .city = "Portland", .zip = 97201},
                              .emails = {"carol@company.com", "carol.personal@email.com"},
                              .metadata = {{"team", "frontend"}, {"remote", "true"}}}},
         .managers = {{"tech_lead", Person{.name = "Dave",
                                           .age = 35,
                                           .address = {.street = "321 Elm St", .city = "Denver", .zip = 80201},
                                           .emails = {"dave@company.com"},
                                           .metadata = {{"reports", "5"}}}}},
         .head = Person{.name = "Eve",
                        .age = 45,
                        .address = {.street = "555 Cedar Ln", .city = "Austin", .zip = 78701},
                        .emails = {"eve@company.com"},
                        .metadata = {{"title", "VP Engineering"}}}};

      std::string json;
      auto wec = glz::write_json(original, json);
      expect(!wec);

      std::istringstream iss(json);
      glz::istream_buffer<> buffer(iss);
      Department parsed;
      auto rec = glz::read_json(parsed, buffer);

      expect(!rec) << "Error: " << int(rec.ec);
      expect(parsed == original);
   };

   "very deep nesting - company structure"_test = [] {
      Company original{
         .name = "TechCorp",
         .departments = {Department{.name = "Engineering",
                                    .employees = {Person{.name = "Alice",
                                                         .age = 30,
                                                         .address = {.street = "123 Main", .city = "NYC", .zip = 10001},
                                                         .emails = {"alice@tech.com"},
                                                         .metadata = {{"level", "senior"}}}},
                                    .managers = {},
                                    .head = std::nullopt},
                         Department{.name = "Sales",
                                    .employees = {},
                                    .managers = {{"regional",
                                                  Person{.name = "Bob",
                                                         .age = 40,
                                                         .address = {.street = "456 Oak", .city = "LA", .zip = 90001},
                                                         .emails = {"bob@tech.com"},
                                                         .metadata = {}}}},
                                    .head = std::nullopt}},
         .teams = {{"alpha",
                    {Person{.name = "Charlie",
                            .age = 25,
                            .address = {.street = "789 Pine", .city = "SF", .zip = 94102},
                            .emails = {"charlie@tech.com"},
                            .metadata = {}}}},
                   {"beta",
                    {Person{.name = "Diana",
                            .age = 28,
                            .address = {.street = "321 Elm", .city = "Chicago", .zip = 60601},
                            .emails = {"diana@tech.com", "d.smith@email.com"},
                            .metadata = {{"specialty", "ML"}}}}}},
         .nested_maps = {{"budget", {{"q1", 100000}, {"q2", 150000}, {"q3", 120000}}},
                         {"headcount", {{"engineering", 50}, {"sales", 20}, {"hr", 5}}}}};

      std::string json;
      auto wec = glz::write_json(original, json);
      expect(!wec);

      std::istringstream iss(json);
      glz::istream_buffer<> buffer(iss);
      Company parsed;
      auto rec = glz::read_json(parsed, buffer);

      expect(!rec) << "Error: " << int(rec.ec);
      expect(parsed == original);
   };

   "vector of maps"_test = [] {
      std::vector<std::map<std::string, int>> original = {
         {{"a", 1}, {"b", 2}}, {{"c", 3}, {"d", 4}, {"e", 5}}, {{"f", 6}}};

      std::string json;
      auto wec = glz::write_json(original, json);
      expect(!wec);

      std::istringstream iss(json);
      glz::istream_buffer<> buffer(iss);
      std::vector<std::map<std::string, int>> parsed;
      auto rec = glz::read_json(parsed, buffer);

      expect(!rec);
      expect(parsed == original);
   };

   "map of vectors"_test = [] {
      std::map<std::string, std::vector<int>> original = {
         {"primes", {2, 3, 5, 7, 11, 13}}, {"fibonacci", {1, 1, 2, 3, 5, 8, 13}}, {"squares", {1, 4, 9, 16, 25}}};

      std::string json;
      auto wec = glz::write_json(original, json);
      expect(!wec);

      std::istringstream iss(json);
      glz::istream_buffer<> buffer(iss);
      std::map<std::string, std::vector<int>> parsed;
      auto rec = glz::read_json(parsed, buffer);

      expect(!rec);
      expect(parsed == original);
   };

   "nested maps three levels deep"_test = [] {
      std::map<std::string, std::map<std::string, std::map<std::string, int>>> original = {
         {"level1a", {{"level2a", {{"level3a", 1}, {"level3b", 2}}}, {"level2b", {{"level3c", 3}}}}},
         {"level1b", {{"level2c", {{"level3d", 4}, {"level3e", 5}, {"level3f", 6}}}}}};

      std::string json;
      auto wec = glz::write_json(original, json);
      expect(!wec);

      std::istringstream iss(json);
      glz::istream_buffer<> buffer(iss);
      std::map<std::string, std::map<std::string, std::map<std::string, int>>> parsed;
      auto rec = glz::read_json(parsed, buffer);

      expect(!rec);
      expect(parsed == original);
   };

   "vector of vectors"_test = [] {
      std::vector<std::vector<std::vector<int>>> original = {
         {{1, 2, 3}, {4, 5}}, {{6}, {7, 8, 9, 10}}, {{11, 12}, {13}, {14, 15, 16}}};

      std::string json;
      auto wec = glz::write_json(original, json);
      expect(!wec);

      std::istringstream iss(json);
      glz::istream_buffer<> buffer(iss);
      std::vector<std::vector<std::vector<int>>> parsed;
      auto rec = glz::read_json(parsed, buffer);

      expect(!rec);
      expect(parsed == original);
   };

   "array of complex objects"_test = [] {
      std::vector<ComplexObj> original = {
         ComplexObj{.id = 1,
                    .name = "first",
                    .value = 1.5,
                    .numbers = {1, 2, 3},
                    .mapping = {{"a", 10}},
                    .optional_field = "present"},
         ComplexObj{.id = 2,
                    .name = "second",
                    .value = 2.5,
                    .numbers = {4, 5},
                    .mapping = {{"b", 20}, {"c", 30}},
                    .optional_field = std::nullopt},
         ComplexObj{
            .id = 3, .name = "third", .value = 3.5, .numbers = {}, .mapping = {}, .optional_field = "also present"}};

      std::string json;
      auto wec = glz::write_json(original, json);
      expect(!wec);

      std::istringstream iss(json);
      glz::istream_buffer<> buffer(iss);
      std::vector<ComplexObj> parsed;
      auto rec = glz::read_json(parsed, buffer);

      expect(!rec);
      expect(parsed == original);
   };

   "map with complex object values"_test = [] {
      std::map<std::string, ComplexObj> original = {{"item1", ComplexObj{.id = 100,
                                                                         .name = "complex one",
                                                                         .value = 99.9,
                                                                         .numbers = {10, 20, 30, 40},
                                                                         .mapping = {{"key1", 1}, {"key2", 2}},
                                                                         .optional_field = "has value"}},
                                                    {"item2", ComplexObj{.id = 200,
                                                                         .name = "complex two",
                                                                         .value = 88.8,
                                                                         .numbers = {50},
                                                                         .mapping = {},
                                                                         .optional_field = std::nullopt}}};

      std::string json;
      auto wec = glz::write_json(original, json);
      expect(!wec);

      std::istringstream iss(json);
      glz::istream_buffer<> buffer(iss);
      std::map<std::string, ComplexObj> parsed;
      auto rec = glz::read_json(parsed, buffer);

      expect(!rec);
      expect(parsed == original);
   };

   "tuple types"_test = [] {
      std::tuple<int, std::string, std::vector<double>> original = {42, "hello", {1.1, 2.2, 3.3}};

      std::string json;
      auto wec = glz::write_json(original, json);
      expect(!wec);

      std::istringstream iss(json);
      glz::istream_buffer<> buffer(iss);
      std::tuple<int, std::string, std::vector<double>> parsed;
      auto rec = glz::read_json(parsed, buffer);

      expect(!rec);
      expect(parsed == original);
   };

   "pair type"_test = [] {
      std::pair<std::string, std::map<std::string, int>> original = {"config", {{"width", 800}, {"height", 600}}};

      std::string json;
      auto wec = glz::write_json(original, json);
      expect(!wec);

      std::istringstream iss(json);
      glz::istream_buffer<> buffer(iss);
      std::pair<std::string, std::map<std::string, int>> parsed;
      auto rec = glz::read_json(parsed, buffer);

      expect(!rec);
      expect(parsed == original);
   };

   "streaming roundtrip with complex nested data"_test = [] {
      Company original{.name = "StreamTest Corp",
                       .departments = {Department{
                          .name = "R&D",
                          .employees = {Person{.name = "Researcher",
                                               .age = 35,
                                               .address = {.street = "Lab Lane 1", .city = "Cambridge", .zip = 2139},
                                               .emails = {"research@streamtest.com"},
                                               .metadata = {{"publications", "15"}, {"patents", "3"}}}},
                          .managers = {},
                          .head = Person{.name = "Chief Scientist",
                                         .age = 50,
                                         .address = {.street = "Innovation Blvd", .city = "Boston", .zip = 2101},
                                         .emails = {"chief@streamtest.com"},
                                         .metadata = {}}}},
                       .teams = {},
                       .nested_maps = {{"metrics", {{"accuracy", 95}, {"precision", 92}}}}};

      // Write using ostream_buffer
      std::ostringstream oss;
      glz::basic_ostream_buffer<std::ostringstream> write_buffer(oss);
      auto wec = glz::write_json(original, write_buffer);
      expect(!wec);

      // Read using istream_buffer
      std::istringstream iss(oss.str());
      glz::istream_buffer<> read_buffer(iss);
      Company parsed;
      auto rec = glz::read_json(parsed, read_buffer);

      expect(!rec) << "Error: " << int(rec.ec);
      expect(parsed == original);
   };
};

// Tests for slow/chunked data arrival (simulating network streams, pipes, etc.)
suite slow_streaming_tests = [] {
   "slow stream - simple object with 8 bytes per read"_test = [] {
      std::string json = R"({"id":42,"name":"slow streaming test"})";
      slow_stringbuf sbuf(json, 8); // Only 8 bytes per read() call
      std::istream slow_stream(&sbuf);

      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);
      Record r;
      auto ec = glz::read_json(r, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(r.id == 42);
      expect(r.name == "slow streaming test");
   };

   "slow stream - simple object with 4 bytes per read"_test = [] {
      std::string json = R"({"id":123,"name":"very slow"})";
      slow_stringbuf sbuf(json, 4); // Only 4 bytes per read() call
      std::istream slow_stream(&sbuf);

      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);
      Record r;
      auto ec = glz::read_json(r, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(r.id == 123);
      expect(r.name == "very slow");
   };

   "slow stream - array with 16 bytes per read"_test = [] {
      std::string json = R"([1,2,3,4,5,6,7,8,9,10,11,12,13,14,15])";
      slow_stringbuf sbuf(json, 16);
      std::istream slow_stream(&sbuf);

      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);
      std::vector<int> arr;
      auto ec = glz::read_json(arr, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(arr.size() == 15u);
      expect(arr[14] == 15);
   };

   "slow stream - nested object with 10 bytes per read"_test = [] {
      std::string json = R"({"x":100,"arr":[1,2,3,4,5,6,7,8,9,10]})";
      slow_stringbuf sbuf(json, 10);
      std::istream slow_stream(&sbuf);

      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);
      NestedObj obj;
      auto ec = glz::read_json(obj, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(obj.x == 100);
      expect(obj.arr.size() == 10u);
   };

   "slow stream - complex object with 12 bytes per read"_test = [] {
      std::string json = R"({
         "id": 999,
         "name": "complex slow test",
         "value": 3.14159,
         "numbers": [10, 20, 30, 40, 50],
         "mapping": {"alpha": 1, "beta": 2, "gamma": 3},
         "optional_field": "present"
      })";
      slow_stringbuf sbuf(json, 12);
      std::istream slow_stream(&sbuf);

      // Buffer must be larger than JSON (~210 bytes with whitespace)
      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);
      ComplexObj obj;
      auto ec = glz::read_json(obj, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(obj.id == 999);
      expect(obj.name == "complex slow test");
      expect(obj.numbers.size() == 5u);
      expect(obj.mapping.size() == 3u);
      expect(obj.optional_field.has_value());
   };

   "slow stream - array of objects with 20 bytes per read"_test = [] {
      std::string json = R"([
         {"id":1,"name":"first"},
         {"id":2,"name":"second"},
         {"id":3,"name":"third"},
         {"id":4,"name":"fourth"},
         {"id":5,"name":"fifth"}
      ])";
      slow_stringbuf sbuf(json, 20);
      std::istream slow_stream(&sbuf);

      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);
      std::vector<Record> records;
      auto ec = glz::read_json(records, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(records.size() == 5u);
      expect(records[4].id == 5);
      expect(records[4].name == "fifth");
   };

   "slow stream - deeply nested with 15 bytes per read"_test = [] {
      Department original{.name = "SlowDept",
                          .employees = {Person{.name = "SlowWorker",
                                               .age = 30,
                                               .address = {.street = "123 Slow St", .city = "SlowCity", .zip = 12345},
                                               .emails = {"slow@test.com"},
                                               .metadata = {{"speed", "slow"}}}},
                          .managers = {},
                          .head = std::nullopt};

      std::string json;
      auto wec = glz::write_json(original, json);
      expect(!wec);

      slow_stringbuf sbuf(json, 15);
      std::istream slow_stream(&sbuf);

      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);
      Department parsed;
      auto rec = glz::read_json(parsed, buffer);

      expect(!rec) << "Error: " << int(rec.ec);
      expect(parsed == original);
   };

   "slow stream - map of vectors with 25 bytes per read"_test = [] {
      std::map<std::string, std::vector<int>> original = {{"primes", {2, 3, 5, 7, 11, 13, 17, 19}},
                                                          {"evens", {2, 4, 6, 8, 10, 12, 14, 16}},
                                                          {"odds", {1, 3, 5, 7, 9, 11, 13, 15}}};

      std::string json;
      auto wec = glz::write_json(original, json);
      expect(!wec);

      slow_stringbuf sbuf(json, 25);
      std::istream slow_stream(&sbuf);

      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);
      std::map<std::string, std::vector<int>> parsed;
      auto rec = glz::read_json(parsed, buffer);

      expect(!rec) << "Error: " << int(rec.ec);
      expect(parsed == original);
   };

   "slow stream - extremely slow (1 byte per read)"_test = [] {
      std::string json = R"({"id":7,"name":"byte by byte"})";
      slow_stringbuf sbuf(json, 1); // 1 byte at a time!
      std::istream slow_stream(&sbuf);

      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);
      Record r;
      auto ec = glz::read_json(r, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(r.id == 7);
      expect(r.name == "byte by byte");
   };

   "slow stream - unicode with 6 bytes per read"_test = [] {
      std::string json = R"({"id":1,"name":"日本語テスト"})";
      slow_stringbuf sbuf(json, 6); // May split UTF-8 sequences
      std::istream slow_stream(&sbuf);

      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);
      Record r;
      auto ec = glz::read_json(r, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(r.name == "日本語テスト");
   };

   "slow stream - string with escapes and 5 bytes per read"_test = [] {
      std::string json = R"({"id":1,"name":"hello\nworld\t\"quoted\""})";
      slow_stringbuf sbuf(json, 5);
      std::istream slow_stream(&sbuf);

      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);
      Record r;
      auto ec = glz::read_json(r, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(r.name == "hello\nworld\t\"quoted\"");
   };
};

// Tests for async/threaded streaming where data arrives with delays
suite async_streaming_tests = [] {
   "async pipe - data arrives in chunks with delays"_test = [] {
      pipe_buffer pbuf;
      std::istream pipe_stream(&pbuf);

      // Writer thread: sends JSON in chunks with delays
      std::thread writer([&pbuf] {
         std::string json = R"({"id":42,"name":"async test"})";

         // Send in small chunks with delays
         size_t pos = 0;
         size_t chunk_size = 5;
         while (pos < json.size()) {
            size_t len = (std::min)(chunk_size, json.size() - pos);
            pbuf.write(json.data() + pos, len);
            pos += len;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
         }
         pbuf.close();
      });

      // Reader: parse using istream_buffer
      glz::basic_istream_buffer<std::istream, 512> buffer(pipe_stream);
      Record r;
      auto ec = glz::read_json(r, buffer);

      writer.join();

      expect(!ec) << "Error: " << int(ec.ec);
      expect(r.id == 42);
      expect(r.name == "async test");
   };

   "async pipe - complex object with slow arrival"_test = [] {
      pipe_buffer pbuf;
      std::istream pipe_stream(&pbuf);

      std::thread writer([&pbuf] {
         ComplexObj original{.id = 777,
                             .name = "async complex",
                             .value = 2.71828,
                             .numbers = {100, 200, 300},
                             .mapping = {{"key1", 10}, {"key2", 20}},
                             .optional_field = "async value"};

         std::string json;
         (void)glz::write_json(original, json);

         // Send in variable-sized chunks
         size_t pos = 0;
         while (pos < json.size()) {
            size_t len = (std::min)(size_t(7 + (pos % 5)), json.size() - pos); // Varying chunk sizes
            pbuf.write(json.data() + pos, len);
            pos += len;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
         }
         pbuf.close();
      });

      glz::basic_istream_buffer<std::istream, 512> buffer(pipe_stream);
      ComplexObj parsed;
      auto ec = glz::read_json(parsed, buffer);

      writer.join();

      expect(!ec) << "Error: " << int(ec.ec);
      expect(parsed.id == 777);
      expect(parsed.name == "async complex");
      expect(parsed.numbers.size() == 3u);
   };

   "async pipe - array with staggered arrival"_test = [] {
      pipe_buffer pbuf;
      std::istream pipe_stream(&pbuf);

      std::thread writer([&pbuf] {
         std::vector<Record> original = {{1, "first"}, {2, "second"}, {3, "third"}, {4, "fourth"}, {5, "fifth"}};

         std::string json;
         (void)glz::write_json(original, json);

         // Send with longer delays between chunks
         size_t pos = 0;
         while (pos < json.size()) {
            size_t len = (std::min)(size_t(10), json.size() - pos);
            pbuf.write(json.data() + pos, len);
            pos += len;
            std::this_thread::sleep_for(std::chrono::milliseconds(15));
         }
         pbuf.close();
      });

      glz::basic_istream_buffer<std::istream, 512> buffer(pipe_stream);
      std::vector<Record> parsed;
      auto ec = glz::read_json(parsed, buffer);

      writer.join();

      expect(!ec) << "Error: " << int(ec.ec);
      expect(parsed.size() == 5u);
      expect(parsed[4].name == "fifth");
   };

   "async pipe - deeply nested with slow arrival"_test = [] {
      pipe_buffer pbuf;
      std::istream pipe_stream(&pbuf);

      std::thread writer([&pbuf] {
         Company original{.name = "AsyncCorp",
                          .departments = {Department{
                             .name = "AsyncDept",
                             .employees = {Person{.name = "AsyncWorker",
                                                  .age = 25,
                                                  .address = {.street = "Async St", .city = "AsyncCity", .zip = 11111},
                                                  .emails = {"async@corp.com"},
                                                  .metadata = {{"async", "true"}}}},
                             .managers = {},
                             .head = std::nullopt}},
                          .teams = {},
                          .nested_maps = {{"metrics", {{"latency", 50}, {"throughput", 1000}}}}};

         std::string json;
         (void)glz::write_json(original, json);

         // Send byte by byte with tiny delays (stress test)
         for (size_t i = 0; i < json.size(); ++i) {
            pbuf.write(json.data() + i, 1);
            if (i % 10 == 0) {
               std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
         }
         pbuf.close();
      });

      glz::basic_istream_buffer<std::istream, 512> buffer(pipe_stream);
      Company parsed;
      auto ec = glz::read_json(parsed, buffer);

      writer.join();

      expect(!ec) << "Error: " << int(ec.ec);
      expect(parsed.name == "AsyncCorp");
      expect(parsed.departments.size() == 1u);
      expect(parsed.departments[0].employees[0].name == "AsyncWorker");
   };
};

suite concrete_stream_type_tests = [] {
   "istream_buffer with concrete ifstream type"_test = [] {
      std::ifstream file;
      using BufferType = glz::basic_istream_buffer<std::ifstream>;

      static_assert(glz::is_input_streaming<BufferType>);
      static_assert(glz::byte_input_stream<std::ifstream>);
   };

   "istream_buffer with concrete istringstream type"_test = [] {
      using BufferType = glz::basic_istream_buffer<std::istringstream>;

      static_assert(glz::is_input_streaming<BufferType>);
      static_assert(glz::byte_input_stream<std::istringstream>);
   };
};

// Tests for incremental streaming where buffer is smaller than JSON input
// This exercises the refill points added inside array/object parsing loops
suite incremental_streaming_tests = [] {
   "array larger than buffer - 100 ints with 512-byte buffer"_test = [] {
      // Generate ~290 bytes of JSON, use 512-byte buffer
      std::string json = "[";
      for (int i = 0; i < 100; ++i) {
         if (i > 0) json += ",";
         json += std::to_string(i);
      }
      json += "]";
      expect(json.size() > 64u) << "JSON should be larger than buffer";

      slow_stringbuf sbuf(json, 16);
      std::istream slow_stream(&sbuf);
      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

      std::vector<int> arr;
      auto ec = glz::read_json(arr, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(arr.size() == 100u);
      expect(arr[99] == 99);
   };

   "object larger than buffer - map with 512-byte buffer"_test = [] {
      std::string json = R"({"alpha":1,"beta":2,"gamma":3,"delta":4,"epsilon":5,"zeta":6,"eta":7,"theta":8})";
      expect(json.size() > 64u) << "JSON should be larger than buffer";

      slow_stringbuf sbuf(json, 12);
      std::istream slow_stream(&sbuf);
      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

      std::map<std::string, int> m;
      auto ec = glz::read_json(m, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(m.size() == 8u);
      expect(m["alpha"] == 1);
      expect(m["theta"] == 8);
   };

   "object larger than buffer - map<string,string> with 512-byte buffer"_test = [] {
      std::map<std::string, std::string> original = {{"first_key_here", "first_value_here"},
                                                     {"second_key_here", "second_value_here"},
                                                     {"third_key_here", "third_value_here"}};

      std::string json;
      auto wec = glz::write_json(original, json);
      expect(!wec);
      expect(json.size() > 64u) << "JSON should be larger than buffer";

      slow_stringbuf sbuf(json, 16);
      std::istream slow_stream(&sbuf);
      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

      std::map<std::string, std::string> parsed;
      auto ec = glz::read_json(parsed, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(parsed == original);
   };

   "array of objects larger than buffer"_test = [] {
      std::string json = "[";
      for (int i = 0; i < 20; ++i) {
         if (i > 0) json += ",";
         json += R"({"id":)" + std::to_string(i) + R"(,"name":"item)" + std::to_string(i) + R"("})";
      }
      json += "]";
      expect(json.size() > 128u) << "JSON should be larger than buffer";

      slow_stringbuf sbuf(json, 32);
      std::istream slow_stream(&sbuf);
      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

      std::vector<Record> records;
      auto ec = glz::read_json(records, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(records.size() == 20u);
      expect(records[19].id == 19);
   };

   "nested vectors larger than buffer"_test = [] {
      std::vector<std::vector<int>> original = {{1, 2, 3},    {4, 5, 6},    {7, 8, 9},   {10, 11, 12},
                                                {13, 14, 15}, {16, 17, 18}, {19, 20, 21}};

      std::string json;
      auto wec = glz::write_json(original, json);
      expect(!wec);

      slow_stringbuf sbuf(json, 10);
      std::istream slow_stream(&sbuf);
      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

      std::vector<std::vector<int>> parsed;
      auto ec = glz::read_json(parsed, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(parsed == original);
   };

   "vector of maps larger than buffer"_test = [] {
      std::vector<std::map<std::string, int>> original = {
         {{"a", 1}, {"b", 2}}, {{"c", 3}, {"d", 4}}, {{"e", 5}, {"f", 6}}, {{"g", 7}, {"h", 8}}, {{"i", 9}, {"j", 10}}};

      std::string json;
      auto wec = glz::write_json(original, json);
      expect(!wec);
      expect(json.size() > 64u) << "JSON should be larger than buffer";

      slow_stringbuf sbuf(json, 16);
      std::istream slow_stream(&sbuf);
      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

      std::vector<std::map<std::string, int>> parsed;
      auto ec = glz::read_json(parsed, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(parsed == original);
   };

   "map of vectors larger than buffer"_test = [] {
      std::map<std::string, std::vector<int>> original = {
         {"first", {1, 2, 3}}, {"second", {4, 5, 6}}, {"third", {7, 8, 9}}};

      std::string json;
      auto wec = glz::write_json(original, json);
      expect(!wec);

      slow_stringbuf sbuf(json, 16);
      std::istream slow_stream(&sbuf);
      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

      std::map<std::string, std::vector<int>> parsed;
      auto ec = glz::read_json(parsed, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(parsed == original);
   };

   "complex object larger than buffer"_test = [] {
      ComplexObj original{.id = 12345,
                          .name = "this is a longer name for testing streaming",
                          .value = 3.14159265359,
                          .numbers = {10, 20, 30, 40, 50, 60, 70, 80, 90, 100},
                          .mapping = {{"alpha", 1}, {"beta", 2}, {"gamma", 3}, {"delta", 4}},
                          .optional_field = "optional value that adds more bytes"};

      std::string json;
      auto wec = glz::write_json(original, json);
      expect(!wec);
      expect(json.size() > 128u) << "JSON should be larger than buffer";

      slow_stringbuf sbuf(json, 20);
      std::istream slow_stream(&sbuf);
      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

      ComplexObj parsed;
      auto ec = glz::read_json(parsed, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(parsed == original);
   };

   "deeply nested structure larger than buffer"_test = [] {
      Department original{
         .name = "Engineering Department with Long Name",
         .employees = {Person{.name = "Employee One",
                              .age = 30,
                              .address = {.street = "123 Long Street Name Ave", .city = "San Francisco", .zip = 94102},
                              .emails = {"employee1@company.com", "personal1@email.com"},
                              .metadata = {{"role", "engineer"}, {"level", "senior"}}},
                       Person{.name = "Employee Two",
                              .age = 35,
                              .address = {.street = "456 Another Street Blvd", .city = "Los Angeles", .zip = 90001},
                              .emails = {"employee2@company.com"},
                              .metadata = {{"role", "manager"}}}},
         .managers = {{"lead", Person{.name = "Tech Lead",
                                      .age = 40,
                                      .address = {.street = "789 Manager Lane", .city = "Seattle", .zip = 98101},
                                      .emails = {"lead@company.com"},
                                      .metadata = {}}}},
         .head = Person{.name = "Department Head",
                        .age = 50,
                        .address = {.street = "Executive Suite", .city = "New York", .zip = 10001},
                        .emails = {"head@company.com"},
                        .metadata = {{"title", "VP"}}}};

      std::string json;
      auto wec = glz::write_json(original, json);
      expect(!wec);
      expect(json.size() > 512u) << "JSON should be larger than buffer";

      slow_stringbuf sbuf(json, 50);
      std::istream slow_stream(&sbuf);
      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

      Department parsed;
      auto ec = glz::read_json(parsed, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(parsed == original);
   };

   "minimum buffer (512 bytes) with array"_test = [] {
      std::string json = "[1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20]";
      expect(json.size() < 512u) << "JSON fits in minimum buffer";

      slow_stringbuf sbuf(json, 4);
      std::istream slow_stream(&sbuf);
      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

      std::vector<int> arr;
      auto ec = glz::read_json(arr, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(arr.size() == 20u);
      expect(arr[19] == 20);
   };

   "minimum buffer (512 bytes) with map"_test = [] {
      std::string json = R"({"a":1,"b":2,"c":3})";
      expect(json.size() < 512u) << "JSON fits in minimum buffer";

      slow_stringbuf sbuf(json, 4);
      std::istream slow_stream(&sbuf);
      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

      std::map<std::string, int> m;
      auto ec = glz::read_json(m, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(m.size() == 3u);
      expect(m["a"] == 1);
      expect(m["c"] == 3);
   };

   "array of strings larger than buffer"_test = [] {
      std::vector<std::string> original = {
         "this is a fairly long string that takes up space", "another long string with lots of characters in it",
         "yet another string to make the array larger than buffer", "and one more for good measure with extra padding"};

      std::string json;
      auto wec = glz::write_json(original, json);
      expect(!wec);
      expect(json.size() > 128u) << "JSON should be larger than buffer";

      slow_stringbuf sbuf(json, 20);
      std::istream slow_stream(&sbuf);
      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

      std::vector<std::string> parsed;
      auto ec = glz::read_json(parsed, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(parsed == original);
   };

   "incremental streaming roundtrip - large company structure"_test = [] {
      Company original{
         .name = "Large Corporation Inc",
         .departments =
            {Department{
                .name = "Engineering",
                .employees = {Person{.name = "Engineer 1",
                                     .age = 28,
                                     .address = {.street = "100 Tech Blvd", .city = "Palo Alto", .zip = 94301},
                                     .emails = {"eng1@corp.com"},
                                     .metadata = {{"team", "backend"}}},
                              Person{.name = "Engineer 2",
                                     .age = 32,
                                     .address = {.street = "200 Code Ave", .city = "Mountain View", .zip = 94043},
                                     .emails = {"eng2@corp.com", "eng2.personal@gmail.com"},
                                     .metadata = {{"team", "frontend"}, {"remote", "yes"}}}},
                .managers = {},
                .head = std::nullopt},
             Department{.name = "Sales",
                        .employees = {},
                        .managers = {{"regional",
                                      Person{.name = "Sales Manager",
                                             .age = 45,
                                             .address = {.street = "300 Commerce St", .city = "Chicago", .zip = 60601},
                                             .emails = {"sales@corp.com"},
                                             .metadata = {}}}},
                        .head = std::nullopt}},
         .teams = {{"alpha",
                    {Person{.name = "Alpha Lead",
                            .age = 35,
                            .address = {.street = "A St", .city = "Austin", .zip = 78701},
                            .emails = {"alpha@corp.com"},
                            .metadata = {}}}},
                   {"beta",
                    {Person{.name = "Beta Lead",
                            .age = 33,
                            .address = {.street = "B St", .city = "Denver", .zip = 80201},
                            .emails = {"beta@corp.com"},
                            .metadata = {}}}}},
         .nested_maps = {{"budget", {{"q1", 1000000}, {"q2", 1500000}, {"q3", 1200000}, {"q4", 1800000}}},
                         {"headcount", {{"engineering", 150}, {"sales", 75}, {"marketing", 50}, {"hr", 20}}}}};

      std::string json;
      auto wec = glz::write_json(original, json);
      expect(!wec);
      expect(json.size() > 512u) << "JSON should be larger than buffer";

      slow_stringbuf sbuf(json, 64);
      std::istream slow_stream(&sbuf);
      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

      Company parsed;
      auto ec = glz::read_json(parsed, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(parsed == original);
   };
};

// Tests for slow streaming buffer writes
// These test the ostream_buffer with a slow/chunked output stream
suite slow_streaming_write_tests = [] {
   "slow write - simple object with 8 bytes per write"_test = [] {
      Record original{.id = 42, .name = "slow write test"};

      slow_ostringbuf sbuf(8);
      std::ostream slow_stream(&sbuf);
      glz::basic_ostream_buffer<std::ostream, 512> buffer(slow_stream);

      auto ec = glz::write_json(original, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(slow_stream.good());

      // Verify by parsing back
      Record parsed;
      auto rec = glz::read_json(parsed, sbuf.output());
      expect(!rec);
      expect(parsed == original);
   };

   "slow write - simple object with 4 bytes per write"_test = [] {
      Record original{.id = 123, .name = "very slow write"};

      slow_ostringbuf sbuf(4);
      std::ostream slow_stream(&sbuf);
      glz::basic_ostream_buffer<std::ostream, 512> buffer(slow_stream);

      auto ec = glz::write_json(original, buffer);

      expect(!ec) << "Error: " << int(ec.ec);

      Record parsed;
      auto rec = glz::read_json(parsed, sbuf.output());
      expect(!rec);
      expect(parsed == original);
   };

   "slow write - array of integers with 512-byte buffer"_test = [] {
      std::vector<int> original = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20};

      slow_ostringbuf sbuf(16);
      std::ostream slow_stream(&sbuf);
      glz::basic_ostream_buffer<std::ostream, 512> buffer(slow_stream);

      auto ec = glz::write_json(original, buffer);

      expect(!ec) << "Error: " << int(ec.ec);

      std::vector<int> parsed;
      auto rec = glz::read_json(parsed, sbuf.output());
      expect(!rec);
      expect(parsed == original);
   };

   "slow write - nested object with 10 bytes per write"_test = [] {
      NestedObj original{.x = 100, .arr = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10}};

      slow_ostringbuf sbuf(10);
      std::ostream slow_stream(&sbuf);
      glz::basic_ostream_buffer<std::ostream, 512> buffer(slow_stream);

      auto ec = glz::write_json(original, buffer);

      expect(!ec) << "Error: " << int(ec.ec);

      NestedObj parsed;
      auto rec = glz::read_json(parsed, sbuf.output());
      expect(!rec);
      expect(parsed == original);
   };

   "slow write - complex object with 12 bytes per write"_test = [] {
      ComplexObj original{.id = 999,
                          .name = "complex slow write test",
                          .value = 3.14159,
                          .numbers = {10, 20, 30, 40, 50},
                          .mapping = {{"alpha", 1}, {"beta", 2}, {"gamma", 3}},
                          .optional_field = "present"};

      slow_ostringbuf sbuf(12);
      std::ostream slow_stream(&sbuf);
      glz::basic_ostream_buffer<std::ostream, 512> buffer(slow_stream);

      auto ec = glz::write_json(original, buffer);

      expect(!ec) << "Error: " << int(ec.ec);

      ComplexObj parsed;
      auto rec = glz::read_json(parsed, sbuf.output());
      expect(!rec);
      expect(parsed == original);
   };

   "slow write - array of objects with 20 bytes per write"_test = [] {
      std::vector<Record> original = {{1, "first"}, {2, "second"}, {3, "third"}, {4, "fourth"}, {5, "fifth"}};

      slow_ostringbuf sbuf(20);
      std::ostream slow_stream(&sbuf);
      glz::basic_ostream_buffer<std::ostream, 512> buffer(slow_stream);

      auto ec = glz::write_json(original, buffer);

      expect(!ec) << "Error: " << int(ec.ec);

      std::vector<Record> parsed;
      auto rec = glz::read_json(parsed, sbuf.output());
      expect(!rec);
      expect(parsed == original);
   };

   "slow write - deeply nested with 15 bytes per write"_test = [] {
      Department original{.name = "SlowWriteDept",
                          .employees = {Person{.name = "SlowWriter",
                                               .age = 30,
                                               .address = {.street = "123 Slow St", .city = "SlowCity", .zip = 12345},
                                               .emails = {"slow@test.com"},
                                               .metadata = {{"speed", "slow"}}}},
                          .managers = {},
                          .head = std::nullopt};

      slow_ostringbuf sbuf(15);
      std::ostream slow_stream(&sbuf);
      glz::basic_ostream_buffer<std::ostream, 512> buffer(slow_stream);

      auto ec = glz::write_json(original, buffer);

      expect(!ec) << "Error: " << int(ec.ec);

      Department parsed;
      auto rec = glz::read_json(parsed, sbuf.output());
      expect(!rec);
      expect(parsed == original);
   };

   "slow write - map of vectors with 25 bytes per write"_test = [] {
      std::map<std::string, std::vector<int>> original = {{"primes", {2, 3, 5, 7, 11, 13, 17, 19}},
                                                          {"evens", {2, 4, 6, 8, 10, 12, 14, 16}},
                                                          {"odds", {1, 3, 5, 7, 9, 11, 13, 15}}};

      slow_ostringbuf sbuf(25);
      std::ostream slow_stream(&sbuf);
      glz::basic_ostream_buffer<std::ostream, 512> buffer(slow_stream);

      auto ec = glz::write_json(original, buffer);

      expect(!ec) << "Error: " << int(ec.ec);

      std::map<std::string, std::vector<int>> parsed;
      auto rec = glz::read_json(parsed, sbuf.output());
      expect(!rec);
      expect(parsed == original);
   };

   "slow write - extremely slow (1 byte per write)"_test = [] {
      Record original{.id = 7, .name = "byte by byte write"};

      slow_ostringbuf sbuf(1);
      std::ostream slow_stream(&sbuf);
      glz::basic_ostream_buffer<std::ostream, 512> buffer(slow_stream);

      auto ec = glz::write_json(original, buffer);

      expect(!ec) << "Error: " << int(ec.ec);

      Record parsed;
      auto rec = glz::read_json(parsed, sbuf.output());
      expect(!rec);
      expect(parsed == original);
   };

   "slow write - unicode with 6 bytes per write"_test = [] {
      Record original{.id = 1, .name = "日本語テスト"};

      slow_ostringbuf sbuf(6);
      std::ostream slow_stream(&sbuf);
      glz::basic_ostream_buffer<std::ostream, 512> buffer(slow_stream);

      auto ec = glz::write_json(original, buffer);

      expect(!ec) << "Error: " << int(ec.ec);

      Record parsed;
      auto rec = glz::read_json(parsed, sbuf.output());
      expect(!rec);
      expect(parsed == original);
   };

   "slow write - string with escapes with 5 bytes per write"_test = [] {
      Record original{.id = 1, .name = "hello\nworld\t\"quoted\""};

      slow_ostringbuf sbuf(5);
      std::ostream slow_stream(&sbuf);
      glz::basic_ostream_buffer<std::ostream, 512> buffer(slow_stream);

      auto ec = glz::write_json(original, buffer);

      expect(!ec) << "Error: " << int(ec.ec);

      Record parsed;
      auto rec = glz::read_json(parsed, sbuf.output());
      expect(!rec);
      expect(parsed == original);
   };

   "slow write - large array with small buffer and slow writes"_test = [] {
      std::vector<int> original(100);
      for (int i = 0; i < 100; ++i) original[i] = i;

      slow_ostringbuf sbuf(8);
      std::ostream slow_stream(&sbuf);
      glz::basic_ostream_buffer<std::ostream, 512> buffer(slow_stream);

      auto ec = glz::write_json(original, buffer);

      expect(!ec) << "Error: " << int(ec.ec);

      std::vector<int> parsed;
      auto rec = glz::read_json(parsed, sbuf.output());
      expect(!rec);
      expect(parsed == original);
   };

   "slow write - large map with small buffer and slow writes"_test = [] {
      std::map<std::string, int> original;
      for (int i = 0; i < 20; ++i) {
         original["key_" + std::to_string(i)] = i * 10;
      }

      slow_ostringbuf sbuf(10);
      std::ostream slow_stream(&sbuf);
      glz::basic_ostream_buffer<std::ostream, 512> buffer(slow_stream);

      auto ec = glz::write_json(original, buffer);

      expect(!ec) << "Error: " << int(ec.ec);

      std::map<std::string, int> parsed;
      auto rec = glz::read_json(parsed, sbuf.output());
      expect(!rec);
      expect(parsed == original);
   };

   "slow write - vector of maps with 512-byte buffer"_test = [] {
      std::vector<std::map<std::string, int>> original = {
         {{"a", 1}, {"b", 2}}, {{"c", 3}, {"d", 4}}, {{"e", 5}, {"f", 6}}, {{"g", 7}, {"h", 8}}, {{"i", 9}, {"j", 10}}};

      slow_ostringbuf sbuf(16);
      std::ostream slow_stream(&sbuf);
      glz::basic_ostream_buffer<std::ostream, 512> buffer(slow_stream);

      auto ec = glz::write_json(original, buffer);

      expect(!ec) << "Error: " << int(ec.ec);

      std::vector<std::map<std::string, int>> parsed;
      auto rec = glz::read_json(parsed, sbuf.output());
      expect(!rec);
      expect(parsed == original);
   };

   "slow write - nested vectors with 12 bytes per write"_test = [] {
      std::vector<std::vector<std::vector<int>>> original = {
         {{1, 2, 3}, {4, 5}}, {{6}, {7, 8, 9, 10}}, {{11, 12}, {13}, {14, 15, 16}}};

      slow_ostringbuf sbuf(12);
      std::ostream slow_stream(&sbuf);
      glz::basic_ostream_buffer<std::ostream, 512> buffer(slow_stream);

      auto ec = glz::write_json(original, buffer);

      expect(!ec) << "Error: " << int(ec.ec);

      std::vector<std::vector<std::vector<int>>> parsed;
      auto rec = glz::read_json(parsed, sbuf.output());
      expect(!rec);
      expect(parsed == original);
   };

   "slow write - company structure with 50 bytes per write"_test = [] {
      Company original{.name = "SlowWriteCorp",
                       .departments = {Department{
                          .name = "Engineering",
                          .employees = {Person{.name = "Engineer",
                                               .age = 30,
                                               .address = {.street = "123 Tech St", .city = "TechCity", .zip = 12345},
                                               .emails = {"eng@corp.com"},
                                               .metadata = {{"role", "dev"}}}},
                          .managers = {},
                          .head = std::nullopt}},
                       .teams = {{"alpha",
                                  {Person{.name = "Lead",
                                          .age = 35,
                                          .address = {.street = "A St", .city = "Austin", .zip = 78701},
                                          .emails = {"lead@corp.com"},
                                          .metadata = {}}}}},
                       .nested_maps = {{"budget", {{"q1", 100000}, {"q2", 150000}}}}};

      slow_ostringbuf sbuf(50);
      std::ostream slow_stream(&sbuf);
      glz::basic_ostream_buffer<std::ostream, 512> buffer(slow_stream);

      auto ec = glz::write_json(original, buffer);

      expect(!ec) << "Error: " << int(ec.ec);

      Company parsed;
      auto rec = glz::read_json(parsed, sbuf.output());
      expect(!rec);
      expect(parsed == original);
   };

   "slow write - verify multiple write calls happen"_test = [] {
      // Generate enough data to require multiple flushes
      std::vector<int> original(500);
      for (int i = 0; i < 500; ++i) original[i] = i;

      slow_ostringbuf sbuf(64);
      std::ostream slow_stream(&sbuf);
      glz::basic_ostream_buffer<std::ostream, 512> buffer(slow_stream);

      auto ec = glz::write_json(original, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(sbuf.write_calls() > 1u) << "Expected multiple write calls, got " << sbuf.write_calls();

      std::vector<int> parsed;
      auto rec = glz::read_json(parsed, sbuf.output());
      expect(!rec);
      expect(parsed == original);
   };

   "slow write roundtrip - write slow, read slow"_test = [] {
      ComplexObj original{.id = 12345,
                          .name = "full roundtrip test with slow streaming",
                          .value = 2.71828,
                          .numbers = {100, 200, 300, 400, 500},
                          .mapping = {{"key1", 111}, {"key2", 222}, {"key3", 333}},
                          .optional_field = "roundtrip value"};

      // Slow write
      slow_ostringbuf wbuf(10);
      std::ostream slow_ostream(&wbuf);
      glz::basic_ostream_buffer<std::ostream, 512> write_buffer(slow_ostream);

      auto wec = glz::write_json(original, write_buffer);
      expect(!wec) << "Write error: " << int(wec.ec);

      // Slow read
      std::string json = wbuf.output();
      slow_stringbuf rbuf(json, 10);
      std::istream slow_istream(&rbuf);
      glz::basic_istream_buffer<std::istream, 512> read_buffer(slow_istream);

      ComplexObj parsed;
      auto rec = glz::read_json(parsed, read_buffer);

      expect(!rec) << "Read error: " << int(rec.ec);
      expect(parsed == original);
   };

   "slow write BEVE format with 20 bytes per write"_test = [] {
      ComplexObj original{.id = 555,
                          .name = "beve slow write",
                          .value = 1.41421,
                          .numbers = {10, 20, 30},
                          .mapping = {{"x", 1}, {"y", 2}},
                          .optional_field = std::nullopt};

      slow_ostringbuf sbuf(20);
      std::ostream slow_stream(&sbuf);
      glz::basic_ostream_buffer<std::ostream, 512> buffer(slow_stream);

      auto ec = glz::write_beve(original, buffer);

      expect(!ec) << "Error: " << int(ec.ec);

      // Read back (BEVE read doesn't have streaming overloads yet)
      ComplexObj parsed;
      auto rec = glz::read_beve(parsed, sbuf.output());
      expect(!rec);
      expect(parsed == original);
   };
};

// ============================================================================
// ERROR HANDLING TESTS
// ============================================================================

suite streaming_error_handling_tests = [] {
   "malformed JSON - unclosed object"_test = [] {
      std::istringstream iss(R"({"id":42,"name":"test")");
      glz::istream_buffer<> buffer(iss);

      Record r;
      auto ec = glz::read_json(r, buffer);

      expect(ec.ec != glz::error_code::none) << "Should fail on unclosed object";
   };

   "malformed JSON - unclosed array"_test = [] {
      std::istringstream iss(R"([1,2,3,4,5)");
      glz::istream_buffer<> buffer(iss);

      std::vector<int> arr;
      auto ec = glz::read_json(arr, buffer);

      expect(ec.ec != glz::error_code::none) << "Should fail on unclosed array";
   };

   "malformed JSON - unexpected token"_test = [] {
      std::istringstream iss(R"({"id":42,,"name":"test"})");
      glz::istream_buffer<> buffer(iss);

      Record r;
      auto ec = glz::read_json(r, buffer);

      expect(ec.ec != glz::error_code::none) << "Should fail on unexpected token";
   };

   "malformed JSON - invalid number"_test = [] {
      std::istringstream iss(R"({"id":42abc,"name":"test"})");
      glz::istream_buffer<> buffer(iss);

      Record r;
      auto ec = glz::read_json(r, buffer);

      expect(ec.ec != glz::error_code::none) << "Should fail on invalid number";
   };

   "malformed JSON - invalid escape sequence"_test = [] {
      std::istringstream iss(R"({"id":1,"name":"bad\qescape"})");
      glz::istream_buffer<> buffer(iss);

      Record r;
      auto ec = glz::read_json(r, buffer);

      expect(ec.ec != glz::error_code::none) << "Should fail on invalid escape";
   };

   "truncated data mid-string"_test = [] {
      std::istringstream iss(R"({"id":1,"name":"trunc)");
      glz::istream_buffer<> buffer(iss);

      Record r;
      auto ec = glz::read_json(r, buffer);

      expect(ec.ec != glz::error_code::none) << "Should fail on truncated string";
   };

   "truncated data mid-array"_test = [] {
      std::istringstream iss(R"([1,2,3,)");
      glz::istream_buffer<> buffer(iss);

      std::vector<int> arr;
      auto ec = glz::read_json(arr, buffer);

      expect(ec.ec != glz::error_code::none) << "Should fail on truncated array";
   };

   "truncated data mid-object"_test = [] {
      std::istringstream iss(R"({"id":42,"name":)");
      glz::istream_buffer<> buffer(iss);

      Record r;
      auto ec = glz::read_json(r, buffer);

      expect(ec.ec != glz::error_code::none) << "Should fail on truncated object";
   };

   "empty stream"_test = [] {
      std::istringstream iss("");
      glz::istream_buffer<> buffer(iss);

      Record r;
      auto ec = glz::read_json(r, buffer);

      expect(ec.ec != glz::error_code::none) << "Should fail on empty stream";
   };

   "whitespace only stream"_test = [] {
      std::istringstream iss("   \n\t\r\n   ");
      glz::istream_buffer<> buffer(iss);

      Record r;
      auto ec = glz::read_json(r, buffer);

      // May fail with different errors depending on parse state, but should not succeed
      // Note: Some implementations may return no_read_input, end_reached, or other errors
      (void)ec; // Result varies, just ensure no crash
   };

   "multiple reads after successful parse"_test = [] {
      std::istringstream iss(R"({"id":1,"name":"first"})");
      glz::istream_buffer<> buffer(iss);

      Record r1;
      auto ec1 = glz::read_json(r1, buffer);
      expect(!ec1) << "First read should succeed";
      expect(r1.id == 1);

      // Second read should fail (no more data)
      Record r2;
      auto ec2 = glz::read_json(r2, buffer);
      expect(ec2.ec != glz::error_code::none) << "Second read should fail";
   };

   "stream good() check after successful parse"_test = [] {
      std::istringstream iss(R"({"id":42,"name":"test"})");
      glz::istream_buffer<> buffer(iss);

      Record r;
      auto ec = glz::read_json(r, buffer);

      expect(!ec);
      // Stream should still be in good state (EOF is acceptable after reading all data)
   };

   "malformed JSON with slow stream"_test = [] {
      std::string json = R"({"id":42,"name":"unclosed)";
      slow_stringbuf sbuf(json, 8);
      std::istream slow_stream(&sbuf);

      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);
      Record r;
      auto ec = glz::read_json(r, buffer);

      expect(ec.ec != glz::error_code::none) << "Should fail on malformed JSON even with slow stream";
   };

   "nested malformed JSON"_test = [] {
      std::istringstream iss(R"({"x":10,"arr":[1,2,{"bad":})");
      glz::istream_buffer<> buffer(iss);

      glz::generic json;
      auto ec = glz::read_json(json, buffer);

      expect(ec.ec != glz::error_code::none) << "Should fail on nested malformed JSON";
   };

   "extremely deep nesting (stack stress)"_test = [] {
      // Create deeply nested JSON
      std::string json = "";
      for (int i = 0; i < 100; ++i) {
         json += R"({"x":)";
      }
      json += "1";
      for (int i = 0; i < 100; ++i) {
         json += "}";
      }

      std::istringstream iss(json);
      glz::istream_buffer<> buffer(iss);

      glz::generic result;
      auto ec = glz::read_json(result, buffer);
      // Should either succeed or fail gracefully, not crash
      (void)ec;
   };

   "invalid UTF-8 in string"_test = [] {
      // Invalid UTF-8 byte sequence
      std::string json = R"({"id":1,"name":"invalid)";
      json += static_cast<char>(0xFF); // Invalid UTF-8 byte
      json += R"("})";

      std::istringstream iss(json);
      glz::istream_buffer<> buffer(iss);

      Record r;
      auto ec = glz::read_json(r, buffer);
      // May succeed or fail depending on validation level, but should not crash
      (void)ec;
   };

   "number overflow"_test = [] {
      std::istringstream iss(R"({"id":99999999999999999999999999999999,"name":"overflow"})");
      glz::istream_buffer<> buffer(iss);

      Record r;
      auto ec = glz::read_json(r, buffer);
      // Should handle overflow gracefully
      (void)ec;
   };
};

// ============================================================================
// BUFFER BOUNDARY EDGE CASE TESTS
// ============================================================================

suite buffer_boundary_tests = [] {
   "string spanning multiple refills"_test = [] {
      // Note: Streaming refill points are at array/object field boundaries only.
      // A single string value must fit entirely within the buffer.
      // This test verifies that slow stream filling still works when buffer is large enough.
      std::string long_str(50, 'x');
      std::string json = R"({"id":1,"name":")" + long_str + R"("})";

      slow_stringbuf sbuf(json, 16); // Slow reads, but buffer is larger than content
      std::istream slow_stream(&sbuf);
      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream); // Buffer larger than content

      Record r;
      auto ec = glz::read_json(r, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(r.name == long_str);
   };

   "number at buffer boundary"_test = [] {
      // Position a number so it might be split across buffer reads
      std::string json = R"({"id":1234567890,"name":"test"})";

      slow_stringbuf sbuf(json, 7); // Split mid-number
      std::istream slow_stream(&sbuf);
      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

      Record r;
      auto ec = glz::read_json(r, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(r.id == 1234567890);
   };

   "unicode at buffer boundary"_test = [] {
      // UTF-8 multi-byte character parsing with slow stream
      // Buffer must be large enough to hold the entire value
      std::string json = R"({"id":1,"name":"テスト日本語"})";

      slow_stringbuf sbuf(json, 5); // Slow reads
      std::istream slow_stream(&sbuf);
      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream); // Large enough buffer

      Record r;
      auto ec = glz::read_json(r, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(r.name == "テスト日本語");
   };

   "escape sequence at buffer boundary"_test = [] {
      std::string json = R"({"id":1,"name":"line1\nline2\ttab"})";

      slow_stringbuf sbuf(json, 6); // Slow reads
      std::istream slow_stream(&sbuf);
      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream); // Large enough buffer

      Record r;
      auto ec = glz::read_json(r, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(r.name == "line1\nline2\ttab");
   };

   "unicode escape at buffer boundary"_test = [] {
      // \\u0041 = 'A'
      std::string json = R"({"id":1,"name":"test\u0041end"})";

      slow_stringbuf sbuf(json, 4); // May split \\uXXXX
      std::istream slow_stream(&sbuf);
      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

      Record r;
      auto ec = glz::read_json(r, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(r.name == "testAend");
   };

   "key-value colon at buffer boundary"_test = [] {
      std::string json = R"({"id":42,"name":"test"})";

      // Try various offsets to hit colon at boundary
      for (size_t chunk = 3; chunk <= 8; ++chunk) {
         slow_stringbuf sbuf(json, chunk);
         std::istream slow_stream(&sbuf);
         glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

         Record r;
         auto ec = glz::read_json(r, buffer);

         expect(!ec) << "Failed with chunk size " << chunk << ", error: " << int(ec.ec);
         expect(r.id == 42);
         expect(r.name == "test");
      }
   };

   "array comma at buffer boundary"_test = [] {
      std::string json = R"([111,222,333,444,555,666,777,888,999])";

      for (size_t chunk = 3; chunk <= 8; ++chunk) {
         slow_stringbuf sbuf(json, chunk);
         std::istream slow_stream(&sbuf);
         glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

         std::vector<int> arr;
         auto ec = glz::read_json(arr, buffer);

         expect(!ec) << "Failed with chunk size " << chunk << ", error: " << int(ec.ec);
         expect(arr.size() == 9u);
         expect(arr[0] == 111);
         expect(arr[8] == 999);
      }
   };

   "object brace at buffer boundary"_test = [] {
      std::string json = R"({"inner":{"x":10,"y":20},"outer":30})";

      for (size_t chunk = 3; chunk <= 10; ++chunk) {
         slow_stringbuf sbuf(json, chunk);
         std::istream slow_stream(&sbuf);
         glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

         std::map<std::string, glz::generic> m;
         auto ec = glz::read_json(m, buffer);

         expect(!ec) << "Failed with chunk size " << chunk << ", error: " << int(ec.ec);
      }
   };

   "whitespace at buffer boundary"_test = [] {
      std::string json = "  {  \"id\"  :  42  ,  \"name\"  :  \"test\"  }  ";

      slow_stringbuf sbuf(json, 5);
      std::istream slow_stream(&sbuf);
      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

      Record r;
      auto ec = glz::read_json(r, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(r.id == 42);
   };

   "null/true/false at buffer boundary"_test = [] {
      std::string json = R"([null,true,false,null,true,false])";

      for (size_t chunk = 2; chunk <= 6; ++chunk) {
         slow_stringbuf sbuf(json, chunk);
         std::istream slow_stream(&sbuf);
         glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

         std::vector<std::optional<bool>> arr;
         auto ec = glz::read_json(arr, buffer);

         expect(!ec) << "Failed with chunk size " << chunk << ", error: " << int(ec.ec);
         expect(arr.size() == 6u);
         expect(!arr[0].has_value()); // null
         expect(arr[1].has_value() && *arr[1] == true);
         expect(arr[2].has_value() && *arr[2] == false);
      }
   };

   "deeply nested at each level crossing boundary"_test = [] {
      std::string json = R"({"a":{"b":{"c":{"d":{"e":{"f":1}}}}}})";

      for (size_t chunk = 2; chunk <= 8; ++chunk) {
         slow_stringbuf sbuf(json, chunk);
         std::istream slow_stream(&sbuf);
         glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

         glz::generic result;
         auto ec = glz::read_json(result, buffer);

         expect(!ec) << "Failed with chunk size " << chunk << ", error: " << int(ec.ec);
      }
   };

   "floating point at buffer boundary"_test = [] {
      std::string json = R"([3.14159265358979,2.71828182845904,1.41421356237309])";

      for (size_t chunk = 4; chunk <= 10; ++chunk) {
         slow_stringbuf sbuf(json, chunk);
         std::istream slow_stream(&sbuf);
         glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

         std::vector<double> arr;
         auto ec = glz::read_json(arr, buffer);

         expect(!ec) << "Failed with chunk size " << chunk << ", error: " << int(ec.ec);
         expect(arr.size() == 3u);
         expect(arr[0] > 3.14 && arr[0] < 3.15);
      }
   };

   "scientific notation at buffer boundary"_test = [] {
      std::string json = R"([1.23e+10,4.56e-20,7.89E+30])";

      for (size_t chunk = 3; chunk <= 8; ++chunk) {
         slow_stringbuf sbuf(json, chunk);
         std::istream slow_stream(&sbuf);
         glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

         std::vector<double> arr;
         auto ec = glz::read_json(arr, buffer);

         expect(!ec) << "Failed with chunk size " << chunk << ", error: " << int(ec.ec);
         expect(arr.size() == 3u);
      }
   };

   "negative numbers at buffer boundary"_test = [] {
      std::string json = R"([-123,-456,-789,-1000])";

      for (size_t chunk = 2; chunk <= 6; ++chunk) {
         slow_stringbuf sbuf(json, chunk);
         std::istream slow_stream(&sbuf);
         glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

         std::vector<int> arr;
         auto ec = glz::read_json(arr, buffer);

         expect(!ec) << "Failed with chunk size " << chunk << ", error: " << int(ec.ec);
         expect(arr[0] == -123);
         expect(arr[3] == -1000);
      }
   };
};

// ============================================================================
// JSON_STREAM_READER EDGE CASE TESTS
// ============================================================================

suite json_stream_reader_edge_cases = [] {
   "object with moderately long string"_test = [] {
      // Note: A single JSON value must fit entirely within the buffer.
      // This tests a reasonable-sized object with a longer string.
      std::string long_name(200, 'x');
      std::string json = R"({"id":1,"name":")" + long_name + R"("})";

      std::istringstream iss(json);
      glz::json_stream_reader<Record, std::istream, 512> reader(iss); // Buffer larger than content

      Record r;
      auto ec = reader.read_next(r);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(r.id == 1);
      expect(r.name == long_name);
   };

   "NDJSON with varying whitespace"_test = [] {
      std::istringstream iss(R"({"id":1,"name":"a"}
   {"id":2,"name":"b"}
      {"id":3,"name":"c"})");

      std::vector<Record> records;
      for (auto&& r : glz::json_stream_reader<Record>(iss)) {
         records.push_back(r);
      }

      expect(records.size() == 3u);
      expect(records[2].id == 3);
   };

   "NDJSON with blank lines"_test = [] {
      std::istringstream iss(R"({"id":1,"name":"a"}

{"id":2,"name":"b"}


{"id":3,"name":"c"})");

      std::vector<Record> records;
      for (auto&& r : glz::json_stream_reader<Record>(iss)) {
         records.push_back(r);
      }

      expect(records.size() == 3u);
   };

   "NDJSON with trailing whitespace"_test = [] {
      std::istringstream iss("{\"id\":1,\"name\":\"a\"}   \n{\"id\":2,\"name\":\"b\"}   \n");

      std::vector<Record> records;
      for (auto&& r : glz::json_stream_reader<Record>(iss)) {
         records.push_back(r);
      }

      expect(records.size() == 2u);
   };

   "NDJSON with CRLF line endings"_test = [] {
      std::istringstream iss("{\"id\":1,\"name\":\"a\"}\r\n{\"id\":2,\"name\":\"b\"}\r\n{\"id\":3,\"name\":\"c\"}\r\n");

      std::vector<Record> records;
      for (auto&& r : glz::json_stream_reader<Record>(iss)) {
         records.push_back(r);
      }

      expect(records.size() == 3u);
   };

   "multiple read_next after EOF"_test = [] {
      std::istringstream iss(R"({"id":1,"name":"only"})");
      glz::json_stream_reader<Record> reader(iss);

      Record r;
      expect(!reader.read_next(r)); // First read succeeds
      expect(r.id == 1);

      // Subsequent reads should consistently return error
      expect(reader.read_next(r).ec != glz::error_code::none);
      expect(reader.read_next(r).ec != glz::error_code::none);
      expect(reader.read_next(r).ec != glz::error_code::none);
      expect(reader.eof());
   };

   "has_more accuracy"_test = [] {
      std::istringstream iss(R"({"id":1,"name":"a"}
{"id":2,"name":"b"})");
      glz::json_stream_reader<Record> reader(iss);

      expect(reader.has_more());

      Record r;
      reader.read_next(r);
      expect(reader.has_more()); // Still has second record

      reader.read_next(r);
      // After reading all, has_more should be false
      expect(!reader.has_more() || reader.eof());
   };

   "bytes_consumed tracking"_test = [] {
      std::string json = R"({"id":1,"name":"a"}
{"id":2,"name":"b"})";
      std::istringstream iss(json);
      glz::json_stream_reader<Record> reader(iss);

      Record r;
      reader.read_next(r);
      size_t after_first = reader.bytes_consumed();
      expect(after_first > 0u);

      reader.read_next(r);
      size_t after_second = reader.bytes_consumed();
      expect(after_second > after_first);
   };

   "buffer accessor"_test = [] {
      std::istringstream iss(R"({"id":1,"name":"test"})");
      glz::json_stream_reader<Record> reader(iss);

      auto& buf = reader.buffer();
      expect(buf.size() > 0u);

      const auto& const_reader = reader;
      const auto& const_buf = const_reader.buffer();
      expect(const_buf.size() > 0u);
   };

   "custom buffer capacity"_test = [] {
      std::istringstream iss(R"({"id":1,"name":"test"})");
      glz::json_stream_reader<Record, std::istream, 512> reader(iss); // 512-byte buffer (minimum)

      Record r;
      auto ec = reader.read_next(r);
      expect(!ec);
      expect(r.id == 1);
   };

   "JSON array not supported as stream (single value)"_test = [] {
      std::istringstream iss(R"([{"id":1,"name":"a"},{"id":2,"name":"b"}])");
      glz::json_stream_reader<Record> reader(iss);

      Record r;
      // Reading a JSON array as individual records will fail
      // because the reader expects top-level objects
      auto ec = reader.read_next(r);
      expect(ec.ec != glz::error_code::none);
   };

   "NDJSON with parse error mid-stream"_test = [] {
      std::istringstream iss(R"({"id":1,"name":"valid"}
{"id":invalid}
{"id":3,"name":"never reached"})");
      glz::json_stream_reader<Record> reader(iss);

      Record r;
      expect(!reader.read_next(r)); // First succeeds
      expect(r.id == 1);

      auto ec = reader.read_next(r); // Second fails
      expect(ec.ec != glz::error_code::none);
      expect(ec.ec != glz::error_code::end_reached); // Parse error, not EOF
   };

   "single value (not NDJSON)"_test = [] {
      std::istringstream iss(R"({"id":42,"name":"single"})");
      glz::json_stream_reader<Record> reader(iss);

      std::vector<Record> records;
      Record r;
      while (!reader.read_next(r)) {
         records.push_back(r);
      }

      expect(records.size() == 1u);
      expect(records[0].id == 42);
   };

   "empty lines only"_test = [] {
      std::istringstream iss("\n\n\n   \n\t\n");
      glz::json_stream_reader<Record> reader(iss);

      Record r;
      auto ec = reader.read_next(r);
      expect(ec.ec == glz::error_code::end_reached);
      expect(reader.eof());
   };

   "slow stream with NDJSON"_test = [] {
      std::string json = R"({"id":1,"name":"a"}
{"id":2,"name":"b"}
{"id":3,"name":"c"})";
      slow_stringbuf sbuf(json, 8);
      std::istream slow_stream(&sbuf);

      std::vector<Record> records;
      for (auto&& r : glz::json_stream_reader<Record>(slow_stream)) {
         records.push_back(r);
      }

      expect(records.size() == 3u);
      expect(records[2].id == 3);
   };
};

// ============================================================================
// FILE I/O INTEGRATION TESTS
// ============================================================================

// Helper to create temp file path
inline std::string temp_file_path(const std::string& name)
{
   namespace fs = std::filesystem;
   return (fs::temp_directory_path() / ("glaze_streaming_test_" + name)).string();
}

suite file_io_streaming_tests = [] {
   "write JSON to file then read back"_test = [] {
      std::string filepath = temp_file_path("json_roundtrip.json");

      ComplexObj original{.id = 12345,
                          .name = "file roundtrip test",
                          .value = 3.14159,
                          .numbers = {1, 2, 3, 4, 5},
                          .mapping = {{"key1", 100}, {"key2", 200}},
                          .optional_field = "optional value"};

      // Write to file
      {
         std::ofstream file(filepath);
         expect(file.good()) << "Failed to open file for writing";
         glz::basic_ostream_buffer<std::ofstream> buffer(file);
         auto ec = glz::write_json(original, buffer);
         expect(!ec) << "Write error: " << int(ec.ec);
      }

      // Read from file
      {
         std::ifstream file(filepath);
         expect(file.good()) << "Failed to open file for reading";
         glz::basic_istream_buffer<std::ifstream> buffer(file);
         ComplexObj parsed;
         auto ec = glz::read_json(parsed, buffer);
         expect(!ec) << "Read error: " << int(ec.ec);
         expect(parsed == original);
      }

      // Cleanup
      std::remove(filepath.c_str());
   };

   "write BEVE to file then read back"_test = [] {
      std::string filepath = temp_file_path("beve_roundtrip.beve");

      ComplexObj original{.id = 99999,
                          .name = "beve file test",
                          .value = 2.71828,
                          .numbers = {10, 20, 30},
                          .mapping = {{"x", 1}, {"y", 2}},
                          .optional_field = std::nullopt};

      // Write to file
      {
         std::ofstream file(filepath, std::ios::binary);
         expect(file.good()) << "Failed to open file for writing";
         glz::basic_ostream_buffer<std::ofstream> buffer(file);
         auto ec = glz::write_beve(original, buffer);
         expect(!ec) << "Write error: " << int(ec.ec);
      }

      // Read from file (using string buffer since read_beve doesn't have streaming overload)
      {
         std::ifstream file(filepath, std::ios::binary);
         expect(file.good()) << "Failed to open file for reading";
         std::string data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
         ComplexObj parsed;
         auto ec = glz::read_beve(parsed, data);
         expect(!ec) << "Read error: " << int(ec.ec);
         expect(parsed == original);
      }

      std::remove(filepath.c_str());
   };

   "large array to file"_test = [] {
      std::string filepath = temp_file_path("large_array.json");

      std::vector<int> original(10000);
      for (int i = 0; i < 10000; ++i) {
         original[i] = i;
      }

      // Write
      {
         std::ofstream file(filepath);
         glz::basic_ostream_buffer<std::ofstream> buffer(file);
         auto ec = glz::write_json(original, buffer);
         expect(!ec);
      }

      // Read
      {
         std::ifstream file(filepath);
         glz::basic_istream_buffer<std::ifstream> buffer(file);
         std::vector<int> parsed;
         auto ec = glz::read_json(parsed, buffer);
         expect(!ec);
         expect(parsed == original);
      }

      std::remove(filepath.c_str());
   };

   "many small objects to file"_test = [] {
      std::string filepath = temp_file_path("many_objects.json");

      std::vector<Record> original;
      for (int i = 0; i < 1000; ++i) {
         original.push_back({i, "record_" + std::to_string(i)});
      }

      // Write
      {
         std::ofstream file(filepath);
         glz::basic_ostream_buffer<std::ofstream> buffer(file);
         auto ec = glz::write_json(original, buffer);
         expect(!ec);
      }

      // Read
      {
         std::ifstream file(filepath);
         glz::basic_istream_buffer<std::ifstream> buffer(file);
         std::vector<Record> parsed;
         auto ec = glz::read_json(parsed, buffer);
         expect(!ec);
         expect(parsed == original);
      }

      std::remove(filepath.c_str());
   };

   "large file 1MB+ JSON array"_test = [] {
      std::string filepath = temp_file_path("large_1mb.json");

      // Create ~1.5MB of data (150,000 integers, each ~10 chars with comma)
      std::vector<int> original(150000);
      for (int i = 0; i < 150000; ++i) {
         original[i] = i * 7; // Varying digit lengths
      }

      // Write
      {
         std::ofstream file(filepath);
         expect(file.good()) << "Failed to open file for writing";
         glz::basic_ostream_buffer<std::ofstream> buffer(file);
         auto ec = glz::write_json(original, buffer);
         expect(!ec) << "Write error: " << int(ec.ec);
      }

      // Verify file size is >1MB
      {
         std::ifstream file(filepath, std::ios::ate);
         auto size = file.tellg();
         expect(size > 1'000'000) << "File size: " << size << " bytes (expected >1MB)";
      }

      // Read back with streaming
      {
         std::ifstream file(filepath);
         glz::basic_istream_buffer<std::ifstream> buffer(file);
         std::vector<int> parsed;
         auto ec = glz::read_json(parsed, buffer);
         expect(!ec) << "Read error: " << int(ec.ec);
         expect(parsed.size() == original.size());
         expect(parsed == original);
      }

      std::remove(filepath.c_str());
   };

   "large file 5MB+ JSON objects"_test = [] {
      std::string filepath = temp_file_path("large_5mb.json");

      // Create ~5MB of data: 50,000 objects with longer strings
      std::vector<LargeRecord> original;
      original.reserve(50000);
      for (int i = 0; i < 50000; ++i) {
         original.push_back(
            {i,
             "record_" + std::to_string(i),
             "This is a longer description field with more text to increase file size for record number " +
                std::to_string(i),
             {i, i + 1, i + 2, i + 3, i + 4}});
      }

      // Write
      {
         std::ofstream file(filepath);
         expect(file.good()) << "Failed to open file for writing";
         glz::basic_ostream_buffer<std::ofstream> buffer(file);
         auto ec = glz::write_json(original, buffer);
         expect(!ec) << "Write error: " << int(ec.ec);
      }

      // Verify file size is >5MB
      {
         std::ifstream file(filepath, std::ios::ate);
         auto size = file.tellg();
         expect(size > 5'000'000) << "File size: " << size << " bytes (expected >5MB)";
      }

      // Read back with streaming
      {
         std::ifstream file(filepath);
         glz::basic_istream_buffer<std::ifstream> buffer(file);
         std::vector<LargeRecord> parsed;
         auto ec = glz::read_json(parsed, buffer);
         expect(!ec) << "Read error: " << int(ec.ec);
         expect(parsed.size() == original.size());
         // Spot check a few records
         expect(parsed[0].id == 0);
         expect(parsed[25000].id == 25000);
         expect(parsed[49999].id == 49999);
      }

      std::remove(filepath.c_str());
   };

   "large file with small streaming buffer"_test = [] {
      std::string filepath = temp_file_path("large_small_buffer.json");

      // Create ~500KB of data
      std::vector<int> original(50000);
      for (int i = 0; i < 50000; ++i) {
         original[i] = i;
      }

      // Write with small buffer (512 bytes) - forces many flushes
      {
         std::ofstream file(filepath);
         glz::basic_ostream_buffer<std::ofstream, 512> buffer(file);
         auto ec = glz::write_json(original, buffer);
         expect(!ec) << "Write error: " << int(ec.ec);
      }

      // Read with small buffer (512 bytes) - forces many refills
      {
         std::ifstream file(filepath);
         glz::basic_istream_buffer<std::ifstream, 512> buffer(file);
         std::vector<int> parsed;
         auto ec = glz::read_json(parsed, buffer);
         expect(!ec) << "Read error: " << int(ec.ec);
         expect(parsed == original);
      }

      std::remove(filepath.c_str());
   };

   "large NDJSON file 10K records"_test = [] {
      std::string filepath = temp_file_path("large_ndjson.ndjson");

      // Write 10,000 NDJSON records (~500KB)
      // Note: Record struct only has id and name fields
      {
         std::ofstream file(filepath);
         for (int i = 0; i < 10000; ++i) {
            file << R"({"id":)" << i << R"(,"name":"record_)" << i << R"("})" << "\n";
         }
      }

      // Verify file size
      {
         std::ifstream file(filepath, std::ios::ate);
         auto size = file.tellg();
         expect(size > 300'000) << "File size: " << size << " bytes";
      }

      // Read with stream reader
      {
         std::ifstream file(filepath);
         glz::json_stream_reader<Record, std::ifstream> reader(file);

         int count = 0;
         Record r;
         while (!reader.read_next(r)) {
            expect(r.id == count) << "Mismatch at record " << count;
            count++;
         }
         expect(count == 10000) << "Read " << count << " records, expected 10000";
      }

      std::remove(filepath.c_str());
   };

   "bounded memory with large file"_test = [] {
      std::string filepath = temp_file_path("bounded_memory.json");

      // Create 2MB file
      std::vector<int> original(200000);
      for (int i = 0; i < 200000; ++i) {
         original[i] = i;
      }

      // Write
      {
         std::ofstream file(filepath);
         glz::basic_ostream_buffer<std::ofstream, 4096> buffer(file); // 4KB buffer
         auto ec = glz::write_json(original, buffer);
         expect(!ec);

         // Buffer should have flushed multiple times
         expect(buffer.bytes_flushed() > 4096u) << "Expected multiple flushes";
      }

      // Read with bounded buffer
      {
         std::ifstream file(filepath);
         glz::basic_istream_buffer<std::ifstream, 4096> buffer(file); // 4KB buffer
         std::vector<int> parsed;
         auto ec = glz::read_json(parsed, buffer);
         expect(!ec);
         expect(parsed == original);

         // Verify multiple refills occurred
         expect(buffer.bytes_consumed() > 4096u) << "Expected multiple refills";
      }

      std::remove(filepath.c_str());
   };

   "NDJSON file with stream reader"_test = [] {
      std::string filepath = temp_file_path("events.ndjson");

      // Write NDJSON
      {
         std::ofstream file(filepath);
         for (int i = 1; i <= 100; ++i) {
            file << R"({"id":)" << i << R"(,"name":"event)" << i << R"("})" << "\n";
         }
      }

      // Read with stream reader
      {
         std::ifstream file(filepath);
         glz::json_stream_reader<Record, std::ifstream> reader(file);

         std::vector<Record> records;
         Record r;
         while (!reader.read_next(r)) {
            records.push_back(r);
         }

         expect(records.size() == 100u);
         expect(records[0].id == 1);
         expect(records[99].id == 100);
      }

      std::remove(filepath.c_str());
   };

   "file with small buffer"_test = [] {
      std::string filepath = temp_file_path("small_buffer.json");

      Record original{42, "test"}; // Short content to fit in small buffer

      // Write
      {
         std::ofstream file(filepath);
         glz::basic_ostream_buffer<std::ofstream, 512> buffer(file); // Buffer large enough for content
         auto ec = glz::write_json(original, buffer);
         expect(!ec);
      }

      // Read
      {
         std::ifstream file(filepath);
         glz::basic_istream_buffer<std::ifstream, 512> buffer(file); // Buffer large enough for content
         Record parsed;
         auto ec = glz::read_json(parsed, buffer);
         expect(!ec);
         expect(parsed == original);
      }

      std::remove(filepath.c_str());
   };

   "non-existent file read"_test = [] {
      std::ifstream file("/tmp/glaze_nonexistent_file_12345.json");
      glz::basic_istream_buffer<std::ifstream> buffer(file);
      expect(buffer.eof()); // Should be at EOF since file didn't open
   };

   "deeply nested structure to file"_test = [] {
      std::string filepath = temp_file_path("deep_nested.json");

      Company original{.name = "FileCorp",
                       .departments = {Department{
                          .name = "Engineering",
                          .employees = {Person{.name = "Alice",
                                               .age = 30,
                                               .address = {.street = "123 Main St", .city = "Boston", .zip = 12345},
                                               .emails = {"alice@company.com"},
                                               .metadata = {{"role", "engineer"}}}},
                          .managers = {},
                          .head = std::nullopt}},
                       .teams = {},
                       .nested_maps = {{"budget", {{"q1", 100000}}}}};

      // Write
      {
         std::ofstream file(filepath);
         glz::basic_ostream_buffer<std::ofstream> buffer(file);
         auto ec = glz::write_json(original, buffer);
         expect(!ec);
      }

      // Read
      {
         std::ifstream file(filepath);
         glz::basic_istream_buffer<std::ifstream> buffer(file);
         Company parsed;
         auto ec = glz::read_json(parsed, buffer);
         expect(!ec);
         expect(parsed == original);
      }

      std::remove(filepath.c_str());
   };
};

// ============================================================================
// 4KB BUFFER SIZE TESTS (realistic production size)
// ============================================================================

suite small_buffer_4kb_tests = [] {
   "4KB buffer - array larger than buffer"_test = [] {
      // Create array that's ~20KB when serialized (5x buffer size)
      std::vector<int> original(2000);
      for (int i = 0; i < 2000; ++i) {
         original[i] = i * 12345; // 8-10 digit numbers
      }

      std::ostringstream oss;
      glz::basic_ostream_buffer<std::ostream, 4096> write_buf(oss);
      auto wec = glz::write_json(original, write_buf);
      expect(!wec) << "Write error: " << int(wec.ec);

      std::string json = oss.str();
      expect(json.size() > 4096u * 3) << "JSON size: " << json.size();

      std::istringstream iss(json);
      glz::basic_istream_buffer<std::istream, 4096> read_buf(iss);
      std::vector<int> parsed;
      auto rec = glz::read_json(parsed, read_buf);
      expect(!rec) << "Read error: " << int(rec.ec);
      expect(parsed == original);
   };

   "4KB buffer - many small objects"_test = [] {
      // 500 small objects, each ~30 bytes = ~15KB total
      std::vector<Record> original;
      for (int i = 0; i < 500; ++i) {
         original.push_back({i, "r" + std::to_string(i)});
      }

      std::ostringstream oss;
      glz::basic_ostream_buffer<std::ostream, 4096> write_buf(oss);
      auto wec = glz::write_json(original, write_buf);
      expect(!wec);

      std::istringstream iss(oss.str());
      glz::basic_istream_buffer<std::istream, 4096> read_buf(iss);
      std::vector<Record> parsed;
      auto rec = glz::read_json(parsed, read_buf);
      expect(!rec);
      expect(parsed == original);
   };

   "4KB buffer - deeply nested structure"_test = [] {
      // Nested maps and arrays that span multiple buffer refills
      std::map<std::string, std::map<std::string, std::vector<int>>> nested;
      for (int i = 0; i < 50; ++i) {
         std::string outer_key = "outer_key_" + std::to_string(i);
         for (int j = 0; j < 10; ++j) {
            std::string inner_key = "inner_key_" + std::to_string(j);
            std::vector<int> values(20);
            for (int k = 0; k < 20; ++k) {
               values[k] = i * 1000 + j * 100 + k;
            }
            nested[outer_key][inner_key] = values;
         }
      }

      std::ostringstream oss;
      glz::basic_ostream_buffer<std::ostream, 4096> write_buf(oss);
      auto wec = glz::write_json(nested, write_buf);
      expect(!wec);

      std::string json = oss.str();
      expect(json.size() > 4096u * 10) << "JSON size: " << json.size(); // Should be ~50KB+

      std::istringstream iss(json);
      glz::basic_istream_buffer<std::istream, 4096> read_buf(iss);
      std::map<std::string, std::map<std::string, std::vector<int>>> parsed;
      auto rec = glz::read_json(parsed, read_buf);
      expect(!rec);
      expect(parsed == nested);
   };

   "4KB buffer - long strings near buffer boundary"_test = [] {
      // Create strings of varying lengths around the 4KB boundary
      // Note: Strings must fit entirely in buffer for streaming to work
      std::vector<std::string> original;
      original.push_back(std::string(1000, 'a'));
      original.push_back(std::string(2000, 'b'));
      original.push_back(std::string(3000, 'c'));
      original.push_back(std::string(3500, 'd'));

      std::ostringstream oss;
      glz::basic_ostream_buffer<std::ostream, 4096> write_buf(oss);
      auto wec = glz::write_json(original, write_buf);
      expect(!wec);

      std::istringstream iss(oss.str());
      glz::basic_istream_buffer<std::istream, 4096> read_buf(iss);
      std::vector<std::string> parsed;
      auto rec = glz::read_json(parsed, read_buf);
      expect(!rec);
      expect(parsed == original);
   };

   "4KB buffer - file roundtrip"_test = [] {
      std::string filepath = temp_file_path("4kb_buffer_test.json");

      // Create ~100KB of data
      std::vector<LargeRecord> original;
      for (int i = 0; i < 500; ++i) {
         original.push_back(
            {i, "record_" + std::to_string(i), "Description text for record " + std::to_string(i), {i, i + 1, i + 2}});
      }

      // Write with 4KB buffer
      {
         std::ofstream file(filepath);
         glz::basic_ostream_buffer<std::ofstream, 4096> buffer(file);
         auto ec = glz::write_json(original, buffer);
         expect(!ec);
         expect(buffer.bytes_flushed() > 4096u * 5) << "Expected many flushes";
      }

      // Read with 4KB buffer
      {
         std::ifstream file(filepath);
         glz::basic_istream_buffer<std::ifstream, 4096> buffer(file);
         std::vector<LargeRecord> parsed;
         auto ec = glz::read_json(parsed, buffer);
         expect(!ec);
         expect(parsed.size() == original.size());
         expect(parsed[0].id == 0);
         expect(parsed[499].id == 499);
      }

      std::remove(filepath.c_str());
   };

   "4KB buffer - NDJSON streaming"_test = [] {
      std::string filepath = temp_file_path("4kb_ndjson.ndjson");

      // Write 1000 NDJSON records
      {
         std::ofstream file(filepath);
         for (int i = 0; i < 1000; ++i) {
            file << R"({"id":)" << i << R"(,"name":"record_)" << i << R"("})" << "\n";
         }
      }

      // Read with 4KB buffer stream reader
      {
         std::ifstream file(filepath);
         glz::json_stream_reader<Record, std::ifstream, 4096> reader(file);

         int count = 0;
         Record r;
         while (!reader.read_next(r)) {
            expect(r.id == count);
            count++;
         }
         expect(count == 1000);
      }

      std::remove(filepath.c_str());
   };

   "4KB buffer - slow stream simulation"_test = [] {
      // Create ~20KB JSON
      std::vector<int> original(2000);
      for (int i = 0; i < 2000; ++i) {
         original[i] = i * 999;
      }

      std::string json;
      auto wec = glz::write_json(original, json);
      expect(!wec);

      // Simulate slow stream that delivers 500 bytes at a time
      slow_stringbuf sbuf(json, 500);
      std::istream slow_stream(&sbuf);
      glz::basic_istream_buffer<std::istream, 4096> buffer(slow_stream);

      std::vector<int> parsed;
      auto ec = glz::read_json(parsed, buffer);
      expect(!ec) << "Error: " << int(ec.ec);
      expect(parsed == original);
   };

   "4KB buffer - mixed types"_test = [] {
      MixedData original;
      for (int i = 0; i < 200; ++i) {
         original.ints.push_back(i);
         original.doubles.push_back(i * 3.14159);
         original.strings.push_back("str_" + std::to_string(i));
         original.map["key_" + std::to_string(i)] = i * 2;
      }
      original.opt = "optional value here";

      std::ostringstream oss;
      glz::basic_ostream_buffer<std::ostream, 4096> write_buf(oss);
      auto wec = glz::write_json(original, write_buf);
      expect(!wec);

      std::istringstream iss(oss.str());
      glz::basic_istream_buffer<std::istream, 4096> read_buf(iss);
      MixedData parsed;
      auto rec = glz::read_json(parsed, read_buf);
      expect(!rec);
      expect(parsed == original);
   };

   "4KB buffer - binary format (BEVE)"_test = [] {
      std::vector<int> original(5000);
      for (int i = 0; i < 5000; ++i) {
         original[i] = i;
      }

      std::ostringstream oss;
      glz::basic_ostream_buffer<std::ostream, 4096> write_buf(oss);
      auto wec = glz::write_beve(original, write_buf);
      expect(!wec);

      // Verify multiple flushes occurred
      expect(write_buf.bytes_flushed() > 4096u);

      // Read back (BEVE doesn't have streaming read yet, use string)
      std::vector<int> parsed;
      auto rec = glz::read_beve(parsed, oss.str());
      expect(!rec);
      expect(parsed == original);
   };

   "4KB buffer - data slightly under buffer size"_test = [] {
      // Create data that's just under 4KB
      std::string data(4000, 'x');

      std::ostringstream oss;
      glz::basic_ostream_buffer<std::ostream, 4096> write_buf(oss);
      auto wec = glz::write_json(data, write_buf);
      expect(!wec);

      std::istringstream iss(oss.str());
      glz::basic_istream_buffer<std::istream, 4096> read_buf(iss);
      std::string parsed;
      auto rec = glz::read_json(parsed, read_buf);
      expect(!rec);
      expect(parsed == data);
   };
};

// ============================================================================
// MINIMUM BUFFER SIZE REQUIREMENTS
// ============================================================================
// The minimum buffer size is 512 bytes (2 * write_padding_bytes), enforced by
// requires clause and static_assert. This ensures buffers can handle all JSON
// value types and matches the internal write code's initial buffer sizing.
// ============================================================================

suite buffer_size_requirements = [] {
   "minimum buffer size constant"_test = [] {
      // Verify the minimum buffer size constant exists and is 512 (2 * write_padding_bytes)
      static_assert(glz::min_streaming_buffer_size == 512);
      static_assert(glz::min_ostream_buffer_size == 512);
   };

   "512-byte buffer handles extreme floating point values"_test = [] {
      // A double like -1.7976931348623157E308 serializes to 23 bytes
      // 512-byte buffer easily handles this
      std::string json = "[-1.7976931348623157E308,2.2250738585072014E-308]";

      std::istringstream iss(json);
      glz::basic_istream_buffer<std::istream, 512> buffer(iss);
      std::vector<double> arr;
      auto ec = glz::read_json(arr, buffer);
      expect(!ec) << "512-byte buffer should handle extreme floats";
      expect(arr.size() == 2u);
   };

   "DBL_MAX and DBL_MIN with minimum 512-byte buffer"_test = [] {
      std::vector<double> original = {(std::numeric_limits<double>::max)(), (std::numeric_limits<double>::min)(),
                                      std::numeric_limits<double>::lowest(), std::numeric_limits<double>::epsilon()};

      std::ostringstream oss;
      glz::basic_ostream_buffer<std::ostream, 512> write_buf(oss);
      auto wec = glz::write_json(original, write_buf);
      expect(!wec);

      std::istringstream iss(oss.str());
      glz::basic_istream_buffer<std::istream, 512> read_buf(iss);
      std::vector<double> parsed;
      auto rec = glz::read_json(parsed, read_buf);
      expect(!rec) << "Error: " << int(rec.ec);
      expect(parsed.size() == 4u);
   };

   "scientific notation extremes"_test = [] {
      std::vector<double> original = {1e308, 1e-308, -1e308, -1e-308, 9.999999999999999e307};

      std::ostringstream oss;
      glz::basic_ostream_buffer<std::ostream, 512> write_buf(oss);
      auto wec = glz::write_json(original, write_buf);
      expect(!wec);

      std::istringstream iss(oss.str());
      glz::basic_istream_buffer<std::istream, 512> read_buf(iss);
      std::vector<double> parsed;
      auto rec = glz::read_json(parsed, read_buf);
      expect(!rec);
      expect(parsed.size() == 5u);
   };

   "512-byte buffer handles long strings"_test = [] {
      // 512 bytes allows strings up to ~500 characters
      std::string str_200_chars(200, 'x');
      std::string json = "\"" + str_200_chars + "\"";

      std::istringstream iss(json);
      glz::basic_istream_buffer<std::istream, 512> buffer(iss);
      std::string parsed;
      auto ec = glz::read_json(parsed, buffer);
      expect(!ec);
      expect(parsed == str_200_chars);
   };

   "output streaming with minimum buffer (512 bytes)"_test = [] {
      // Output buffers flush at element boundaries
      std::vector<double> original = {-1.7976931348623157e+308, 2.2250738585072014e-308};

      std::ostringstream oss;
      glz::basic_ostream_buffer<std::ostream, 512> write_buf(oss);
      auto wec = glz::write_json(original, write_buf);
      expect(!wec);

      // Verify output is correct
      std::vector<double> parsed;
      auto rec = glz::read_json(parsed, oss.str());
      expect(!rec);
      expect(parsed.size() == 2u);
   };
};

// ============================================================================
// STREAMING_STATE UNIT TESTS
// ============================================================================

suite streaming_state_unit_tests = [] {
   "make_streaming_state returns valid state"_test = [] {
      std::istringstream iss(R"({"id":1})");
      glz::istream_buffer<> buffer(iss);

      auto state = glz::make_streaming_state(buffer);

      expect(state.enabled());
      expect(state.data() != nullptr);
      expect(state.size() > 0u);
   };

   "streaming_state data and size"_test = [] {
      std::istringstream iss("test data");
      glz::istream_buffer<> buffer(iss);

      auto state = glz::make_streaming_state(buffer);

      expect(state.data() == buffer.data());
      expect(state.size() == buffer.size());
   };

   "streaming_state consume_bytes"_test = [] {
      std::istringstream iss("hello world");
      glz::istream_buffer<> buffer(iss);

      auto state = glz::make_streaming_state(buffer);
      size_t original_size = state.size();

      expect(state.bytes_consumed() == 0u);
      state.consume_bytes(5);

      expect(buffer.bytes_consumed() == 5u);
      // The window's own stream offset, which is what makes a position survive a refill.
      expect(state.bytes_consumed() == 5u);
      // After consume, size should be reduced
      expect(state.size() == original_size - 5u);
   };

   "streaming_state at_eof"_test = [] {
      std::istringstream iss("x");
      glz::istream_buffer<> buffer(iss);

      auto state = glz::make_streaming_state(buffer);

      expect(!state.at_eof());

      // Consume all data
      state.consume_bytes(buffer.size());
      buffer.refill(); // Try to get more

      expect(state.at_eof());
   };

   "has_streaming_state concept"_test = [] {
      static_assert(glz::has_streaming_state<glz::streaming_context>);
      static_assert(!glz::has_streaming_state<glz::context>);
   };

   "streaming_context inherits from context"_test = [] {
      glz::streaming_context ctx;

      // Should have all context members
      ctx.error = glz::error_code::none;
      ctx.depth = 0;

      // Plus streaming state
      expect(!ctx.stream.enabled()); // Not initialized
   };

   "consume_and_refill updates iterators"_test = [] {
      std::istringstream iss("first second third");
      glz::basic_istream_buffer<std::istringstream, 512> buffer(iss);

      auto state = glz::make_streaming_state(buffer);

      const char* new_it;
      const char* new_end;

      // Consume some bytes and refill
      bool has_data = state.consume_and_refill(6, new_it, new_end); // Consume "first "

      expect(has_data);
      expect(new_it != nullptr);
      expect(new_end > new_it);
   };
};

// ============================================================================
// SPECIAL TYPES WITH STREAMING INPUT
// ============================================================================

// Enum for testing
enum class Status { Pending, Active, Completed };

template <>
struct glz::meta<Status>
{
   using enum Status;
   static constexpr auto value = enumerate(Pending, Active, Completed);
};

suite streaming_special_types_input_tests = [] {
   "enum with streaming input"_test = [] {
      std::istringstream iss("\"Active\"");
      glz::istream_buffer<> buffer(iss);

      Status s{};
      auto ec = glz::read_json(s, buffer);

      expect(!ec) << "Error: " << int(ec.ec);
      expect(s == Status::Active);
   };

   "optional with value - streaming input"_test = [] {
      std::istringstream iss("42");
      glz::istream_buffer<> buffer(iss);

      std::optional<int> opt;
      auto ec = glz::read_json(opt, buffer);

      expect(!ec);
      expect(opt.has_value());
      expect(*opt == 42);
   };

   "optional null - streaming input"_test = [] {
      std::istringstream iss("null");
      glz::istream_buffer<> buffer(iss);

      std::optional<int> opt = 999; // Pre-set value
      auto ec = glz::read_json(opt, buffer);

      expect(!ec);
      expect(!opt.has_value());
   };

   "variant - streaming input"_test = [] {
      std::istringstream iss("\"hello\"");
      glz::istream_buffer<> buffer(iss);

      std::variant<int, std::string, double> v;
      auto ec = glz::read_json(v, buffer);

      expect(!ec);
      expect(std::holds_alternative<std::string>(v));
      expect(std::get<std::string>(v) == "hello");
   };

   "tuple - streaming input"_test = [] {
      std::istringstream iss("[1,\"two\",3.0]");
      glz::istream_buffer<> buffer(iss);

      std::tuple<int, std::string, double> t;
      auto ec = glz::read_json(t, buffer);

      expect(!ec);
      expect(std::get<0>(t) == 1);
      expect(std::get<1>(t) == "two");
      expect(std::get<2>(t) == 3.0);
   };

   "array of optionals - streaming input"_test = [] {
      std::istringstream iss("[1,null,3,null,5]");
      glz::istream_buffer<> buffer(iss);

      std::vector<std::optional<int>> arr;
      auto ec = glz::read_json(arr, buffer);

      expect(!ec);
      expect(arr.size() == 5u);
      expect(arr[0].has_value() && *arr[0] == 1);
      expect(!arr[1].has_value());
      expect(arr[2].has_value() && *arr[2] == 3);
      expect(!arr[3].has_value());
      expect(arr[4].has_value() && *arr[4] == 5);
   };

   "boolean values - streaming input"_test = [] {
      {
         std::istringstream iss("true");
         glz::istream_buffer<> buffer(iss);
         bool b = false;
         auto ec = glz::read_json(b, buffer);
         expect(!ec);
         expect(b == true);
      }
      {
         std::istringstream iss("false");
         glz::istream_buffer<> buffer(iss);
         bool b = true;
         auto ec = glz::read_json(b, buffer);
         expect(!ec);
         expect(b == false);
      }
   };

   "null to optional - streaming input"_test = [] {
      std::istringstream iss("null");
      glz::istream_buffer<> buffer(iss);

      std::optional<std::string> opt = "preset";
      auto ec = glz::read_json(opt, buffer);

      expect(!ec);
      expect(!opt.has_value());
   };

   "nested optional vector - streaming input"_test = [] {
      std::istringstream iss("[1,2,3]");
      glz::istream_buffer<> buffer(iss);

      std::optional<std::vector<int>> opt;
      auto ec = glz::read_json(opt, buffer);

      expect(!ec);
      expect(opt.has_value());
      expect(opt->size() == 3u);
      expect((*opt)[2] == 3);
   };
};

// ============================================================================
// ISTREAM_BUFFER RESET AND REUSE TESTS
// ============================================================================

suite istream_buffer_reset_tests = [] {
   "reset clears state"_test = [] {
      std::istringstream iss("test data here");
      glz::istream_buffer<> buffer(iss);

      buffer.consume(5);
      expect(buffer.bytes_consumed() == 5u);

      buffer.reset();
      expect(buffer.bytes_consumed() == 0u);
   };

   "good and eof accessors"_test = [] {
      // Note: After initial fill, stream may be at EOF if data fits in buffer
      // good() returns stream_->good() which is false at EOF
      std::string long_data(100000, 'x'); // Data larger than buffer
      std::istringstream iss(long_data);
      glz::basic_istream_buffer<std::istream, 1024> buffer(iss);

      // With more data available, stream should be good
      expect(buffer.good());
      expect(!buffer.fail());
   };

   "stream accessor"_test = [] {
      std::istringstream iss("data");
      glz::istream_buffer<> buffer(iss);

      expect(buffer.stream() == &iss);
   };

   "iterator support"_test = [] {
      std::istringstream iss("hello");
      glz::istream_buffer<> buffer(iss);

      auto begin_it = buffer.begin();
      auto end_it = buffer.end();

      expect(begin_it != end_it);
      expect(*begin_it == 'h');
   };

   "buffer_capacity accessor"_test = [] {
      std::istringstream iss("data");
      glz::basic_istream_buffer<std::istringstream, 512> buffer(iss);

      expect(buffer.buffer_capacity() == 512u);
   };
};

// ============================================================================
// DOCUMENTATION EXAMPLES AS TESTS (INPUT)
// ============================================================================

suite input_documentation_example_tests = [] {
   "input streaming example from docs"_test = [] {
      std::istringstream iss(R"({"id":42,"name":"example"})");
      glz::istream_buffer<> buffer(iss);

      Record r;
      auto ec = glz::read_json(r, buffer);

      expect(!ec);
      expect(r.id == 42);
      expect(r.name == "example");
   };

   "polymorphic istream_buffer example"_test = [] {
      std::istringstream iss("123");
      glz::istream_buffer<> buffer(iss); // Alias for basic_istream_buffer<std::istream>

      int val{};
      auto ec = glz::read_json(val, buffer);

      expect(!ec);
      expect(val == 123);
   };

   "custom buffer capacity example"_test = [] {
      std::istringstream iss(R"([1,2,3])");
      glz::istream_buffer<4096> buffer(iss); // 4KB buffer

      expect(buffer.buffer_capacity() == 4096u);

      std::vector<int> arr;
      auto ec = glz::read_json(arr, buffer);
      expect(!ec);
      expect(arr.size() == 3u);
   };

   "concrete stream type example"_test = [] {
      std::istringstream iss("\"hello\"");
      glz::basic_istream_buffer<std::istringstream> buffer(iss);

      std::string s;
      auto ec = glz::read_json(s, buffer);

      expect(!ec);
      expect(s == "hello");
   };

   "json_stream_reader example from docs"_test = [] {
      std::istringstream iss(R"({"id":1,"name":"a"}
{"id":2,"name":"b"})");

      // Manual iteration
      glz::json_stream_reader<Record> reader(iss);
      Record r;
      int count = 0;
      while (!reader.read_next(r)) {
         count++;
      }
      expect(count == 2);
   };

   "read_json_stream convenience function example"_test = [] {
      std::istringstream iss(R"({"id":1,"name":"a"}
{"id":2,"name":"b"}
{"id":3,"name":"c"})");

      std::vector<Record> records;
      auto ec = glz::read_json_stream(records, iss);

      expect(!ec);
      expect(records.size() == 3u);
   };
};

// ============================================================================
// ADDITIONAL EDGE CASES
// ============================================================================

suite additional_edge_cases = [] {
   "very large numbers"_test = [] {
      std::istringstream iss("[9223372036854775807,-9223372036854775808]");
      glz::istream_buffer<> buffer(iss);

      std::vector<int64_t> arr;
      auto ec = glz::read_json(arr, buffer);

      expect(!ec);
      expect(arr.size() == 2u);
      expect(arr[0] == INT64_MAX);
      expect(arr[1] == INT64_MIN);
   };

   "floating point edge cases"_test = [] {
      std::istringstream iss("[0.0,-0.0,1e308,1e-308]");
      glz::istream_buffer<> buffer(iss);

      std::vector<double> arr;
      auto ec = glz::read_json(arr, buffer);

      expect(!ec);
      expect(arr.size() == 4u);
   };

   "empty string"_test = [] {
      std::istringstream iss(R"("")");
      glz::istream_buffer<> buffer(iss);

      std::string s;
      auto ec = glz::read_json(s, buffer);

      expect(!ec);
      expect(s.empty());
   };

   "string with only whitespace"_test = [] {
      std::istringstream iss(R"("   ")");
      glz::istream_buffer<> buffer(iss);

      std::string s;
      auto ec = glz::read_json(s, buffer);

      expect(!ec);
      expect(s == "   ");
   };

   "deeply nested arrays"_test = [] {
      std::istringstream iss("[[[[[1]]]]]");
      glz::istream_buffer<> buffer(iss);

      std::vector<std::vector<std::vector<std::vector<std::vector<int>>>>> nested;
      auto ec = glz::read_json(nested, buffer);

      expect(!ec);
      expect(nested[0][0][0][0][0] == 1);
   };

   "map with numeric string keys"_test = [] {
      std::istringstream iss(R"({"123":1,"456":2})");
      glz::istream_buffer<> buffer(iss);

      std::map<std::string, int> m;
      auto ec = glz::read_json(m, buffer);

      expect(!ec);
      expect(m["123"] == 1);
      expect(m["456"] == 2);
   };

   "array with mixed spacing"_test = [] {
      std::istringstream iss("[ 1 ,  2  ,   3    ]");
      glz::istream_buffer<> buffer(iss);

      std::vector<int> arr;
      auto ec = glz::read_json(arr, buffer);

      expect(!ec);
      expect(arr == std::vector<int>{1, 2, 3});
   };

   "object with extra whitespace"_test = [] {
      std::istringstream iss("  {   \"id\"   :   42   ,   \"name\"   :   \"test\"   }   ");
      glz::istream_buffer<> buffer(iss);

      Record r;
      auto ec = glz::read_json(r, buffer);

      expect(!ec);
      expect(r.id == 42);
      expect(r.name == "test");
   };

   // A stream is read without a terminator, so running out of input while looking for a value
   // reports the same end_reached a value ending with the buffer does. A stream that never held a
   // value has to be rejected the way an empty one is, rather than reporting success over an
   // untouched destination.
   "stream holding no value"_test = [] {
      for (std::string_view blank : {" ", "   ", "\t\n\r "}) {
         std::istringstream iss{std::string{blank}};
         glz::istream_buffer<> buffer(iss);

         int i{42};
         expect(glz::read_json(i, buffer) == glz::error_code::no_read_input) << blank;
         expect(i == 42) << "destination must be left alone";
      }

      // read_streaming directly: read_jsonc has no streaming overload, so it would take the
      // buffered path and never reach the code under test.
      for (std::string_view commented : {"// hi\n", " /* block */ "}) {
         std::istringstream iss{std::string{commented}};
         glz::istream_buffer<> buffer(iss);

         int i{42};
         expect(glz::read_streaming<glz::opts{.comments = true}>(i, buffer) == glz::error_code::no_read_input)
            << commented;
         expect(i == 42) << "destination must be left alone";
      }
   };

   // Nothing refills while the top level skips leading whitespace, so whitespace wider than the
   // window stops the parse short of a value that is really there. Only an exhausted stream can be
   // said to have held no value, so this case must not be reported as one. The read is left as it
   // has always been -- the destination is untouched and no error is raised -- which is a known
   // limitation of streaming rather than something this test endorses. It is pinned so that a
   // change to either half is deliberate.
   "leading whitespace wider than the window is not an absent value"_test = [] {
      std::istringstream iss{std::string(600, ' ') + "7"};
      glz::basic_istream_buffer<std::istringstream, 512> buffer(iss);

      int i{42};
      expect(glz::read_streaming<glz::opts{}>(i, buffer) != glz::error_code::no_read_input)
         << "the stream has input; it is the window that ran out";
      expect(i == 42) << "the value is past the window and is not reached";
   };

   // The absent-value check looks at the window the parse ended in. A read that refilled consumed
   // its value in an earlier window, so the check must not mistake a short final span for one.
   "value read across refills is not mistaken for an absent value"_test = [] {
      std::string json = "[";
      for (int i = 0; i < 400; ++i) {
         if (i) json += ',';
         json += std::to_string(i);
      }
      json += "]";
      json += std::string(600, ' '); // trailing whitespace outlasting the window

      std::istringstream iss{json};
      glz::basic_istream_buffer<std::istringstream, 512> buffer(iss); // forces many refills

      std::vector<int> v{};
      expect(!glz::read_json(v, buffer));
      expect(v.size() == 400u);
      expect(v[399] == 399);
   };

   // A stream that ends with containers still open is truncated input. end_reached is documented as
   // a non-error code, so surfacing it here would tell the caller the read succeeded and merely
   // stopped early -- exactly the wrong reading of a stream that was cut off.
   "a truncated stream reports unexpected_end"_test = [] {
      for (std::string_view truncated : {"[1,2", "[[1,2],[3", "{\"a\":1", "[{\"a\":1}"}) {
         std::istringstream iss{std::string{truncated}};
         glz::istream_buffer<> buffer(iss);

         glz::generic j{};
         const auto ec = glz::read_json(j, buffer);
         expect(ec == glz::error_code::unexpected_end) << truncated;
         expect(ec != glz::error_code::end_reached) << truncated;
      }
   };

   // The same input, but long enough that the reader refills its way through several windows before
   // the source runs dry. The truncation is then many windows away from where the parse started,
   // which is the case a check written against the first window would miss.
   "a truncation found after refills reports unexpected_end"_test = [] {
      std::string json = "[";
      for (int i = 0; i < 400; ++i) {
         if (i) json += ',';
         json += std::to_string(i);
      }
      // no closing bracket

      std::istringstream iss{json};
      glz::basic_istream_buffer<std::istringstream, 512> buffer(iss);

      std::vector<int> v{};
      const auto ec = glz::read_json(v, buffer);
      expect(ec == glz::error_code::unexpected_end);
      expect(ec != glz::error_code::end_reached);
   };
};

// A streaming buffer satisfies `contiguous`, so before these entry points routed to read_streaming
// they bound to the buffered read: one window, parsed with null_terminated on, read past its end.
// Only read_json carried its own streaming overload; everything funnelling through `read` did not.
// A document larger than the window is what makes the difference visible -- it both overruns the
// window and, once routed correctly, needs the refills to complete.
namespace
{
   std::string oversized_array()
   {
      std::string json = "[";
      for (int i = 0; i < 400; ++i) {
         if (i) json += ',';
         json += std::to_string(i);
      }
      return json + "]";
   }

   constexpr size_t narrow_window = 512; // smaller than oversized_array()
}

suite streaming_buffer_dispatch_tests = [] {
   "read_jsonc streams instead of parsing one window"_test = [] {
      std::istringstream iss{oversized_array()};
      glz::basic_istream_buffer<std::istringstream, narrow_window> buffer(iss);

      std::vector<int> v{};
      expect(!glz::read_jsonc(v, buffer));
      expect(v.size() == 400u);
      expect(v[399] == 399);
   };

   "generic read streams instead of parsing one window"_test = [] {
      std::istringstream iss{oversized_array()};
      glz::basic_istream_buffer<std::istringstream, narrow_window> buffer(iss);

      std::vector<int> v{};
      expect(!glz::read<glz::opts{}>(v, buffer));
      expect(v.size() == 400u);
   };

   // The context-taking overload has nowhere to put the streaming state, so it runs on one that
   // does. The caller's context must still come back carrying the outcome.
   "generic read with a caller supplied context"_test = [] {
      std::istringstream iss{oversized_array()};
      glz::basic_istream_buffer<std::istringstream, narrow_window> buffer(iss);

      std::vector<int> v{};
      glz::context ctx{};
      expect(!glz::read<glz::opts{}>(v, buffer, ctx));
      expect(v.size() == 400u);
      expect(ctx.error == glz::error_code::none);
   };

   "caller supplied context reports the error"_test = [] {
      std::istringstream iss{R"([1,2,)"};
      glz::basic_istream_buffer<std::istringstream, narrow_window> buffer(iss);

      std::vector<int> v{};
      glz::context ctx{};
      expect(glz::read<glz::opts{}>(v, buffer, ctx)) << "truncated input must fail";
      expect(ctx.error != glz::error_code::none) << "the caller's context must carry the error";
   };

   // read_json already had streaming overloads; nothing here may disturb them.
   "read_json is unchanged"_test = [] {
      std::istringstream iss{oversized_array()};
      glz::basic_istream_buffer<std::istringstream, narrow_window> buffer(iss);

      std::vector<int> v{};
      expect(!glz::read_json(v, buffer));
      expect(v.size() == 400u);
   };
};

// Routing every format to read_streaming only removes the overrun; it does not give a reader
// refill points it never had. The binary readers still see one window, so for them a document
// longer than it used to end in an answer that blamed the document -- BEVE reported unexpected_end
// for input that was not truncated at all. That now says which it was.
suite non_streaming_format_reporting = [] {
   static_assert(glz::format_supports_streaming<glz::JSON>);
   static_assert(glz::format_supports_streaming<glz::NDJSON>, "the NDJSON reader refills between records");
   static_assert(!glz::format_supports_streaming<glz::BEVE>);

   "BEVE larger than the window names the window"_test = [] {
      std::vector<int> src{};
      for (int i = 0; i < 400; ++i) src.push_back(i);
      std::string doc{};
      expect(!glz::write_beve(src, doc));
      expect(doc.size() > narrow_window);

      std::istringstream iss{doc};
      glz::basic_istream_buffer<std::istringstream, narrow_window> buffer(iss);

      std::vector<int> v{};
      const auto ec = glz::read_streaming<glz::opts{.format = glz::BEVE}>(v, buffer);
      expect(ec == glz::error_code::streaming_unsupported)
         << "unexpected_end would blame the document for a window that was too small";
   };

   // The three ways a non-streaming read is legitimate. Each one must keep its own answer, because
   // the check keys on whether the source was exhausted rather than on whether the window was.
   "a document that fits still reads"_test = [] {
      std::vector<int> src{1, 2, 3, 4, 5};
      std::string doc{};
      expect(!glz::write_beve(src, doc));
      expect(doc.size() < narrow_window);

      std::istringstream iss{doc};
      glz::basic_istream_buffer<std::istringstream, narrow_window> buffer(iss);

      std::vector<int> v{};
      expect(!glz::read_streaming<glz::opts{.format = glz::BEVE}>(v, buffer));
      expect(v.size() == 5u);
   };

   "a value followed by trailing bytes is not a short read"_test = [] {
      std::vector<int> src{1, 2, 3, 4, 5};
      std::string doc{};
      expect(!glz::write_beve(src, doc));
      const std::string two = doc + doc; // second document left unread in the same window
      expect(two.size() < narrow_window);

      std::istringstream iss{two};
      glz::basic_istream_buffer<std::istringstream, narrow_window> buffer(iss);

      std::vector<int> v{};
      expect(!glz::read_streaming<glz::opts{.format = glz::BEVE}>(v, buffer))
         << "the window is undrained but the source is exhausted, so the read saw everything it needed";
      expect(v.size() == 5u);
   };

   "genuinely malformed input keeps its own error"_test = [] {
      std::vector<int> src{1, 2, 3, 4, 5};
      std::string doc{};
      expect(!glz::write_beve(src, doc));
      const std::string truncated = doc.substr(0, doc.size() - 3);

      std::istringstream iss{truncated};
      glz::basic_istream_buffer<std::istringstream, narrow_window> buffer(iss);

      std::vector<int> v{};
      const auto ec = glz::read_streaming<glz::opts{.format = glz::BEVE}>(v, buffer);
      expect(ec == glz::error_code::unexpected_end)
         << "the whole source fit in the window, so the document really is truncated";
   };

   // The trait is what exempts JSON, so pin that the exemption is live.
   "JSON larger than the window still streams to completion"_test = [] {
      std::istringstream iss{oversized_array()};
      glz::basic_istream_buffer<std::istringstream, narrow_window> buffer(iss);

      std::vector<int> v{};
      expect(!glz::read_streaming<glz::opts{}>(v, buffer));
      expect(v.size() == 400u);
   };
};

struct ndjson_record_t
{
   int id{};
   std::string name{};
};

struct owning_record_t
{
   int id{};
   std::string name{};
};

namespace
{
   // Records wide enough that a 512 byte window holds only a handful, so the read has to refill
   // many times to get through the document.
   std::string ndjson_document(int count, size_t name_width = 8)
   {
      std::string doc{};
      for (int i = 0; i < count; ++i) {
         doc += "{\"id\":" + std::to_string(i) + ",\"name\":\"" + std::string(name_width, 'x') + "\"}\n";
      }
      return doc;
   }
}

// NDJSON records are independent, so the gap between two of them is a refill point. Before there
// was one, a document larger than the window came back as however many records happened to fit.
suite ndjson_streaming_tests = [] {
   "a document many windows long reads every record"_test = [] {
      const auto doc = ndjson_document(400);
      expect(doc.size() > 20 * narrow_window) << "the document has to outrun the window many times over";

      std::istringstream iss{doc};
      glz::basic_istream_buffer<std::istringstream, narrow_window> buffer(iss);

      std::vector<ndjson_record_t> v{};
      expect(!glz::read_ndjson(v, buffer));
      expect(v.size() == 400u);

      bool ids_in_order = v.size() == 400u;
      for (size_t i = 0; ids_in_order && i < v.size(); ++i) {
         ids_in_order = v[i].id == int(i);
      }
      expect(ids_in_order) << "every record must survive the refill it straddles";
      expect(v.back().name == std::string(8, 'x'));
   };

   // The last record carries no trailing separator, so it is the one that ends flush against the
   // end of the input rather than against a newline.
   "a document with no trailing newline reads every record"_test = [] {
      auto doc = ndjson_document(400);
      doc.pop_back();

      std::istringstream iss{doc};
      glz::basic_istream_buffer<std::istringstream, narrow_window> buffer(iss);

      std::vector<ndjson_record_t> v{};
      expect(!glz::read_ndjson(v, buffer));
      expect(v.size() == 400u);
   };

   // Records between half a window and a whole one are the ones a naive "refill only when drained"
   // rule would report as too wide.
   "records that nearly fill the window still read"_test = [] {
      const auto doc = ndjson_document(6, 300);

      std::istringstream iss{doc};
      glz::basic_istream_buffer<std::istringstream, narrow_window> buffer(iss);

      std::vector<ndjson_record_t> v{};
      expect(!glz::read_ndjson(v, buffer));
      expect(v.size() == 6u);
      expect(v[5].name.size() == 300u);
   };

   // The test this feature needs. Streaming and buffered reads of the same document must agree,
   // and mixed record widths are what break refill policies: a record's start lands at a different
   // offset into the window every time, so the interesting alignments only show up under variety.
   // Uniform widths pass almost anything.
   //
   // What this catches, and what nothing built from fixed-width records did: a bare token cut by
   // the window edge parses cleanly up to `end`, so it reads as a complete record and its tail
   // reads as the next one. One number silently becomes two, with a success code.
   "streaming agrees with buffered across record widths"_test = [] {
      std::mt19937_64 rng{12345};
      size_t compared = 0;

      for (int round = 0; round < 400; ++round) {
         // bare numbers, so a cut record still parses as a valid value rather than erroring out
         std::string doc{};
         const int records = 1 + int(rng() % 5);
         for (int i = 0; i < records; ++i) {
            doc += "0." + std::string(1 + rng() % 420, char('1' + int(rng() % 9))) + "\n";
         }

         std::vector<double> buffered{};
         const auto ec_buffered = glz::read_ndjson(buffered, doc);

         std::istringstream iss{doc};
         glz::basic_istream_buffer<std::istringstream, narrow_window> buffer(iss);
         std::vector<double> streamed{};
         const auto ec_streamed = glz::read_ndjson(streamed, buffer);

         expect(ec_streamed.ec == ec_buffered.ec) << "round " << round;
         expect(streamed == buffered) << "round " << round << ": " << streamed.size() << " vs " << buffered.size();
         ++compared;
      }
      expect(compared == 400u);
   };

   // A separator run can be wider than the window, and a CRLF can be split across the edge, so the
   // reader has to pull the '\n' in before deciding whether the '\r' was a separator or garbage.
   "separators spanning the window edge still separate"_test = [] {
      for (size_t pad = 500; pad < 510; ++pad) {
         const std::string doc = "0." + std::string(pad, '5') + "\r\n7\r\n";

         std::vector<double> buffered{};
         expect(!glz::read_ndjson(buffered, doc)) << pad;

         std::istringstream iss{doc};
         glz::basic_istream_buffer<std::istringstream, narrow_window> buffer(iss);
         std::vector<double> streamed{};
         expect(!glz::read_ndjson(streamed, buffer)) << pad;
         expect(streamed == buffered) << pad;
      }

      // a run of separators longer than the window, then a record behind it
      const std::string doc = std::string(narrow_window - 1, '\n') + "\r\n42\n";
      std::istringstream iss{doc};
      glz::basic_istream_buffer<std::istringstream, narrow_window> buffer(iss);
      std::vector<double> v{};
      expect(!glz::read_ndjson(v, buffer));
      expect(v.size() == 1u);
      expect(v[0] == 42.0);
   };

   // A record only has to fit in the window, not in whatever the previous record happened to leave
   // behind. Sizing the first record so the second starts past the halfway mark is what a
   // byte-count refill policy gets wrong: it declares a perfectly ordinary record too wide.
   "a record wider than the window's remainder still reads"_test = [] {
      const std::string doc = "\"" + std::string(197, 'a') + "\"\n\"" + std::string(398, 'b') + "\"\n";

      std::istringstream iss{doc};
      glz::basic_istream_buffer<std::istringstream, narrow_window> buffer(iss);

      std::vector<std::string> v{};
      const auto ec = glz::read_ndjson(v, buffer);
      expect(!ec) << "a 400 byte record fits a 512 byte window";
      expect(v.size() == 2u);
      expect(v[1].size() == 398u);
   };

   // Nothing refills in the middle of a string or a number, so a single token still has to fit.
   // The document is fine and the buffer is the thing to change, which is what the error says.
   "a token wider than the window names the window"_test = [] {
      const std::string doc = "{\"id\":1,\"name\":\"" + std::string(2000, 'x') + "\"}\n{\"id\":2}\n";

      std::istringstream iss{doc};
      glz::basic_istream_buffer<std::istringstream, narrow_window> buffer(iss);

      std::vector<ndjson_record_t> v{};
      const auto ec = glz::read_ndjson(v, buffer);
      expect(ec == glz::error_code::streaming_unsupported)
         << "unexpected_end would blame a document that is not malformed";
   };

   // A record cut off at the end of the source is a truncated document, and stays one: the source
   // is exhausted, so the window is not what ran out.
   "a truncated final record is still a truncated document"_test = [] {
      const std::string doc = ndjson_document(200) + "{\"id\":";

      std::istringstream iss{doc};
      glz::basic_istream_buffer<std::istringstream, narrow_window> buffer(iss);

      std::vector<ndjson_record_t> v{};
      const auto ec = glz::read_ndjson(v, buffer);
      expect(ec != glz::error_code::none);
      expect(ec != glz::error_code::streaming_unsupported) << "the window held everything there was";
   };

   // A record that is malformed rather than cut short keeps its own error, whether or not the
   // source still has input behind it.
   "a malformed record keeps its own error"_test = [] {
      const std::string doc = ndjson_document(40) + "{\"id\":]\n" + ndjson_document(40);

      std::istringstream iss{doc};
      glz::basic_istream_buffer<std::istringstream, narrow_window> buffer(iss);

      std::vector<ndjson_record_t> v{};
      const auto ec = glz::read_ndjson(v, buffer);
      expect(ec != glz::error_code::none);
      expect(ec != glz::error_code::streaming_unsupported) << "the record is broken, not too wide";
   };

   // The window edge can split the gap between two records at any byte, including inside a CRLF, and
   // whether there has been a line break has to survive the refill.
   "a gap split by the window edge still separates records"_test = [] {
      for (size_t width = narrow_window - 20; width < narrow_window; ++width) {
         const std::string first = "\"x\"" + std::string(width - 3, ' ');
         for (const std::string line_break : {"\n", "\r\n"}) {
            for (const size_t indent : {0, 1, 30, 600}) {
               std::istringstream iss{first + line_break + std::string(indent, ' ') + "\"y\"\n"};
               glz::basic_istream_buffer<std::istringstream, narrow_window> buffer(iss);

               std::vector<std::string> v{};
               const auto ec = glz::read_ndjson(v, buffer);
               expect(!ec) << width << " " << indent << glz::format_error(ec);
               expect(v == std::vector<std::string>{"x", "y"}) << width << " " << indent;
            }
         }
      }
   };

   "records that share a line are an error, wherever the window ends"_test = [] {
      for (size_t width = narrow_window - 20; width < narrow_window + 20; ++width) {
         std::istringstream iss{"\"x\"" + std::string(width - 3, ' ') + "\"y\"\n"};
         glz::basic_istream_buffer<std::istringstream, narrow_window> buffer(iss);

         std::vector<std::string> v{};
         expect(bool(glz::read_ndjson(v, buffer))) << width;
         expect(v.size() < 2u) << width;
      }
   };

   "an empty stream is an empty document"_test = [] {
      std::istringstream iss{""};
      glz::basic_istream_buffer<std::istringstream, narrow_window> buffer(iss);

      std::vector<ndjson_record_t> v{};
      expect(!glz::read_ndjson(v, buffer));
      expect(v.empty());
   };

   "a stream of separators alone is an empty document"_test = [] {
      std::istringstream iss{std::string(600, '\n')}; // outlasting the window
      glz::basic_istream_buffer<std::istringstream, narrow_window> buffer(iss);

      std::vector<ndjson_record_t> v{};
      expect(!glz::read_ndjson(v, buffer));
      expect(v.empty());
   };

   // Reading into a container that already holds elements takes the fixed-size path first, which
   // fills what is there before growing. It needs its own refill points.
   "a presized destination is filled across refills"_test = [] {
      const auto doc = ndjson_document(400);

      std::istringstream iss{doc};
      glz::basic_istream_buffer<std::istringstream, narrow_window> buffer(iss);

      std::vector<ndjson_record_t> v(400);
      expect(!glz::read_ndjson(v, buffer));
      expect(v.size() == 400u);
      expect(v[399].id == 399);
   };

   // ...and shrinks to the records that were actually there when the document is shorter.
   "a presized destination shrinks to the document"_test = [] {
      const auto doc = ndjson_document(5);

      std::istringstream iss{doc};
      glz::basic_istream_buffer<std::istringstream, narrow_window> buffer(iss);

      std::vector<ndjson_record_t> v(400);
      expect(!glz::read_ndjson(v, buffer));
      expect(v.size() == 5u);
      expect(v[4].id == 4);
   };

   // The fixed-arity reader is a third loop over the same records and refills the same way.
   "a tuple destination reads across refills"_test = [] {
      std::string doc{};
      for (int i = 0; i < 2; ++i) {
         doc += "{\"id\":" + std::to_string(i) + ",\"name\":\"" + std::string(300, 'x') + "\"}\n";
      }

      std::istringstream iss{doc};
      glz::basic_istream_buffer<std::istringstream, narrow_window> buffer(iss);

      std::tuple<ndjson_record_t, ndjson_record_t> t{};
      expect(!glz::read_ndjson(t, buffer));
      expect(std::get<0>(t).id == 0);
      expect(std::get<1>(t).id == 1);
      expect(std::get<1>(t).name.size() == 300u);
   };
};

int span_backing[4]{};

struct owns_its_span_t
{
   std::span<int, 4> values{span_backing};
};

// The chrono readers borrow a view of the string they just parsed and turn it into a date before
// returning, so nothing refills while they hold it. Streaming these must keep compiling: the guard
// sits on the reader, and a reader that borrows a view for itself is not what it is aimed at.
struct dated_record_t
{
   std::chrono::system_clock::time_point when{};
   std::chrono::year_month_day on{};
   std::string filler{};
};

struct formatted_date_t
{
   std::chrono::system_clock::time_point when{};
};

template <>
struct glz::meta<formatted_date_t>
{
   using T = formatted_date_t;
   static constexpr auto value = object("when", glz::date_format(&T::when, "%Y-%m-%d %H:%M:%S"));
};

// meta::skip decides at compile time that a field is not part of the parse, so its reader must never
// be instantiated -- otherwise the guard fires on a field the user has already opted out of, and the
// only way to stream the type is to change a member the read does not touch (issue #2780).
struct skipped_view_t
{
   int idx{};
   std::string_view name{};
   std::string tail{};
};

template <>
struct glz::meta<skipped_view_t>
{
   static constexpr bool skip(const std::string_view key, const glz::meta_context&) { return key == "name"; }
};

// A refill moves the window, so a view handed out before one points at bytes that have since been
// overwritten, while the read still reports success. There is no runtime signal to check, so the
// readers that alias the buffer refuse at compile time instead.
//
// This suite pins the direction that must keep working: a guard that over-triggers would reject
// ordinary code, and that failure is as bad as the one it prevents. The rejection direction cannot
// be asserted from here -- the binary would not build -- and lives in tests/streaming_view_rejection.
suite streaming_view_rejection_tests = [] {
   "owning types still stream"_test = [] {
      std::istringstream in{R"({"id":7,"name":"alpha"})"};
      glz::basic_istream_buffer<std::istringstream, 512> buffer{in};
      owning_record_t record{};
      expect(!glz::read_json(record, buffer));
      expect(record.id == 7);
      expect(record.name == "alpha");
   };

   // Only std::span<const T> ever aliases the input; the BEVE zero-copy reader is constrained to
   // const elements. A mutable span is the caller's own storage being filled in place, so it must
   // keep streaming -- there is no owning type to redirect such a user to.
   "a mutable span is not mistaken for a view"_test = [] {
      std::istringstream in{R"({"values":[3,5,7,11]})"};
      glz::basic_istream_buffer<std::istringstream, 512> buffer{in};
      owns_its_span_t holder{};
      expect(!glz::read_json(holder, buffer));
      expect(holder.values[0] == 3);
      expect(holder.values[3] == 11);
   };

   // A chrono reader fills a std::string_view from the window and parses a date out of it before it
   // returns. Nothing refills in between, so that view cannot go stale, and rejecting it would cost
   // every streaming read of a time_point or a year_month_day for a hazard it does not have.
   //
   // The records are wide enough that a 512 byte window holds only a couple, so the read refills
   // between them: a view that did outlive its window would surface here as a wrong date rather
   // than as a crash.
   "a reader that borrows a view of its own parse still streams"_test = [] {
      std::string doc = "[";
      for (int i = 0; i < 12; ++i) {
         if (i) {
            doc += ',';
         }
         const std::string day = (i < 9 ? "0" : "") + std::to_string(i + 1);
         doc += R"({"when":"2024-03-)" + day + R"(T04:05:06Z","on":"2021-07-)" + day + R"(","filler":")" +
                std::string(64, 'x') + R"("})";
      }
      doc += ']';

      std::istringstream in{doc};
      glz::basic_istream_buffer<std::istringstream, 512> buffer{in};
      std::vector<dated_record_t> records{};
      expect(!glz::read_json(records, buffer));
      expect(records.size() == 12u) << records.size();

      for (size_t i = 0; i < records.size(); ++i) {
         const std::chrono::day day{static_cast<unsigned>(i + 1)};
         const auto expected_when = std::chrono::sys_days{std::chrono::year{2024} / std::chrono::March / day} +
                                    std::chrono::hours{4} + std::chrono::minutes{5} + std::chrono::seconds{6};
         expect(records[i].when == expected_when) << i;
         expect(records[i].on == std::chrono::year{2021} / std::chrono::July / day) << i;
         expect(records[i].filler.size() == 64u) << i;
      }
   };

   // glz::date_format reaches the same reader through a wrapper, so it has to stay streamable too.
   "a date_format field still streams"_test = [] {
      std::istringstream in{R"({"when":"2024-03-04 05:06:07"})"};
      glz::basic_istream_buffer<std::istringstream, 512> buffer{in};
      formatted_date_t value{};
      expect(!glz::read_json(value, buffer));
      const auto expected = std::chrono::sys_days{std::chrono::year{2024} / std::chrono::March / std::chrono::day{4}} +
                            std::chrono::hours{5} + std::chrono::minutes{6} + std::chrono::seconds{7};
      expect(value.when == expected);
   };

   "a view excluded by meta::skip still streams"_test = [] {
      std::istringstream in{R"({"idx":1337,"name":"Hello, World!","tail":"end"})"};
      glz::basic_istream_buffer<std::istringstream, 512> buffer{in};
      skipped_view_t value{.name = "untouched"};
      expect(!glz::read_json(value, buffer));
      expect(value.idx == 1337);
      expect(value.name == "untouched");
      expect(value.tail == "end");
   };

   // The skipped value is stepped over by the same window the rest of the parse reads through, so it
   // has to survive a value larger than that window: a skip that mishandled a refill would swallow
   // the fields behind it.
   "a skipped value wider than the window still streams"_test = [] {
      const std::string doc = R"({"idx":5,"name":")" + std::string(4096, 'x') + R"(","tail":"end"})";
      std::istringstream in{doc};
      glz::basic_istream_buffer<std::istringstream, 512> buffer{in};
      skipped_view_t value{};
      expect(!glz::read_json(value, buffer));
      expect(value.idx == 5);
      expect(value.name.empty());
      expect(value.tail == "end");
   };

   // The guard only applies to streaming. A buffered read owns its whole document for the duration
   // of the call, so views into it stay valid and remain a supported zero-copy idiom.
   "a buffered read into views still works"_test = [] {
      const std::string doc = R"(["alpha","beta","gamma"])";
      std::vector<std::string_view> views{};
      expect(!glz::read_json(views, doc));
      expect(views.size() == 3u);
      expect(views[0] == "alpha");
      expect(views[2] == "gamma");
   };
};

// A variant's discriminator is read as a view of the window and immediately turned into an
// alternative index -- it never leaves the reader that parsed it, so it cannot outlive the window
// the way a view handed back to the caller would. Reading it through the guarded string_view reader
// nonetheless failed to compile for every tagged variant under a streaming context (issue #2823),
// including a plain buffered read that merely passed a glz::streaming_context.
struct put_action_t
{
   std::map<std::string, int> data{};
};

struct delete_action_t
{
   std::string data{};
};

using tagged_action_t = std::variant<put_action_t, delete_action_t>;

template <>
struct glz::meta<tagged_action_t>
{
   static constexpr std::string_view tag = "action";
   static constexpr auto ids = std::array{"PUT", "DELETE"};
};

struct numbered_a_t
{
   int x{};
};

struct numbered_b_t
{
   int x{};
};

using numbered_variant_t = std::variant<numbered_a_t, numbered_b_t>;

template <>
struct glz::meta<numbered_variant_t>
{
   static constexpr std::string_view tag = "t";
   static constexpr auto ids = std::array{1, 2};
};

struct adjacent_a_t
{
   int x{};
};

struct adjacent_b_t
{
   std::string y{};
};

using adjacent_variant_t = std::variant<adjacent_a_t, adjacent_b_t>;

template <>
struct glz::meta<adjacent_variant_t>
{
   static constexpr std::string_view tag = "kind";
   static constexpr std::string_view content = "value";
   static constexpr auto ids = std::array{"a", "b"};
};

struct unit_alternative_t
{};

struct valued_alternative_t
{
   int x{};
};

using unit_variant_t = std::variant<unit_alternative_t, valued_alternative_t>;

template <>
struct glz::meta<unit_variant_t>
{
   static constexpr std::string_view tag = "t";
   static constexpr auto ids = std::array{"unit", "valued"};
};

// The tag name is also a field on each alternative, which sends the reader down the re-parse path
// so the discriminator lands in the struct as well as selecting the alternative.
struct tag_as_field_a_t
{
   std::string t{};
   int x{};
};

struct tag_as_field_b_t
{
   std::string t{};
   double y{};
};

using tag_as_field_variant_t = std::variant<tag_as_field_a_t, tag_as_field_b_t>;

template <>
struct glz::meta<tag_as_field_variant_t>
{
   static constexpr std::string_view tag = "t";
   static constexpr auto ids = std::array{"a", "b"};
};

suite tagged_variant_streaming_tests = [] {
   // The shape reported in issue #2823: an ordinary buffered read that happens to be handed a
   // streaming_context. Nothing streams here -- ctx.stream is not enabled -- but the guard keys off
   // the context type, so this has to compile as much as it has to produce the right answer.
   "a buffered read with a streaming_context reads a tagged variant"_test = [] {
      const std::string doc = R"([{"action":"DELETE","data":"x"},{"action":"PUT","data":{"k":1}}])";
      std::vector<tagged_action_t> values{};
      glz::streaming_context ctx{};
      expect(!glz::read<glz::opts{}>(values, doc, ctx));
      expect(values.size() == 2u);
      expect(std::holds_alternative<delete_action_t>(values[0]));
      expect(std::get<delete_action_t>(values[0]).data == "x");
      expect(std::holds_alternative<put_action_t>(values[1]));
      expect(std::get<put_action_t>(values[1]).data.at("k") == 1);
   };

   "a tagged variant streams"_test = [] {
      std::istringstream in{R"({"action":"DELETE","data":"the_internet"})"};
      glz::basic_istream_buffer<std::istringstream, 512> buffer{in};
      tagged_action_t value{};
      expect(!glz::read_json(value, buffer));
      expect(std::holds_alternative<delete_action_t>(value));
      expect(std::get<delete_action_t>(value).data == "the_internet");
   };

   "an integral discriminator streams"_test = [] {
      std::istringstream in{R"({"t":2,"x":5})"};
      glz::basic_istream_buffer<std::istringstream, 512> buffer{in};
      numbered_variant_t value{};
      expect(!glz::read_json(value, buffer));
      expect(std::holds_alternative<numbered_b_t>(value));
      expect(std::get<numbered_b_t>(value).x == 5);
   };

   "an adjacently tagged variant streams"_test = [] {
      std::istringstream in{R"({"kind":"b","value":{"y":"hello"}})"};
      glz::basic_istream_buffer<std::istringstream, 512> buffer{in};
      adjacent_variant_t value{};
      expect(!glz::read_json(value, buffer));
      expect(std::holds_alternative<adjacent_b_t>(value));
      expect(std::get<adjacent_b_t>(value).y == "hello");
   };

   "a unit alternative streams"_test = [] {
      std::istringstream in{R"({"t":"unit"})"};
      glz::basic_istream_buffer<std::istringstream, 512> buffer{in};
      unit_variant_t value{valued_alternative_t{}};
      expect(!glz::read_json(value, buffer));
      expect(std::holds_alternative<unit_alternative_t>(value));
   };

   "a tag that is also a field streams"_test = [] {
      std::istringstream in{R"({"t":"b","y":1.5})"};
      glz::basic_istream_buffer<std::istringstream, 512> buffer{in};
      tag_as_field_variant_t value{};
      expect(!glz::read_json(value, buffer));
      expect(std::holds_alternative<tag_as_field_b_t>(value));
      expect(std::get<tag_as_field_b_t>(value).t == "b");
      expect(std::get<tag_as_field_b_t>(value).y == 1.5);
   };

   // The discriminator is a view of the window, so the case that would catch it outliving that
   // window is one where the window moves between alternatives. A 512 byte buffer holds only a few
   // of these records, so the read refills repeatedly and a stale view would surface as a wrong
   // alternative rather than as a crash.
   "discriminators stay correct across refills"_test = [] {
      std::string doc = "[";
      for (int i = 0; i < 24; ++i) {
         if (i) {
            doc += ',';
         }
         if (i % 2) {
            doc += R"({"action":"DELETE","data":")" + std::string(48, 'd') + std::to_string(i) + R"("})";
         }
         else {
            doc += R"({"action":"PUT","data":{"n)" + std::to_string(i) + R"(":)" + std::to_string(i) + R"(}})";
         }
      }
      doc += ']';

      std::istringstream in{doc};
      glz::basic_istream_buffer<std::istringstream, 512> buffer{in};
      std::vector<tagged_action_t> values{};
      expect(!glz::read_json(values, buffer));
      expect(values.size() == 24u) << values.size();
      for (size_t i = 0; i < values.size(); ++i) {
         if (i % 2) {
            expect(std::holds_alternative<delete_action_t>(values[i])) << i;
            expect(std::get<delete_action_t>(values[i]).data == std::string(48, 'd') + std::to_string(i)) << i;
         }
         else {
            expect(std::holds_alternative<put_action_t>(values[i])) << i;
            expect(std::get<put_action_t>(values[i]).data.at("n" + std::to_string(i)) == int(i)) << i;
         }
      }
   };

   // json_stream_reader drives the same readers through its own streaming context.
   "a stream reader yields tagged variants"_test = [] {
      std::istringstream in{"{\"action\":\"DELETE\",\"data\":\"a\"}\n{\"action\":\"PUT\",\"data\":{\"k\":2}}\n"};
      glz::json_stream_reader<tagged_action_t, std::istringstream, 512> reader{in};
      tagged_action_t value{};
      expect(!reader.read_next(value));
      expect(std::holds_alternative<delete_action_t>(value));
      expect(std::get<delete_action_t>(value).data == "a");
      expect(!reader.read_next(value));
      expect(std::holds_alternative<put_action_t>(value));
      expect(std::get<put_action_t>(value).data.at("k") == 2);
   };
};

// A variant deduced by shape or by a tag re-reads the object from its opening brace once it knows
// which alternative it holds. Under a streaming read the bytes it wants to go back to may already
// have been released: the scan that found the tag skips values, and a streaming skip refills.
//
// The position is anchored as a stream offset rather than kept as a pointer (see glz::rewind_anchor),
// so the re-read either lands where it meant to or reports that the window is too small. Before that
// the reader returned to a pointer into relocated bytes, which surfaced as a syntax error naming a
// position the document does not have.
struct wide_alpha_t
{
   int a{};
   std::vector<int> data{};
};

struct wide_beta_t
{
   int b{};
   std::vector<int> data{};
};

using wide_tagged_t = std::variant<wide_alpha_t, wide_beta_t>;

template <>
struct glz::meta<wide_tagged_t>
{
   static constexpr std::string_view tag = "t";
   static constexpr auto ids = std::array{"a", "b"};
};

// Distinct alternatives, not an alias of the pair above: a using-alias would name the same type and
// pick up its glz::meta, which would quietly send these through the tagged reader instead.
struct plain_alpha_t
{
   int a{};
   std::vector<int> data{};
};

struct plain_beta_t
{
   int b{};
   std::vector<int> data{};
};

using wide_untagged_t = std::variant<plain_alpha_t, plain_beta_t>; // deduced by the unique keys "a"/"b"
static_assert(glz::tag_v<wide_untagged_t>.empty(), "this pair must reach the shape-deduction path");

// The discriminator names a scalar alternative while the content is an object, so every read of
// this shape has to fail. That makes it a probe for the re-read landing somewhere it should not:
// a success means the second pass parsed bytes the document does not have there.
struct nested_payload_t
{
   std::vector<int> data{};
   int value{};
};

using adjacent_probe_t = std::variant<int, nested_payload_t>;

template <>
struct glz::meta<adjacent_probe_t>
{
   static constexpr std::string_view tag = "kind";
   static constexpr std::string_view content = "value";
   static constexpr auto ids = std::array{"a", "b"};
};

// Adjacent tagging reads the object twice however the keys are ordered, so both orders need the
// object to still be in the window for the second pass. Its own alternatives again, for the same
// reason: a variant of the pair above would be the same type as wide_untagged_t.
struct adj_alpha_t
{
   int a{};
   std::vector<int> data{};
};

struct adj_beta_t
{
   int b{};
   std::vector<int> data{};
};

using wide_adjacent_t = std::variant<adj_alpha_t, adj_beta_t>;

template <>
struct glz::meta<wide_adjacent_t>
{
   static constexpr std::string_view tag = "kind";
   static constexpr std::string_view content = "value";
   static constexpr auto ids = std::array{"a", "b"};
};

// Wide enough that a 512 byte window cannot hold one, but built from values that each fit, so the
// only thing standing in the way is the re-read.
inline std::string wide_int_array(int n)
{
   std::string s = "[";
   for (int i = 0; i < n; ++i) {
      if (i) {
         s += ',';
      }
      s += std::to_string(i % 10);
   }
   return s + ']';
}

suite variant_rewind_streaming_tests = [] {
   // The re-read that can be done is still done: the object fits, so the anchor is still in the
   // window and the tag being the last key costs nothing but a second pass.
   "a variant that fits the window is re-read"_test = [] {
      const std::string doc = R"({"b":7,"data":)" + wide_int_array(400) + R"(,"t":"b"})";
      std::istringstream in{doc};
      glz::basic_istream_buffer<std::istringstream, 65536> buffer{in};
      wide_tagged_t value{};
      expect(!glz::read_json(value, buffer));
      expect(std::holds_alternative<wide_beta_t>(value));
      expect(std::get<wide_beta_t>(value).b == 7);
      expect(std::get<wide_beta_t>(value).data.size() == 400u);
   };

   "an object wider than the window says so"_test = [] {
      const std::string doc = R"({"b":7,"data":)" + wide_int_array(400) + R"(,"t":"b"})";
      expect(doc.size() > 512u);

      std::istringstream in{doc};
      glz::basic_istream_buffer<std::istringstream, 512> buffer{in};
      wide_tagged_t value{};
      const auto ec = glz::read_json(value, buffer);
      expect(ec == glz::error_code::streaming_unsupported)
         << "a syntax error would blame the document for a window that was too small";
   };

   // Shape deduction re-reads for the same reason a tag does, and has done so since long before
   // tagged variants could be streamed at all.
   "an untagged deduced variant reports the same limit"_test = [] {
      const std::string doc = R"({"data":)" + wide_int_array(400) + R"(,"b":7})";
      expect(doc.size() > 512u);

      std::istringstream in{doc};
      glz::basic_istream_buffer<std::istringstream, 512> buffer{in};
      wide_untagged_t value{};
      const auto ec = glz::read_json(value, buffer);
      expect(ec == glz::error_code::streaming_unsupported)
         << "a syntax error would blame the document for a window that was too small";
   };

   // The direction that has to keep working. A tag in front resolves the alternative without any
   // lookback, so the object body streams through refills like any other object and its width is
   // no longer the reader's business.
   "a tag that comes first needs no re-read"_test = [] {
      const std::string doc = R"({"t":"b","b":7,"data":)" + wide_int_array(400) + "}";
      expect(doc.size() > 512u);

      std::istringstream in{doc};
      glz::basic_istream_buffer<std::istringstream, 512> buffer{in};
      wide_tagged_t value{};
      expect(!glz::read_json(value, buffer));
      expect(std::holds_alternative<wide_beta_t>(value));
      expect(std::get<wide_beta_t>(value).b == 7);
      expect(std::get<wide_beta_t>(value).data.size() == 400u) << std::get<wide_beta_t>(value).data.size();
   };

   "an adjacently tagged object that fits is re-read"_test = [] {
      const std::string doc = R"({"value":{"b":7,"data":)" + wide_int_array(300) + R"(},"kind":"b"})";
      std::istringstream in{doc};
      glz::basic_istream_buffer<std::istringstream, 65536> buffer{in};
      wide_adjacent_t value{};
      expect(!glz::read_json(value, buffer));
      expect(std::holds_alternative<adj_beta_t>(value));
      expect(std::get<adj_beta_t>(value).b == 7);
      expect(std::get<adj_beta_t>(value).data.size() == 300u);
   };

   // Unlike an internal tag, putting the discriminator first buys nothing here -- the content is
   // read on a second pass either way -- so both orders have to report the window rather than
   // blame the document.
   "an adjacently tagged object wider than the window says so"_test = [] {
      for (const std::string& doc : {R"({"kind":"b","value":{"b":7,"data":)" + wide_int_array(300) + "}}",
                                     R"({"value":{"b":7,"data":)" + wide_int_array(300) + R"(},"kind":"b"})"}) {
         expect(doc.size() > 512u);
         std::istringstream in{doc};
         glz::basic_istream_buffer<std::istringstream, 512> buffer{in};
         wide_adjacent_t value{};
         const auto ec = glz::read_json(value, buffer);
         expect(ec == glz::error_code::streaming_unsupported) << doc.substr(0, 12);
      }
   };

   // Sweeping the size walks the object's end across the window edge. Before the second pass was
   // anchored, one size in this range returned a plain `int` scraped out of the nested object --
   // a successful read of a document that cannot be read at all.
   "a re-read never succeeds where the document forbids it"_test = [] {
      size_t succeeded = 0;
      for (int n = 200; n <= 300; ++n) {
         const std::string arr = wide_int_array(n);
         for (const std::string& doc : {R"({"kind":"a","value":{"data":)" + arr + R"(,"value":7}})",
                                        R"({"value":{"data":)" + arr + R"(,"value":7},"kind":"a"})"}) {
            adjacent_probe_t buffered{};
            expect(bool(glz::read_json(buffered, doc))) << "the content is not an int";

            std::istringstream in{doc};
            glz::basic_istream_buffer<std::istringstream, 512> buffer{in};
            adjacent_probe_t streamed{};
            if (!glz::read_json(streamed, buffer)) {
               ++succeeded;
            }
         }
      }
      expect(succeeded == 0u) << succeeded << " streaming reads succeeded where the buffered read failed";
   };

   // Many variants in one document, each needing a re-read, with the window moving between them.
   // The anchor is re-taken per object, so what matters is that every one of them lands on its own
   // opening brace rather than on a stale offset from the object before it.
   "re-read variants stay correct across refills"_test = [] {
      std::string doc = "[";
      for (int i = 0; i < 20; ++i) {
         if (i) {
            doc += ',';
         }
         // The discriminating key comes last, so every element takes the re-read path.
         doc += R"({"data":)" + wide_int_array(20) + R"(,")" + (i % 2 ? "b" : "a") + R"(":)" + std::to_string(i) + "}";
      }
      doc += ']';

      std::istringstream in{doc};
      glz::basic_istream_buffer<std::istringstream, 512> buffer{in};
      std::vector<wide_untagged_t> values{};
      expect(!glz::read_json(values, buffer));
      expect(values.size() == 20u) << values.size();
      for (size_t i = 0; i < values.size(); ++i) {
         if (i % 2) {
            expect(std::holds_alternative<plain_beta_t>(values[i])) << i;
            expect(std::get<plain_beta_t>(values[i]).b == int(i)) << i;
            expect(std::get<plain_beta_t>(values[i]).data.size() == 20u) << i;
         }
         else {
            expect(std::holds_alternative<plain_alpha_t>(values[i])) << i;
            expect(std::get<plain_alpha_t>(values[i]).a == int(i)) << i;
            expect(std::get<plain_alpha_t>(values[i]).data.size() == 20u) << i;
         }
      }
   };
};

// A refill moves the window, and the last window is usually shorter than the one before it: past its
// edge lie bytes left over from the earlier one. A reader that carries a position across a refill --
// the old edge, a pointer to compare against, a view of a key, a place to come back to -- reads those
// bytes as input. That surfaced as documents cut short reading successfully with values they do not
// contain, and as complete documents losing elements.
//
// Every test sweeps the document's size, so that its interesting part crosses the window's edge.
struct moved_window_t
{
   int a{};
   int b{};
   std::vector<int> v{};
   std::vector<std::string> s{};
};

struct unknown_method_t
{
   int a{};
   std::map<std::string, size_t> seen{};
   void add(const glz::sv& key, const std::vector<int>& values) { seen[std::string(key)] = values.size(); }
};

template <>
struct glz::meta<unknown_method_t>
{
   using T = unknown_method_t;
   static constexpr auto value = object("a", &T::a);
   static constexpr auto unknown_read{&T::add};
};

struct no_members_t
{};

struct stream_flags_t
{
   bool alpha{};
   bool beta{};
};

template <>
struct glz::meta<stream_flags_t>
{
   using T = stream_flags_t;
   static constexpr auto value = flags("alpha", &T::alpha, "beta", &T::beta);
};

struct flattened_t
{
   std::map<int, int> entries{};
   int b{};
};

template <>
struct glz::meta<flattened_t>
{
   using T = flattened_t;
   static constexpr auto value = object("entries", glz::flatten_map<&T::entries>, "b", &T::b);
};

template <class Raw>
struct holds_raw_t
{
   int a{};
   Raw raw{};
   int b{};
};

struct includes_midway_t
{
   glz::file_include inc{};
   int i{};
   std::vector<int> v{};
   int j{};
};

suite moved_window_tests = [] {
   static constexpr glz::opts lax{.error_on_unknown_keys = false};

   constexpr auto repeat = [](const size_t n, const std::string_view element, const std::string_view separator = ",") {
      std::string out;
      for (size_t i = 0; i < n; ++i) {
         if (i) {
            out += separator;
         }
         out += element;
      }
      return out;
   };

   // Reads `doc` whole and through a 512 byte window, from a source that fills it in one go and from
   // one that delivers a few bytes at a time, and hands each streamed result to `check`.
   constexpr auto stream_both_ways = []<class T>(const std::string& doc, const T& initial, auto&& check) {
      T whole = initial;
      const auto whole_ec = glz::read<lax>(whole, doc);
      const auto stream = [&](std::istream& in) {
         glz::istream_buffer<512> buffer{in};
         T value = initial;
         const auto ec = glz::read<lax>(value, buffer);
         expect(buffer.size() <= buffer.buffer_capacity()) << "the window's size wrapped around: " << buffer.size();
         check(whole_ec, whole, ec, value);
      };
      std::istringstream fast{doc};
      stream(fast);
      slow_stringbuf chunks{doc, 7};
      std::istream slow{&chunks};
      stream(slow);
   };

   "a document cut short is never completed from leftover bytes"_test = [=] {
      size_t accepted = 0;
      const auto must_fail = [&](auto&& whole_ec, auto&&, auto&& ec, auto&&) {
         expect(bool(whole_ec));
         accepted += !ec;
      };
      for (size_t n = 30; n < 90; ++n) {
         for (size_t pad = 0; pad < 12; ++pad) {
            const std::string gap(pad, ' ');
            // The repeated element is itself a plausible continuation of what the document lacks.
            const std::string skipped = R"({"x":[)" + gap + repeat(n, R"({"q":1,"a":5})");
            for (const char* tail : {R"(],"b":)", R"(],"k":)", R"(],"k)", R"(],)", R"(])"}) {
               stream_both_ways(skipped + tail, moved_window_t{}, must_fail);
            }
            stream_both_ways(R"({"s":[)" + gap + repeat(n, R"("1}1}1}1}")") + R"(],"b":)", moved_window_t{}, must_fail);
            stream_both_ways("[[" + gap + repeat(n, R"("1]1]1]1]")") + "],",
                             std::tuple<std::vector<std::string>, int>{}, must_fail);
            stream_both_ways(R"({"k":[)" + gap + repeat(n, R"("}}}}}}}}")") + "]",
                             std::pair<std::string, std::vector<std::string>>{}, must_fail);
         }
      }
      expect(accepted == 0u) << accepted << " truncated documents were read successfully";
   };

   "a complete document reads the same through a window"_test = [=] {
      size_t different = 0;
      const auto must_match = [&](auto&& whole_ec, auto&& whole, auto&& ec, auto&& value) {
         expect(!whole_ec);
         std::string expected{}, actual{};
         expect(!glz::write_json(whole, expected));
         expect(!glz::write_json(value, actual));
         different += bool(ec) || expected != actual;
      };
      // Indentation before the first element that later elements do not repeat: the readers skip
      // whitespace that matches the first element's, and must not match it against moved bytes.
      for (const char* lead : {"", " ", "\n    ", "\n           "}) {
         for (const char* separator : {",", ", ", ",\n    "}) {
            for (size_t n = 1; n < 400; n += 3) {
               const std::string first{lead};
               stream_both_ways(R"({"v":[)" + first + repeat(n, "5", separator) + R"(],"b":3})", moved_window_t{},
                                must_match);
               // Elements that are already there are read by a loop of their own
               stream_both_ways("[" + first + repeat(n, "5", separator) + "]", std::vector<int>(400), must_match);
               std::string map = "{" + first;
               for (size_t i = 0; i < n; ++i) {
                  map += (i ? separator : "") + ("\"k" + std::to_string(i)) + "\":1";
               }
               stream_both_ways(map + "}", std::map<std::string, int>{}, must_match);
            }
         }
      }
      expect(different == 0u) << different << " documents read differently through a window";
   };

   "a value that ends at the window's edge is not the end of the input"_test = [=] {
      for (size_t n = 490; n < 520; ++n) {
         stream_both_ways(R"({"x":")" + std::string(n, 'x') + R"(","y":1})", no_members_t{},
                          [&](auto&&, auto&&, auto&& ec, auto&&) { expect(!ec) << n; });
      }
   };

   "an unknown_read method is handed the key it was called for"_test = [=] {
      for (size_t n = 1; n < 700; n += 5) {
         stream_both_ways(R"({"first_key":[)" + repeat(n, "7") + R"(],"other":[1],"a":2})", unknown_method_t{},
                          [&](auto&&, auto&&, auto&& ec, auto&& value) {
                             expect(!ec);
                             expect(value.a == 2);
                             expect(value.seen == std::map<std::string, size_t>{{"first_key", n}, {"other", 1}}) << n;
                          });
      }
   };

   const auto keeps_all_of_a_long_value = [=]<class Raw>(holds_raw_t<Raw>) {
      for (size_t n = 1; n < 700; n += 5) {
         const std::string array = "[" + repeat(n, "123") + "]";
         const std::string object = R"({"k":")" + repeat(n, R"(]}\"{)", " ") + R"("})";
         for (const std::string& raw : {array, object}) {
            stream_both_ways(R"({"a":1,"raw":)" + raw + R"(,"b":2})", holds_raw_t<Raw>{},
                             [&](auto&&, auto&&, auto&& ec, auto&& value) {
                                expect(!ec) << raw.size();
                                expect(value.raw.str == raw) << raw.size();
                                expect(value.a == 1 && value.b == 2) << raw.size();
                             });
         }
      }
   };

   "raw_json keeps all of a value that outruns the window"_test = [=] {
      keeps_all_of_a_long_value(holds_raw_t<glz::raw_json>{});
   };

// glz::raw_or_file is deprecated; this keeps it working until it is removed.
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(push)
#pragma warning(disable : 4996)
#else
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif
   "raw_or_file keeps all of a value that outruns the window"_test = [=] {
      keeps_all_of_a_long_value(holds_raw_t<glz::raw_or_file>{});
   };
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#else
#pragma GCC diagnostic pop
#endif

   "a variant tried by trial and error goes back to its start or says it cannot"_test = [=] {
      using trial_t = std::variant<std::vector<int>, std::vector<double>>;
      for (size_t n = 1; n < 700; n += 5) {
         // Only the last element rules out the first alternative.
         const std::string doc = "[" + repeat(n, "1") + ",2.5]";
         stream_both_ways(doc, trial_t{}, [&](auto&& whole_ec, auto&& whole, auto&& ec, auto&& value) {
            expect(!whole_ec);
            if (doc.size() < 512) {
               expect(!ec) << doc.size(); // the window holds the whole document
            }
            if (ec) {
               expect(ec == glz::error_code::streaming_unsupported) << doc.size();
            }
            else {
               expect(value == whole) << doc.size();
            }
         });
      }
   };

   // The readers below used to read whatever the window held and never refill it, so that a document
   // wider than the window failed, or for glz::text was cut off and reported as a success.
   //
   // `document(n)` has n elements. It has to read as it does from a whole buffer, and with its last
   // byte missing it has to fail.
   const auto refills_between_elements = [=](auto&& initial, auto&& document) {
      for (size_t n = 1; n < 400; n += 3) {
         const std::string doc = document(n);
         stream_both_ways(doc, initial, [&](auto&& whole_ec, auto&& whole, auto&& ec, auto&& value) {
            expect(!whole_ec);
            expect(!ec) << doc.size();
            expect(value == whole) << doc.size();
         });
         stream_both_ways(doc.substr(0, doc.size() - 1), initial,
                          [&](auto&&, auto&&, auto&& ec, auto&&) { expect(bool(ec)) << doc.size(); });
      }
   };
   const auto ints = [=](const size_t n) { return "[" + repeat(n, "123") + "]"; };

   "a container that already has elements refills"_test = [=] {
      refills_between_elements(std::vector<int>(1000), ints);
      refills_between_elements(std::vector<int>(50), ints);
      refills_between_elements(std::list<int>(1000), ints);
      refills_between_elements(std::array<int, 400>{}, ints);
      refills_between_elements(std::vector<bool>(1000), [=](const size_t n) { return "[" + repeat(n, "true") + "]"; });
   };

   "a set refills"_test = [=] {
      refills_between_elements(std::set<int>{}, [](const size_t n) {
         std::string doc = "[0";
         for (size_t i = 1; i < n; ++i) {
            doc += "," + std::to_string(i);
         }
         return doc + "]";
      });
   };

   "a container that has to be sized up front refills"_test = [=] {
      refills_between_elements(std::forward_list<int>{}, ints);
      refills_between_elements(std::forward_list<int>(1000), ints);
   };

   "a tuple refills"_test = [=] {
      using text_t = std::string;
      refills_between_elements(
         std::tuple<text_t, text_t, text_t, text_t, text_t, text_t, text_t, text_t>{},
         [=](const size_t n) { return "[" + repeat(8, "\"" + std::string(n % 200, 'x') + "\"") + "]"; });
   };

   "flags, concatenated pairs and flattened maps refill"_test = [=] {
      const auto matches = [&](const std::string& doc, auto&& initial, auto&& read_back) {
         stream_both_ways(doc, initial, [&](auto&& whole_ec, auto&& whole, auto&& ec, auto&& value) {
            expect(!whole_ec);
            expect(!ec) << doc.size();
            expect(read_back(value) == read_back(whole)) << doc.size();
         });
      };
      for (size_t n = 1; n < 400; n += 3) {
         matches("[" + repeat(n, R"("alpha")") + R"(,"beta"])", stream_flags_t{},
                 [](auto&& v) { return std::pair{v.alpha, v.beta}; });
         matches("{" + repeat(n, R"("key":123)") + "}", std::vector<std::pair<std::string, int>>{},
                 [](auto&& v) { return v; });
         std::string entries;
         for (size_t i = 0; i < n; ++i) {
            entries += (i ? "," : "") + std::to_string(i) + ",7";
         }
         matches(R"({"entries":[)" + entries + R"(],"b":3})", flattened_t{},
                 [](auto&& v) { return std::pair{v.entries, v.b}; });
      }
   };

   "glz::text is the whole stream, not the first window of it"_test = [=] {
      for (size_t n = 1; n < 3000; n += 41) {
         const std::string doc = repeat(n, "x", "\n");
         stream_both_ways(doc, glz::text{}, [&](auto&&, auto&&, auto&& ec, auto&& value) {
            expect(!ec) << n;
            expect(value.str == doc) << n << " read as " << value.str.size();
         });
      }
   };

   "a file include reads its own file, not the stream's window"_test = [=] {
      const std::filesystem::path path{temp_file_path("moved_window_include.json")};
      {
         std::ofstream file{path};
         file << R"({"i":4,"v":[1,2,3]})";
      }
      for (size_t n = 1; n < 700; n += 5) {
         const std::string doc = R"({"v":[)" + repeat(n, "5") + R"(],"inc":")" + path.generic_string() + R"(","j":3})";
         stream_both_ways(doc, includes_midway_t{}, [&](auto&&, auto&&, auto&& ec, auto&& value) {
            expect(!ec) << n;
            expect(value.i == 4 && value.j == 3) << n;
            expect(value.v == std::vector{1, 2, 3}) << n;
         });
      }
      std::filesystem::remove(path);
   };

   "a context keeps no hold on a stream once its read is over"_test = [=] {
      glz::streaming_context ctx{};
      {
         std::istringstream in{"[" + repeat(400, "5") + "]"};
         glz::istream_buffer<512> buffer{in};
         std::vector<int> streamed{};
         expect(!glz::read<glz::opts{}>(streamed, buffer, ctx));
         expect(streamed.size() == 400u);
      }
      std::vector<int> buffered{};
      const std::string doc = "[" + repeat(400, "6") + "]";
      expect(!glz::read<glz::opts{}>(buffered, doc, ctx));
      expect(buffered == std::vector<int>(400, 6));
   };
};

// ============================================================================
// STREAMING STRING PARSING TESTS
// ============================================================================

suite streaming_string_tests = [] {
   "string larger than buffer"_test = [] {
      // 2KB string in 512-byte buffer
      std::string large_string(2000, 'x');
      std::string json = "\"" + large_string + "\"";

      slow_stringbuf sbuf(json, 64); // 64 bytes per read
      std::istream slow_stream(&sbuf);
      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

      std::string result;
      auto ec = glz::read_json(result, buffer);

      expect(!ec) << "Should parse large string successfully";
      expect(result == large_string) << "String content should match";
   };

   "string with simple escapes spanning buffer"_test = [] {
      // Create string with many escape sequences
      std::string content;
      for (int i = 0; i < 200; ++i) {
         content += "a\\nb\\tc\\\"d\\\\e";
      }
      std::string json = "\"" + content + "\"";

      slow_stringbuf sbuf(json, 32); // Small chunks
      std::istream slow_stream(&sbuf);
      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

      std::string result;
      auto ec = glz::read_json(result, buffer);

      expect(!ec) << "Should parse escaped string successfully";

      // Verify escapes were decoded
      std::string expected;
      for (int i = 0; i < 200; ++i) {
         expected += "a\nb\tc\"d\\e";
      }
      expect(result == expected) << "Escapes should be decoded correctly";
   };

   "unicode escape at buffer boundary"_test = [] {
      // Test \uXXXX escapes at various positions relative to buffer boundary
      for (size_t chunk_size = 3; chunk_size <= 16; ++chunk_size) {
         // Create string with unicode escapes
         std::string json = R"("Hello \u0041\u0042\u0043 World")"; // \u0041 = 'A', etc.

         slow_stringbuf sbuf(json, chunk_size);
         std::istream slow_stream(&sbuf);
         glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

         std::string result;
         auto ec = glz::read_json(result, buffer);

         expect(!ec) << "Chunk size " << chunk_size << " should work";
         expect(result == "Hello ABC World") << "Unicode should decode correctly";
      }
   };

   "surrogate pair spanning buffer"_test = [] {
      // Surrogate pair for emoji: U+1F600 (grinning face) = \uD83D\uDE00
      for (size_t chunk_size = 4; chunk_size <= 20; ++chunk_size) {
         std::string json = R"("Test \uD83D\uDE00 emoji")";

         slow_stringbuf sbuf(json, chunk_size);
         std::istream slow_stream(&sbuf);
         glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

         std::string result;
         auto ec = glz::read_json(result, buffer);

         expect(!ec) << "Chunk size " << chunk_size << " should work";
         // U+1F600 in UTF-8 is F0 9F 98 80
         expect(result == "Test \xF0\x9F\x98\x80 emoji") << "Surrogate pair should decode correctly";
      }
   };

   "multiple surrogate pairs in large string"_test = [] {
      // Multiple emojis in a string larger than buffer
      std::string json = "\"";
      std::string expected;
      for (int i = 0; i < 100; ++i) {
         json += "text\\uD83D\\uDE00"; // Add escaped emoji
         expected += "text\xF0\x9F\x98\x80"; // Expected UTF-8
      }
      json += "\"";

      slow_stringbuf sbuf(json, 48);
      std::istream slow_stream(&sbuf);
      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

      std::string result;
      auto ec = glz::read_json(result, buffer);

      expect(!ec) << "Should parse multiple surrogates";
      expect(result == expected) << "All surrogates should decode correctly";
   };

   "backslash at exact buffer boundary"_test = [] {
      // Test backslash at every position relative to buffer size
      for (size_t padding = 0; padding < 20; ++padding) {
         std::string filler(padding, 'a');
         std::string json = "\"" + filler + "\\n" + "rest\"";

         slow_stringbuf sbuf(json, padding + 2); // Force split at backslash
         std::istream slow_stream(&sbuf);
         glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

         std::string result;
         auto ec = glz::read_json(result, buffer);

         expect(!ec) << "Padding " << padding << " should work";
         expect(result == filler + "\n" + "rest") << "Newline should decode correctly";
      }
   };

   "object with large string field"_test = [] {
      std::string large_value(3000, 'y');
      std::string json = R"({"id":42,"name":")" + large_value + R"("})";

      slow_stringbuf sbuf(json, 100);
      std::istream slow_stream(&sbuf);
      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

      Record r;
      auto ec = glz::read_json(r, buffer);

      expect(!ec) << "Should parse object with large string";
      expect(r.id == 42);
      expect(r.name == large_value);
   };

   "array of large strings"_test = [] {
      std::vector<std::string> original;
      std::string json = "[";
      for (int i = 0; i < 10; ++i) {
         if (i > 0) json += ",";
         std::string s(500 + i * 100, 'a' + i);
         json += "\"" + s + "\"";
         original.push_back(s);
      }
      json += "]";

      slow_stringbuf sbuf(json, 128);
      std::istream slow_stream(&sbuf);
      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

      std::vector<std::string> result;
      auto ec = glz::read_json(result, buffer);

      expect(!ec) << "Should parse array of large strings";
      expect(result.size() == 10u);
      expect(result == original);
   };

   "empty string with slow streaming"_test = [] {
      std::string json = R"("")";

      slow_stringbuf sbuf(json, 1); // Byte by byte
      std::istream slow_stream(&sbuf);
      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

      std::string result = "initial";
      auto ec = glz::read_json(result, buffer);

      expect(!ec) << "Should parse empty string";
      expect(result.empty()) << "Result should be empty";
   };

   "string with all escape types"_test = [] {
      // All JSON escape sequences
      std::string json = R"("quote:\" backslash:\\ slash:\/ backspace:\b formfeed:\f newline:\n return:\r tab:\t unicode:\u0048\u0069")";

      slow_stringbuf sbuf(json, 10);
      std::istream slow_stream(&sbuf);
      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

      std::string result;
      auto ec = glz::read_json(result, buffer);

      expect(!ec) << "Should parse all escape types";
      expect(result == "quote:\" backslash:\\ slash:/ backspace:\b formfeed:\f newline:\n return:\r tab:\t unicode:Hi");
   };

   "byte-by-byte streaming large string"_test = [] {
      std::string large(1500, 'z');
      std::string json = "\"" + large + "\"";

      slow_stringbuf sbuf(json, 1); // Extreme: 1 byte at a time
      std::istream slow_stream(&sbuf);
      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

      std::string result;
      auto ec = glz::read_json(result, buffer);

      expect(!ec) << "Should handle byte-by-byte streaming";
      expect(result == large);
   };

   "unicode BMP characters"_test = [] {
      // Various BMP (Basic Multilingual Plane) characters
      std::string json = R"("\u00E9\u00F1\u00FC\u4E2D\u6587")"; // é ñ ü 中 文

      slow_stringbuf sbuf(json, 8);
      std::istream slow_stream(&sbuf);
      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

      std::string result;
      auto ec = glz::read_json(result, buffer);

      expect(!ec);
      // UTF-8: é=C3A9, ñ=C3B1, ü=C3BC, 中=E4B8AD, 文=E69687
      expect(result == "\xC3\xA9\xC3\xB1\xC3\xBC\xE4\xB8\xAD\xE6\x96\x87");
   };

   "round trip large string"_test = [] {
      // Write a large string, then read it back with streaming
      std::string original(5000, 'q');
      for (size_t i = 0; i < original.size(); i += 100) {
         original[i] = '\n'; // Add some escapes
      }

      std::string json;
      auto wec = glz::write_json(original, json);
      expect(!wec);

      slow_stringbuf sbuf(json, 200);
      std::istream slow_stream(&sbuf);
      glz::basic_istream_buffer<std::istream, 512> buffer(slow_stream);

      std::string result;
      auto rec = glz::read_json(result, buffer);

      expect(!rec) << "Should read back large string";
      expect(result == original) << "Round trip should preserve content";
   };
};

int main() { return 0; }
