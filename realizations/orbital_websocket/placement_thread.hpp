#pragma once

#include <asio.hpp>
#include <future>
#include <thread>
#include <type_traits>
#include <utility>

namespace snake {
namespace orbital {
namespace websocket {

/**
 * Placement thread - the one thread a placement of the WebSocket realization does everything on, so that its
 * composition, timer and link end need no locks
 *
 * Platform code without meaning. It runs the handlers of an io_context one at a time, from start until stop. Handlers
 * added before start run once it started; those still waiting at stop do not run.
 */
class PlacementThread {
 public:
  PlacementThread() = default;
  ~PlacementThread() { stop(); }

  PlacementThread(const PlacementThread&) = delete;
  PlacementThread& operator=(const PlacementThread&) = delete;

  asio::io_context& ioContext() { return io_context_; }

  /**
   * @brief Start running handlers; called once
   */
  void start() {
    thread_ = std::thread{[this] { io_context_.run(); }};
  }

  /**
   * @brief Run a function on the thread and wait for its result; called from another thread, between start and stop
   */
  template <typename TFn>
  std::invoke_result_t<TFn> call(TFn&& fn) {
    using Task = std::packaged_task<std::invoke_result_t<TFn>()>;
    return asio::post(io_context_, Task{std::forward<TFn>(fn)}).get();
  }

  /**
   * @brief Finish the handler that is running and run no more; called from another thread
   *
   * Afterwards what the handlers wrote may be read from the calling thread.
   */
  void stop() {
    io_context_.stop();
    if (thread_.joinable()) {
      thread_.join();
    }
  }

 private:
  asio::io_context io_context_;
  const asio::executor_work_guard<asio::io_context::executor_type> work_guard_{asio::make_work_guard(io_context_)};
  std::thread thread_;
};

}  // namespace websocket
}  // namespace orbital
}  // namespace snake
