#include "orbital_websocket/test_phone.hpp"

#include <type_traits>
#include <utility>
#include <variant>

namespace snake {
namespace orbital {
namespace websocket {

namespace placement_link = placements::placement_link;
using std::chrono::milliseconds;

// The phone's end of its link to the host: sends what the composition forwards
class TestPhone::Uplink : public placement_link::PhoneToHost {
 public:
  explicit Uplink(TestPhone& phone) : phone_{phone} {}

  void forward(const game_boundary::Start& start) override { phone_.link_client_->send(start); }

  void forward(const OrderSubmitted& submitted) override { phone_.link_client_->send(submitted); }

  void forward(const OrderTransmitted& transmitted) override { phone_.link_client_->send(transmitted); }

 private:
  TestPhone& phone_;
};

TestPhone::TestPhone(const PlayerId& player,
                     game_boundary::PlayersEndOutbound& players_side,
                     std::uint16_t port,
                     GameClock clock,
                     StepId last_step,
                     milliseconds first_message_delay)
    : player_{player}, clock_{std::move(clock)}, last_step_{last_step}, uplink_{std::make_unique<Uplink>(*this)} {
  composition_ = std::make_unique<placements::PhoneComposition>(player, players_side, *uplink_);
  opportunity_timer_ = std::make_unique<StepTimer>(
      thread_.ioContext(), clock_, [this](milliseconds now) { composition_->transmitAtDueOpportunities(now); });
  link_client_ = std::make_unique<LinkClient>(
      thread_.ioContext(),
      clock_,
      port,
      player,
      [this](const HostToPhoneMessage& message) { receive(message); },
      first_message_delay);
  thread_.start();
}

TestPhone::~TestPhone() { stop(); }

bool TestPhone::connected() const {
  return thread_.call([this] { return link_client_->connected(); });
}

void TestPhone::start(RoundId round) {
  thread_.call([this, round] { composition_->start(game_boundary::Start{player_, round}); });
}

void TestPhone::tap(Point target) {
  thread_.call([this, target] {
    tap_times_.push_back(now());
    composition_->submit(target, tap_times_.back());
  });
}

std::vector<milliseconds> TestPhone::tapTimes() const {
  return thread_.call([this] { return tap_times_; });
}

LinkEndLog TestPhone::linkLog() const {
  return thread_.call([this] { return link_client_->log(); });
}

std::vector<FiringLateness> TestPhone::opportunityLateness() const {
  return thread_.call([this] { return opportunity_timer_->latenessLog(); });
}

void TestPhone::stop() {
  link_client_->stop();
  thread_.stop();
}

void TestPhone::receive(const HostToPhoneMessage& message) {
  std::visit(
      [this](const auto& fact) {
        using TFact = std::decay_t<decltype(fact)>;
        if constexpr (std::is_same_v<TFact, placement_link::GameStarted>) {
          composition_->gameStarted(fact);
          opportunity_timer_->start(fact.t0, last_step_);
        } else if constexpr (std::is_same_v<TFact, game_boundary::StartRejected>) {
          composition_->startRejected(fact);
        } else if constexpr (std::is_same_v<TFact, game_boundary::HandoverOutlookView>) {
          composition_->handoverOutlookUpdated(fact);
        } else if constexpr (std::is_same_v<TFact, game_boundary::FoodView>) {
          composition_->foodViewUpdated(fact);
        } else {
          composition_->concluded(fact);
        }
      },
      message);
}

milliseconds TestPhone::now() const { return clock_.at(std::chrono::steady_clock::now()); }

}  // namespace websocket
}  // namespace orbital
}  // namespace snake
