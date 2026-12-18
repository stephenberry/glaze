// Glaze Library
// For the license information refer to glaze.ixx
// glz:header path="glaze/thread/threadpool.hpp"
// glz:header std=<atomic>
// glz:header std=<condition_variable>
// glz:header std=<cstddef>
// glz:header std=<cstdint>
// glz:header std=<deque>
// glz:header std=<functional>
// glz:header std=<future>
// glz:header std=<mutex>
// glz:header std=<thread>
// glz:header std=<type_traits>
// glz:header std=<utility>
// glz:header std=<vector>
export module glaze.thread.threadpool;

import std;

namespace glz
{
   // A thread pool
   export struct pool final
   {
      pool() : pool(concurrency()) {}

      pool(const std::size_t n) { n_threads(n); }

      void n_threads(const std::size_t n)
      {
         const std::size_t n_workers = (n == 0) ? std::size_t{1} : n;
         finish_work(); // finish any active work
         std::lock_guard lock(mtx);
         closed = false;

         threads.clear();
         threads.reserve(n_workers);
         for (std::size_t i = 0; i < n_workers; ++i) {
            threads.emplace_back([this, thread_number = i] {
               while (true) {
                  std::unique_lock lock(mtx);
                  work_cv.wait(lock, [this] { return closed || !queue.empty(); }); // Wait for work
                  if (queue.empty()) {
                     if (closed) {
                        return;
                     }
                  }
                  else {
                     // Grab work
                     ++working;
                     auto work = queue.front();
                     queue.pop_front();
                     lock.unlock();

                     (*work)(thread_number);

                     // Notify that work is finished. Every thread blocked in wait() must wake,
                     // including the destructor, so notify all of them.
                     lock.lock();
                     --working;
                     if (queue.empty() && (working == 0)) {
                        done_cv.notify_all();
                     }
                  }
               }
            });
         }
      }

      static std::size_t concurrency()
      {
         const std::size_t n = std::thread::hardware_concurrency();
         return (n == 0) ? std::size_t{1} : n;
      }

      using callable_t = std::function<void(const std::size_t)>;

      template <class F>
         requires(not std::invocable<F, std::size_t>)
      auto emplace_back(F&& func)
      {
         using result_t = std::invoke_result_t<F>;

         std::lock_guard lock(mtx);

         auto promise = std::make_shared<std::promise<result_t>>();

         queue.emplace_back() =
            std::make_shared<callable_t>([promise, f = std::forward<F>(func)](const std::size_t /*thread_number*/) {
#if __cpp_exceptions
               try {
                  if constexpr (std::is_void_v<result_t>) {
                     f();
                     promise->set_value();
                  }
                  else {
                     promise->set_value(f());
                  }
               }
               catch (...) {
                  promise->set_exception(std::current_exception());
               }
#else
               if constexpr (std::is_void_v<result_t>) {
                  f();
                  promise->set_value();
               }
               else {
                  promise->set_value(f());
               }
#endif
            });

         work_cv.notify_one();

         return promise->get_future();
      }

      // Takes a function whose input is the thread number (std::size_t)
      template <class F>
         requires std::invocable<F, std::size_t>
      auto emplace_back(F&& func)
      {
         using result_t = std::invoke_result_t<F, std::size_t>;

         std::lock_guard lock(mtx);

         auto promise = std::make_shared<std::promise<result_t>>();

         queue.emplace_back() =
            std::make_shared<callable_t>([promise, f = std::forward<F>(func)](const std::size_t thread_number) {
#if __cpp_exceptions
               try {
                  if constexpr (std::is_void_v<result_t>) {
                     f(thread_number);
                     promise->set_value();
                  }
                  else {
                     promise->set_value(f(thread_number));
                  }
               }
               catch (...) {
                  promise->set_exception(std::current_exception());
               }
#else
               if constexpr (std::is_void_v<result_t>) {
                  f(thread_number);
                  promise->set_value();
               }
               else {
                  promise->set_value(f(thread_number));
               }
#endif
            });

         work_cv.notify_one();

         return promise->get_future();
      }

      bool computing() const noexcept { return (working != 0); }

      std::uint32_t number_working() const noexcept { return working; }

      void wait()
      {
         std::unique_lock lock(mtx);
         done_cv.wait(lock, [this] { return queue.empty() && (working == 0); });
      }

      std::size_t size() const { return threads.size(); }

      ~pool() { finish_work(); }

     private:
      std::vector<std::thread> threads{};
      std::deque<std::shared_ptr<callable_t>> queue{};
      std::atomic<std::uint32_t> working = 0;
      std::atomic<bool> closed = false;
      std::mutex mtx{};
      std::condition_variable work_cv{};
      std::condition_variable done_cv{};

      void finish_work()
      {
         // Close the queue and finish all the remaining work
         {
            std::lock_guard lock(mtx);
            closed = true;
            work_cv.notify_all();
         }

         wait(); // wait for work to finish

         for (auto& t : threads) {
            if (t.joinable()) t.join();
         }
      }
   };
}
