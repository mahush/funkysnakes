#include "orbital_loopback/platform_application.hpp"

#include <functional>
#include <type_traits>
#include <utility>
#include <variant>

namespace snake {
namespace orbital {
namespace loopback {

using placement_link::LinkMessage;

namespace {

// The players, one phone each
const std::vector<PlayerId>& playersOfGame() {
  static const std::vector<PlayerId> PLAYERS{PLAYER_A, PLAYER_B};
  return PLAYERS;
}

}  // namespace

// A phone's end of its link to the host: hands the phone's records to the transport
class PlatformApplication::Uplink : public placement_link::PhoneToHost {
 public:
  Uplink(PlayerId phone, LinkTransport& transport) : phone_{std::move(phone)}, transport_{transport} {}

  void forward(const OrderSubmitted& submitted) override {
    transport_.send(LinkMessage{phone_, LinkMessage::Direction::TO_HOST, submitted});
  }

  void forward(const OrderTransmitted& transmitted) override {
    transport_.send(LinkMessage{phone_, LinkMessage::Direction::TO_HOST, transmitted});
  }

 private:
  PlayerId phone_;
  LinkTransport& transport_;
};

// The host's end of its link to a phone: hands what the host tells the phone to the transport
class PlatformApplication::Downlink : public placement_link::HostToPhone {
 public:
  Downlink(PlayerId phone, LinkTransport& transport) : phone_{std::move(phone)}, transport_{transport} {}

  void gameStarted(const placement_link::GameStarted& started) override {
    transport_.send(LinkMessage{phone_, LinkMessage::Direction::TO_PHONE, started});
  }

  void concluded(const round_authority::RoundConcluded& concluded) override {
    transport_.send(LinkMessage{phone_, LinkMessage::Direction::TO_PHONE, concluded});
  }

 private:
  PlayerId phone_;
  LinkTransport& transport_;
};

PlatformApplication::PlatformApplication(game_boundary::PlayersEndOutbound& players,
                                         LinkTransport& transport,
                                         RandomIntGeneratorFn random_int_fn) {
  std::vector<std::reference_wrapper<placement_link::HostToPhone>> downlinks;
  for (const PlayerId& player : playersOfGame()) {
    uplinks_[player] = std::make_unique<Uplink>(player, transport);
    phones_[player] = std::make_unique<PhoneComposition>(player, players, *uplinks_[player]);
    downlinks_[player] = std::make_unique<Downlink>(player, transport);
    downlinks.emplace_back(*downlinks_[player]);
  }
  host_ = std::make_unique<HostComposition>(players, std::move(downlinks), std::move(random_int_fn));
}

PlatformApplication::~PlatformApplication() = default;

const std::vector<PlayerId>& PlatformApplication::players() const { return playersOfGame(); }

void PlatformApplication::start(const game_boundary::Start& start, std::chrono::milliseconds host_time) {
  host_->start(start, host_time);
}

void PlatformApplication::runDueSteps(std::chrono::milliseconds host_time) { host_->runDueSteps(host_time); }

void PlatformApplication::transmitAtDueOpportunities(const PlayerId& player, std::chrono::milliseconds host_time) {
  phones_.at(player)->transmitAtDueOpportunities(host_time);
}

void PlatformApplication::submit(const PlayerId& player, Point target, std::chrono::milliseconds host_time) {
  phones_.at(player)->submit(target, host_time);
}

void PlatformApplication::deliver(const LinkMessage& message) {
  std::visit(
      [this, &message](const auto& fact) {
        using TFact = std::decay_t<decltype(fact)>;
        if constexpr (std::is_same_v<TFact, placement_link::GameStarted>) {
          phones_.at(message.phone)->gameStarted(fact);
        } else if constexpr (std::is_same_v<TFact, round_authority::RoundConcluded>) {
          phones_.at(message.phone)->concluded(fact);
        } else {
          host_->forward(fact);
        }
      },
      message.message);
}

const Record& PlatformApplication::record() const { return host_->record(); }

}  // namespace loopback
}  // namespace orbital
}  // namespace snake
