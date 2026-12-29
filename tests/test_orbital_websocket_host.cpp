// Tests for the WebSocket host over real sockets, with bare WebSocket clients in place of the phones. They wait for
// what is to arrive, up to a deadline no working host comes near, and check nothing that depends on how fast it was.

#include <gtest/gtest.h>
#include <ixwebsocket/IXHttpClient.h>
#include <ixwebsocket/IXWebSocket.h>

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <random>
#include <string>
#include <type_traits>
#include <vector>

#include "orbital_recording_ends.hpp"
#include "orbital_websocket/real_time_wait.hpp"
#include "orbital_websocket/websocket_host.hpp"

namespace snake {
namespace orbital {
namespace websocket {

using game_boundary::Start;

namespace {

constexpr RoundId ROUND{1};

// A WebSocket client that keeps what it is told
class BareClient {
 public:
  // query: what follows the path in the address; text_on_open: sent as soon as the connection opens, unless empty
  BareClient(std::uint16_t port,
             const std::string& query,
             const std::string& path = "/link",
             const std::string& text_on_open = "") {
    socket_.setUrl("ws://127.0.0.1:" + std::to_string(port) + path + query);
    socket_.disableAutomaticReconnection();
    socket_.setOnMessageCallback([this, text_on_open](const ix::WebSocketMessagePtr& message) {
      const std::lock_guard<std::mutex> lock{mutex_};
      if (message->type == ix::WebSocketMessageType::Message) {
        texts_.push_back(message->str);
      } else if (message->type == ix::WebSocketMessageType::Open && !text_on_open.empty()) {
        socket_.sendText(text_on_open);
      } else if (message->type == ix::WebSocketMessageType::Close) {
        close_code_ = message->closeInfo.code;
      } else if (message->type == ix::WebSocketMessageType::Error) {
        refusal_status_ = message->errorInfo.http_status;
      }
      changed_.notify_all();
    });
    socket_.start();
  }

  ~BareClient() { socket_.stop(); }

  BareClient(const BareClient&) = delete;
  BareClient& operator=(const BareClient&) = delete;

  bool isOpen() const { return socket_.getReadyState() == ix::ReadyState::Open; }

  void send(const std::string& text) { socket_.sendText(text); }

  void close(std::uint16_t code = 1000) { socket_.close(code); }

  // The first text the host sent; empty if none came by the deadline
  std::optional<std::string> firstText() { return textAt(0); }

  // The text the host sent after as many others as the index tells; empty if it did not come by the deadline
  std::optional<std::string> textAt(std::size_t index) {
    return waitFor(
        [this, index] { return index < texts_.size() ? std::optional<std::string>{texts_[index]} : std::nullopt; });
  }

  // The code the host closed the connection with; empty if it did not by the deadline
  std::optional<std::uint16_t> closeCode() {
    return waitFor([this] { return close_code_; });
  }

  // The HTTP status the host refused the connection with; empty if it did not by the deadline
  std::optional<int> refusalStatus() {
    return waitFor([this] { return refusal_status_; });
  }

 private:
  // What the query answers as soon as it does, or at the deadline
  template <typename TQueryFn>
  std::invoke_result_t<TQueryFn> waitFor(const TQueryFn& query_fn) {
    std::unique_lock<std::mutex> lock{mutex_};
    changed_.wait_for(lock, DEADLINE, [&query_fn] { return query_fn().has_value(); });
    return query_fn();
  }

  std::mutex mutex_;
  std::condition_variable changed_;
  std::vector<std::string> texts_;
  std::optional<std::uint16_t> close_code_;
  std::optional<int> refusal_status_;
  ix::WebSocket socket_;  // Last, so its thread ends before what it writes to
};

/**
 * @brief A host for both players, which plays one step at most
 */
class WebSocketHostTest : public ::testing::Test {
 protected:
  WebSocketHostTest()
      : host_{shared_screen_,
              [](int /* min */, int max) { return max; },
              GameClock{std::chrono::steady_clock::now()},
              ListenEndpoint{},
              std::nullopt,
              StepId{1}} {}

  // Why a player's link failed; empty if it did not by the deadline
  std::optional<std::string> failureOf(const PlayerId& player) {
    std::optional<std::string> failure;
    comesTrue([this, &player, &failure] {
      const std::map<PlayerId, PhoneLog> logs = host_.phoneLogs();
      if (const auto log = logs.find(player); log != logs.end()) {
        failure = log->second.link.failure;
      }
      return failure.has_value();
    });
    return failure;
  }

  // Whether these seats are the free ones by the deadline
  bool becomeFree(const std::vector<PlayerId>& seats) {
    return comesTrue([this, &seats] { return host_.freeSeats() == seats; });
  }

  RecordingSharedScreen shared_screen_;
  WebSocketHost host_;
};

const std::string AS_PLAYER_A = "?player=Player%20A";
const std::string AS_PLAYER_B = "?player=Player%20B";

}  // namespace

/// @section WebSocketHost

/// @subsection a game

TEST_F(WebSocketHostTest, TellsEveryPhoneOfStart) {
  // Given: both players' phones are connected
  BareClient phone_a{host_.port(), AS_PLAYER_A};
  BareClient phone_b{host_.port(), AS_PLAYER_B};
  ASSERT_TRUE(comesTrue([&] { return host_.freeSeats().empty() && phone_a.isOpen(); }));

  // When: Player A's phone sends a start
  phone_a.send(encode(Start{PLAYER_A, ROUND}));
  const std::string told_a = phone_a.firstText().value_or("");
  const std::string told_b = phone_b.firstText().value_or("");

  // Then: both are told that the game started
  EXPECT_NE(told_a.find(R"("type":"gameStarted")"), std::string::npos);
  EXPECT_NE(told_b.find(R"("type":"gameStarted")"), std::string::npos);
}

TEST_F(WebSocketHostTest, IgnoresStartBeforeBothSeatsAreTaken) {
  // Given: Player A's phone sent a start while Player B's seat was free
  BareClient phone_a{host_.port(), AS_PLAYER_A};
  ASSERT_TRUE(comesTrue([&phone_a] { return phone_a.isOpen(); }));
  phone_a.send(encode(Start{PLAYER_A, ROUND}));
  ASSERT_TRUE(comesTrue([this] {
    const std::map<PlayerId, PhoneLog> logs = host_.phoneLogs();
    return logs.count(PLAYER_A) > 0 && !logs.at(PLAYER_A).link.received.empty();
  }));

  // When: Player B's phone joins
  BareClient phone_b{host_.port(), AS_PLAYER_B};
  ASSERT_TRUE(becomeFree({}));

  // Then: no game has started, and Player A's phone was told nothing
  EXPECT_EQ(host_.startedAt(), std::nullopt);
  EXPECT_TRUE(host_.phoneLogs().at(PLAYER_A).link.sent.empty());
}

TEST_F(WebSocketHostTest, RunsStepsOnceGameStarted) {
  // Given: both players' phones are connected
  BareClient phone_a{host_.port(), AS_PLAYER_A};
  BareClient phone_b{host_.port(), AS_PLAYER_B};
  ASSERT_TRUE(comesTrue([&] { return host_.freeSeats().empty() && phone_a.isOpen(); }));

  // When: Player A's phone sends a start and the timer fired for the last step
  phone_a.send(encode(Start{PLAYER_A, ROUND}));
  ASSERT_TRUE(comesTrue([this] { return !host_.stepLateness().empty(); }));
  host_.stop();

  // Then: the shared screen was shown step 1
  ASSERT_FALSE(shared_screen_.steps.empty());
  EXPECT_EQ(shared_screen_.steps.front().step, StepId{1});
}

/// @subsection connections

TEST_F(WebSocketHostTest, RefusesConnectionThatNamesNoPlayer) {
  // When: a phone connects without naming its player
  BareClient phone{host_.port(), ""};
  const std::optional<int> status = phone.refusalStatus();

  // Then: it is refused
  EXPECT_EQ(status, 400);
}

/// @subsection joining

TEST_F(WebSocketHostTest, GivesPhoneTheSeatItWants) {
  // When: a phone connects as Player B
  BareClient phone_b{host_.port(), AS_PLAYER_B};
  const bool only_a_free = becomeFree({PLAYER_A});

  // Then: only Player A's seat is still free
  EXPECT_TRUE(only_a_free);
}

TEST_F(WebSocketHostTest, RefusesPhoneOfUnknownPlayer) {
  // When: a phone connects as somebody who is not in the game
  BareClient phone{host_.port(), "?player=Player%20C"};
  const std::optional<std::uint16_t> close_code = phone.closeCode();

  // Then: its join is refused
  EXPECT_EQ(close_code, JOIN_REFUSED_CLOSE_CODE);
}

TEST_F(WebSocketHostTest, RefusesTakenSeat) {
  // Given: Player A's seat is taken
  BareClient phone_a{host_.port(), AS_PLAYER_A};
  ASSERT_TRUE(becomeFree({PLAYER_B}));

  // When: another phone connects as Player A
  BareClient second{host_.port(), AS_PLAYER_A};
  const std::optional<std::uint16_t> close_code = second.closeCode();

  // Then: its join is refused, and the seat stays with the first phone
  EXPECT_EQ(close_code, JOIN_REFUSED_CLOSE_CODE);
  EXPECT_TRUE(phone_a.isOpen());
  EXPECT_EQ(host_.freeSeats(), std::vector<PlayerId>{PLAYER_B});
}

TEST_F(WebSocketHostTest, RefusesJoinDuringGame) {
  // Given: a game runs, and Player B's phone left it
  BareClient phone_a{host_.port(), AS_PLAYER_A};
  BareClient phone_b{host_.port(), AS_PLAYER_B};
  ASSERT_TRUE(comesTrue([&] { return host_.freeSeats().empty() && phone_a.isOpen(); }));
  phone_a.send(encode(Start{PLAYER_A, ROUND}));
  ASSERT_TRUE(phone_b.firstText().has_value());
  phone_b.close();

  // When: a phone connects as Player B
  BareClient second{host_.port(), AS_PLAYER_B};
  const std::optional<std::uint16_t> close_code = second.closeCode();

  // Then: its join is refused
  EXPECT_EQ(close_code, JOIN_REFUSED_CLOSE_CODE);
}

TEST_F(WebSocketHostTest, HandsOnNothingOfRefusedPhone) {
  // Given: both seats are taken
  BareClient phone_a{host_.port(), AS_PLAYER_A};
  BareClient phone_b{host_.port(), AS_PLAYER_B};
  ASSERT_TRUE(becomeFree({}));

  // When: a third phone sends a start as soon as its connection opens
  BareClient third{host_.port(), AS_PLAYER_A, "/link", encode(Start{PLAYER_A, ROUND})};
  const std::optional<std::uint16_t> close_code = third.closeCode();

  // Then: no game has started by the time the connection is closed
  ASSERT_EQ(close_code, JOIN_REFUSED_CLOSE_CODE);
  EXPECT_EQ(host_.startedAt(), std::nullopt);
}

TEST_F(WebSocketHostTest, OpensSeatOfPhoneThatClosesBeforeGame) {
  // Given: Player A's seat is taken
  BareClient phone_a{host_.port(), AS_PLAYER_A};
  ASSERT_TRUE(becomeFree({PLAYER_B}));

  // When: the phone closes its connection
  phone_a.close();
  const bool both_free = becomeFree({PLAYER_A, PLAYER_B});

  // Then: both seats are free
  EXPECT_TRUE(both_free);
}

/// @brief The library reports this failure in another way than a close
TEST_F(WebSocketHostTest, OpensSeatOfPhoneWhoseTextIsTooLong) {
  // Given: Player A's seat is taken
  BareClient phone_a{host_.port(), AS_PLAYER_A};
  ASSERT_TRUE(comesTrue([&] { return host_.freeSeats() == std::vector<PlayerId>{PLAYER_B} && phone_a.isOpen(); }));

  // When: the phone sends a text one byte longer than the limit
  phone_a.send(std::string(MAX_TEXT_BYTES + 1, ' '));
  const bool both_free = becomeFree({PLAYER_A, PLAYER_B});

  // Then: both seats are free
  EXPECT_TRUE(both_free);
}

TEST_F(WebSocketHostTest, GivesNextPhoneOnSeatWorkingLinkAndClockProbes) {
  // Given: Player A's first phone failed its link and its clock connection before the game
  BareClient first{host_.port(), AS_PLAYER_A};
  ASSERT_TRUE(comesTrue([&] { return host_.freeSeats() == std::vector<PlayerId>{PLAYER_B} && first.isOpen(); }));
  BareClient first_clock{host_.port(), AS_PLAYER_A, "/clock"};
  ASSERT_TRUE(first_clock.firstText().has_value());
  first_clock.send("hello");
  ASSERT_TRUE(first_clock.closeCode().has_value());
  first.send("hello");
  ASSERT_TRUE(becomeFree({PLAYER_A, PLAYER_B}));

  // When: both players' phones join, Player A's with a clock connection, and a game starts
  BareClient phone_a{host_.port(), AS_PLAYER_A};
  BareClient phone_b{host_.port(), AS_PLAYER_B};
  ASSERT_TRUE(comesTrue([&] { return host_.freeSeats().empty() && phone_a.isOpen(); }));
  BareClient clock_a{host_.port(), AS_PLAYER_A, "/clock"};
  const std::string probe = clock_a.firstText().value_or("");
  phone_a.send(encode(Start{PLAYER_A, ROUND}));
  const std::string told_a = phone_a.firstText().value_or("");
  const PhoneLog log = host_.phoneLogs().at(PLAYER_A);

  // Then: Player A's new phone was probed and told of the start, and nothing of it failed
  EXPECT_NE(probe.find(R"("type":"clockProbe")"), std::string::npos);
  EXPECT_NE(told_a.find(R"("type":"gameStarted")"), std::string::npos);
  EXPECT_EQ(log.link.failure, std::nullopt);
  EXPECT_EQ(log.clock_probes.failure, std::nullopt);
}

/// @subsection failing links
///
/// Skipping a message would break the Link Delivery Guarantee, so the link fails as a whole.

TEST_F(WebSocketHostTest, ClosesLinkThatDeliversNoMessage) {
  // Given: Player A's phone is connected
  BareClient phone{host_.port(), AS_PLAYER_A};
  ASSERT_TRUE(comesTrue([&phone] { return phone.isOpen(); }));

  // When: it sends a text that is no message
  phone.send("hello");
  const std::optional<std::uint16_t> close_code = phone.closeCode();
  const std::optional<std::string> failure = failureOf(PLAYER_A);

  // Then: the connection is closed, and the host logged the codec's reason
  EXPECT_EQ(close_code, 1008);
  EXPECT_EQ(failure, "received no message: the text is no JSON object");
}

TEST_F(WebSocketHostTest, ClosesLinkWhoseMessageNamesAnotherPlayer) {
  // Given: Player A's phone is connected
  BareClient phone{host_.port(), AS_PLAYER_A};
  ASSERT_TRUE(comesTrue([&phone] { return phone.isOpen(); }));

  // When: it sends a start of Player B
  phone.send(encode(Start{PLAYER_B, ROUND}));
  const std::optional<std::uint16_t> close_code = phone.closeCode();
  const std::optional<std::string> failure = failureOf(PLAYER_A);

  // Then: the connection is closed, the host logged why, and no game started
  EXPECT_EQ(close_code, 1008);
  EXPECT_EQ(failure, "received a message that names Player B");
  EXPECT_EQ(host_.startedAt(), std::nullopt);
}

TEST_F(WebSocketHostTest, ClosesLinkWhoseTextIsTooLong) {
  // Given: Player A's phone is connected
  BareClient phone{host_.port(), AS_PLAYER_A};
  ASSERT_TRUE(comesTrue([&phone] { return phone.isOpen(); }));

  // When: it sends a text one byte longer than the limit
  phone.send(std::string(MAX_TEXT_BYTES + 1, ' '));
  const std::optional<std::string> failure = failureOf(PLAYER_A);

  // Then: the link failed without the text reaching the host
  EXPECT_EQ(failure, "Message length exceeds maximum payload.");
  EXPECT_TRUE(host_.phoneLogs().at(PLAYER_A).link.received.empty());
}

TEST_F(WebSocketHostTest, HandsOnNothingAfterLinkFailed) {
  // Given: Player A's phone is connected
  BareClient phone{host_.port(), AS_PLAYER_A};
  ASSERT_TRUE(comesTrue([&phone] { return phone.isOpen(); }));

  // When: it sends a text that is no message, followed by a start
  phone.send("hello");
  phone.send(encode(Start{PLAYER_A, ROUND}));
  const std::optional<std::uint16_t> close_code = phone.closeCode();

  // Then: no game has started by the time the connection is closed
  ASSERT_TRUE(close_code.has_value());
  EXPECT_EQ(host_.startedAt(), std::nullopt);
}

TEST_F(WebSocketHostTest, FailsLinkOfPhoneThatClosesDuringGame) {
  // Given: a game runs
  BareClient phone_a{host_.port(), AS_PLAYER_A};
  BareClient phone_b{host_.port(), AS_PLAYER_B};
  ASSERT_TRUE(comesTrue([&] { return host_.freeSeats().empty() && phone_a.isOpen(); }));
  phone_a.send(encode(Start{PLAYER_A, ROUND}));
  ASSERT_TRUE(phone_b.firstText().has_value());

  // When: Player B's page is closed
  phone_b.close(1001);
  const std::optional<std::string> failure_b = failureOf(PLAYER_B);

  // Then: Player B's link failed, Player A's works, and Player B's seat stays taken
  EXPECT_TRUE(failure_b.has_value());
  EXPECT_EQ(host_.phoneLogs().at(PLAYER_A).link.failure, std::nullopt);
  EXPECT_TRUE(host_.freeSeats().empty());
}

/// @subsection clock probes

namespace {

/**
 * @brief A host that Player A's phone has joined
 */
class WebSocketHostClockProbeTest : public WebSocketHostTest {
 protected:
  WebSocketHostClockProbeTest() : phone_a_{host_.port(), AS_PLAYER_A} {
    EXPECT_TRUE(comesTrue([this] { return phone_a_.isOpen() && becomeFree({PLAYER_B}); }));
  }

  BareClient phone_a_;
};

// The host game clock a probe tells
std::string probedAtOf(const std::string& probe) {
  const std::string field = R"("probedAtMs":)";
  const std::size_t start = probe.find(field) + field.size();
  return probe.substr(start, probe.find('}', start) - start);
}

}  // namespace

TEST_F(WebSocketHostClockProbeTest, ProbesPhoneClockWhenClockConnectionOpens) {
  // When: Player A's phone connects to have its clock probed
  BareClient clock_a{host_.port(), AS_PLAYER_A, "/clock"};
  const std::string probe = clock_a.firstText().value_or("");

  // Then: it is probed
  EXPECT_EQ(probe.find(R"({"type":"clockProbe","probedAtMs":)"), 0U);
}

TEST_F(WebSocketHostClockProbeTest, ProbesPhoneClockAgainAfterInterval) {
  // Given: Player A's phone was probed when it connected
  BareClient clock_a{host_.port(), AS_PLAYER_A, "/clock"};
  ASSERT_TRUE(clock_a.firstText().has_value());

  // When: the interval passes
  const std::optional<std::string> second_probe = clock_a.textAt(1);

  // Then: it is probed again
  EXPECT_TRUE(second_probe.has_value());
}

/// @brief A phone that answers at the time of the probe plus 50 s reads ahead by 50 s less half the round trip
TEST_F(WebSocketHostClockProbeTest, MeasuresOffsetFromAnswer) {
  // Given: Player A's phone was probed
  BareClient clock_a{host_.port(), AS_PLAYER_A, "/clock"};
  const std::string probed_at = probedAtOf(clock_a.firstText().value_or(""));
  ASSERT_FALSE(probed_at.empty());

  // When: it answers with readings 50 s ahead of the probe's time
  const std::string reading = std::to_string(std::stoll(probed_at) + 50000);
  clock_a.send(R"({"type":"clockProbeAnswer","probedAtMs":)" + probed_at + R"(,"receivedAtMs":)" + reading +
               R"(,"answeredAtMs":)" + reading + R"(,"readsHostClock":true})");
  ASSERT_TRUE(comesTrue([this] { return !host_.phoneLogs().at(PLAYER_A).clock_probes.measured_offsets.empty(); }));
  const MeasuredOffset measured = host_.phoneLogs().at(PLAYER_A).clock_probes.measured_offsets.front();

  // Then: the host measured the offset from that answer
  EXPECT_EQ(measured.probed_at, std::chrono::milliseconds{std::stoll(probed_at)});
  EXPECT_DOUBLE_EQ(measured.offset.count() + measured.round_trip.count() / 2, 50000.0);
  EXPECT_TRUE(measured.reads_host_clock);
}

/// @brief The probe is a diagnosis: a broken one must not end the game for the phone
TEST_F(WebSocketHostClockProbeTest, ClosesClockConnectionWhoseTextIsNoAnswerButNotLink) {
  // Given: Player A's phone is connected and was probed
  BareClient clock_a{host_.port(), AS_PLAYER_A, "/clock"};
  ASSERT_TRUE(clock_a.firstText().has_value());

  // When: it sends a text that is no answer
  clock_a.send("no answer");
  const std::optional<std::uint16_t> close_code = clock_a.closeCode();
  const ClockProbeLog clock_log = host_.phoneLogs().at(PLAYER_A).clock_probes;
  const LinkEndLog link_log = host_.phoneLogs().at(PLAYER_A).link;

  // Then: the clock connection is closed with the reason in the log, and the link works on
  EXPECT_EQ(close_code, 1008);
  EXPECT_EQ(clock_log.failure, "received no answer to a probe: the text is no JSON object");
  EXPECT_TRUE(phone_a_.isOpen());
  EXPECT_EQ(link_log.failure, std::nullopt);
}

/// @brief Otherwise the log could not tell a phone that no longer answers from one that answers
TEST_F(WebSocketHostClockProbeTest, EndsProbingWhenPhoneClosesClockConnection) {
  // Given: Player A's phone was probed
  BareClient clock_a{host_.port(), AS_PLAYER_A, "/clock"};
  ASSERT_TRUE(clock_a.firstText().has_value());

  // When: it closes its clock connection
  clock_a.close();
  ASSERT_TRUE(comesTrue([this] { return host_.phoneLogs().at(PLAYER_A).clock_probes.failure.has_value(); }));
  const ClockProbeLog clock_log = host_.phoneLogs().at(PLAYER_A).clock_probes;

  // Then: the log tells why the probing ended
  EXPECT_EQ(clock_log.failure->find("the clock connection was closed with code 1000"), 0U);
}

TEST_F(WebSocketHostClockProbeTest, ClosesSecondClockConnectionOfPhone) {
  // Given: Player A's phone has a clock connection
  BareClient clock_a{host_.port(), AS_PLAYER_A, "/clock"};
  ASSERT_TRUE(clock_a.firstText().has_value());

  // When: a second one connects as Player A
  BareClient second{host_.port(), AS_PLAYER_A, "/clock"};
  const std::optional<std::uint16_t> close_code = second.closeCode();

  // Then: it is closed, and the first one is still open
  EXPECT_EQ(close_code, 1008);
  EXPECT_TRUE(clock_a.isOpen());
}

TEST_F(WebSocketHostClockProbeTest, ClosesClockConnectionOfPlayerWithoutPhone) {
  // When: a clock connection opens as Player B, whose seat is free
  BareClient clock_b{host_.port(), AS_PLAYER_B, "/clock"};
  const std::optional<std::uint16_t> close_code = clock_b.closeCode();

  // Then: it is closed
  EXPECT_EQ(close_code, 1008);
}

namespace {

// Write a file with the text, and the directories it is in
void writeFile(const std::filesystem::path& path, const std::string& text) {
  std::filesystem::create_directories(path.parent_path());
  std::ofstream{path} << text;
}

// The host's answer to an HTTP GET of the path
ix::HttpResponsePtr httpGet(std::uint16_t port, const std::string& path) {
  ix::HttpClient client;
  return client.get("http://127.0.0.1:" + std::to_string(port) + path, client.createRequest());
}

/**
 * @brief A host for both players that serves a page, with a file beside the page's directory
 */
class WebSocketHostPageTest : public ::testing::Test {
 protected:
  WebSocketHostPageTest()
      : files_{std::filesystem::temp_directory_path() /
               ("orbital_websocket_host_page_test_" + std::to_string(std::random_device{}()))},
        page_{files_ / "page"},
        host_{shared_screen_,
              [](int /* min */, int max) { return max; },
              GameClock{std::chrono::steady_clock::now()},
              ListenEndpoint{},
              page_,
              StepId{1}} {
    writeFile(page_ / "index.html", "the index");
    writeFile(page_ / "assets" / "page.js", "the script");
    writeFile(page_ / "orbital_phone.mjs", "the module");
    writeFile(page_ / "orbital_phone.wasm", "the WebAssembly");
    writeFile(page_ / "src" / "page.ts", "the source");
    writeFile(page_ / "package.json", "the manifest");
    writeFile(page_ / "node_modules" / "tool" / "index.js", "the tool");
    writeFile(files_ / "secret.html", "the secret");
    std::filesystem::create_symlink(files_ / "secret.html", page_ / "link_to_secret.html");
  }

  ~WebSocketHostPageTest() override {
    host_.stop();
    std::filesystem::remove_all(files_);
  }

  WebSocketHostPageTest(const WebSocketHostPageTest&) = delete;
  WebSocketHostPageTest& operator=(const WebSocketHostPageTest&) = delete;

  const std::filesystem::path files_;
  const std::filesystem::path page_;
  RecordingSharedScreen shared_screen_;
  WebSocketHost host_;
};

}  // namespace

/// @subsection the page

TEST_F(WebSocketHostPageTest, ServesIndexAtRoot) {
  // When: a browser gets the root
  const ix::HttpResponsePtr response = httpGet(host_.port(), "/");

  // Then: it gets the page's index
  EXPECT_EQ(response->statusCode, 200);
  EXPECT_EQ(response->body, "the index");
}

TEST_F(WebSocketHostPageTest, ServesFileOfPath) {
  // When: a browser gets a file of the page in a subdirectory
  const ix::HttpResponsePtr response = httpGet(host_.port(), "/assets/page.js");

  // Then: it gets that file
  EXPECT_EQ(response->statusCode, 200);
  EXPECT_EQ(response->body, "the script");
}

/// @brief A browser runs a module only if it comes as JavaScript
TEST_F(WebSocketHostPageTest, ServesModuleAsJavaScript) {
  // When: a browser gets the WebAssembly phone's module
  const ix::HttpResponsePtr response = httpGet(host_.port(), "/orbital_phone.mjs");

  // Then: it comes as JavaScript
  EXPECT_EQ(response->headers["Content-Type"], "text/javascript");
}

/// @brief A browser compiles WebAssembly while it loads only if it comes as WebAssembly
TEST_F(WebSocketHostPageTest, ServesWebAssemblyAsWasm) {
  // When: a browser gets the WebAssembly phone
  const ix::HttpResponsePtr response = httpGet(host_.port(), "/orbital_phone.wasm");

  // Then: it comes as WebAssembly
  EXPECT_EQ(response->headers["Content-Type"], "application/wasm");
}

/// @brief The host serves the page to anyone on the LAN, which needs neither its sources nor its tools
TEST_F(WebSocketHostPageTest, ServesNoFileOfKindPageDoesNotLoad) {
  // When: a browser gets the page's TypeScript source and its package manifest
  const ix::HttpResponsePtr source = httpGet(host_.port(), "/src/page.ts");
  const ix::HttpResponsePtr manifest = httpGet(host_.port(), "/package.json");

  // Then: neither is found
  EXPECT_EQ(source->statusCode, 404);
  EXPECT_EQ(manifest->statusCode, 404);
}

TEST_F(WebSocketHostPageTest, ServesNoInstalledPackage) {
  // When: a browser gets a script of a package installed beside the page
  const ix::HttpResponsePtr response = httpGet(host_.port(), "/node_modules/tool/index.js");

  // Then: it is not found
  EXPECT_EQ(response->statusCode, 404);
}

TEST_F(WebSocketHostPageTest, ServesNoFileOutsidePageDirectory) {
  // When: a browser asks for the file beside the page's directory
  const ix::HttpResponsePtr response = httpGet(host_.port(), "/../secret.html");

  // Then: it is not found
  EXPECT_EQ(response->statusCode, 404);
}

TEST_F(WebSocketHostPageTest, ServesNoFileOutsidePageDirectoryFromSubdirectory) {
  // When: a browser asks for the file beside the page's directory, from a subdirectory of the page
  const ix::HttpResponsePtr response = httpGet(host_.port(), "/assets/../../secret.html");

  // Then: it is not found
  EXPECT_EQ(response->statusCode, 404);
}

TEST_F(WebSocketHostPageTest, ServesNoFileThatLinkLeadsToOutsidePageDirectory) {
  // When: a browser asks for a link in the page's directory to the file beside it
  const ix::HttpResponsePtr response = httpGet(host_.port(), "/link_to_secret.html");

  // Then: it is not found
  EXPECT_EQ(response->statusCode, 404);
}

TEST_F(WebSocketHostPageTest, AcceptsPhonesBesidePage) {
  // When: a phone connects to the host that serves the page
  BareClient phone{host_.port(), AS_PLAYER_A};

  // Then: its link opens
  EXPECT_TRUE(comesTrue([&phone] { return phone.isOpen(); }));
}

TEST_F(WebSocketHostTest, ServesNoPageWithoutPageDirectory) {
  // When: a browser gets the root of a host that serves no page
  const ix::HttpResponsePtr response = httpGet(host_.port(), "/");

  // Then: it is not found
  EXPECT_EQ(response->statusCode, 404);
}

}  // namespace websocket
}  // namespace orbital
}  // namespace snake
