#include "orbital_websocket/websocket_host.hpp"

#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>

namespace snake {
namespace orbital {
namespace websocket {

namespace placement_link = placements::placement_link;
namespace seat_authority = platform::seat_authority;
using admission_policy::GamePhase;
using seat_authority::PhoneId;
using std::chrono::milliseconds;

// The host's end of its link to a phone: sends what the composition tells the phone
class WebSocketHost::Downlink : public placement_link::HostToPhone {
 public:
  Downlink(WebSocketHost& host, PlayerId phone) : host_{host}, phone_{std::move(phone)} {}

  void gameStarted(const placement_link::GameStarted& started) override {
    send(started);
    host_.runStepsFrom(started.t0);
  }

  void startRejected(const game_boundary::StartRejected& rejected) override { send(rejected); }

  void handoverOutlookUpdated(const game_boundary::HandoverOutlookView& view) override { send(view); }

  void foodViewUpdated(const game_boundary::FoodView& view) override { send(view); }

  void concluded(const round_authority::RoundConcluded& concluded) override {
    send(concluded);
    host_.phase_ = GamePhase::CONCLUDED;
  }

 private:
  void send(const HostToPhoneMessage& message) { host_.link_server_->send(phone_, message); }

  WebSocketHost& host_;
  const PlayerId phone_;
};

WebSocketHost::WebSocketHost(game_boundary::SharedScreenEndOutbound& shared_screen,
                             RandomIntGeneratorFn random_int_fn,
                             GameClock clock,
                             const ListenEndpoint& endpoint,
                             const std::optional<std::filesystem::path>& page_directory,
                             StepId last_step,
                             milliseconds step_clock_ahead)
    : clock_{std::move(clock)}, last_step_{last_step} {
  placement_link::HostToPhoneByPlayer phones;
  for (const PlayerId& player : seat_authority::freeSeats(seats_)) {
    downlinks_[player] = std::make_unique<Downlink>(*this, player);
    phones.emplace(player, *downlinks_[player]);
  }
  composition_ =
      std::make_unique<placements::HostComposition>(shared_screen, std::move(phones), std::move(random_int_fn));
  step_timer_ = std::make_unique<StepTimer>(thread_.ioContext(), clock_, [this, step_clock_ahead](milliseconds now) {
    composition_->runDueSteps(now + step_clock_ahead);
  });
  link_server_ = std::make_unique<LinkServer>(
      thread_.ioContext(),
      clock_,
      endpoint,
      page_directory,
      [this](PhoneId phone, const PlayerId& seat) { return join(phone, seat); },
      [this](const PhoneToHostMessage& message) { receive(message); },
      [this](PhoneId phone) { seats_ = seat_authority::leave(std::move(seats_), phase_, phone); });
  thread_.start();
}

WebSocketHost::~WebSocketHost() { stop(); }

std::uint16_t WebSocketHost::port() const { return link_server_->port(); }

std::vector<PlayerId> WebSocketHost::freeSeats() const {
  return thread_.call([this] { return seat_authority::freeSeats(seats_); });
}

std::optional<milliseconds> WebSocketHost::startedAt() const {
  return thread_.call([this] { return t0_; });
}

std::map<PlayerId, PhoneLog> WebSocketHost::phoneLogs() const {
  return thread_.call([this] { return link_server_->logs(); });
}

std::vector<FiringLateness> WebSocketHost::stepLateness() const {
  return thread_.call([this] { return step_timer_->latenessLog(); });
}

void WebSocketHost::stop() {
  link_server_->stop();
  thread_.stop();
}

bool WebSocketHost::join(PhoneId phone, const PlayerId& seat) {
  std::optional<seat_authority::JoinRejection> rejection;
  std::tie(seats_, rejection) = seat_authority::join(std::move(seats_), phase_, phone, seat);
  return !rejection;
}

void WebSocketHost::runStepsFrom(milliseconds t0) {
  // Every phone is told of the same start
  if (!t0_) {
    t0_ = t0;
    phase_ = GamePhase::RUNNING;
    step_timer_->start(t0, last_step_);
  }
}

void WebSocketHost::receive(const PhoneToHostMessage& message) {
  std::visit(
      [this](const auto& fact) {
        if constexpr (std::is_same_v<std::decay_t<decltype(fact)>, game_boundary::Start>) {
          if (seat_authority::startPossible(seats_)) {
            composition_->start(fact, clock_.at(std::chrono::steady_clock::now()));
          }
        } else {
          composition_->forward(fact);
        }
      },
      message);
}

}  // namespace websocket
}  // namespace orbital
}  // namespace snake
