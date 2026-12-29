#include "orbital_loopback/platform_application.hpp"

#include <functional>
#include <set>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <variant>

#include "domain/orbital/board_setup_policy.hpp"

namespace snake {
namespace orbital {
namespace loopback {

namespace placement_link = placements::placement_link;
using placement_link::LinkMessage;
using placements::HostComposition;
using placements::PhoneComposition;
using placements::Record;

// A phone's end of its link to the host: hands the phone's records to the transport
class PlatformApplication::Uplink : public placement_link::PhoneToHost {
 public:
  Uplink(PlayerId phone, LinkTransport& transport) : phone_{std::move(phone)}, transport_{transport} {}

  void forward(const game_boundary::Start& start) override {
    transport_.send(LinkMessage{phone_, LinkMessage::Direction::TO_HOST, start});
  }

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

  void startRejected(const game_boundary::StartRejected& rejected) override {
    transport_.send(LinkMessage{phone_, LinkMessage::Direction::TO_PHONE, rejected});
  }

  void handoverOutlookUpdated(const game_boundary::HandoverOutlookView& view) override {
    transport_.send(LinkMessage{phone_, LinkMessage::Direction::TO_PHONE, view});
  }

  void foodViewUpdated(const game_boundary::FoodView& view) override {
    transport_.send(LinkMessage{phone_, LinkMessage::Direction::TO_PHONE, view});
  }

  void concluded(const round_authority::RoundConcluded& concluded) override {
    transport_.send(LinkMessage{phone_, LinkMessage::Direction::TO_PHONE, concluded});
  }

 private:
  PlayerId phone_;
  LinkTransport& transport_;
};

PlatformApplication::PlatformApplication(const std::vector<PlayerId>& phones,
                                         const game_boundary::PlayersEndOutboundByPlayer& players,
                                         game_boundary::SharedScreenEndOutbound& shared_screen,
                                         LinkTransport& transport,
                                         RandomIntGeneratorFn random_int_fn)
    : ExecutionInterface{std::move(random_int_fn)} {
  placement_link::HostToPhoneByPlayer downlinks;
  std::set<PlayerId> composed;
  for (const PlayerId& player : phones) {
    // Checked before composing: a second phone would replace the first, whose links the host would still hold
    if (!composed.insert(player).second) {
      throw std::invalid_argument{"a player has one phone"};
    }
    const auto side = players.find(player);
    if (side == players.end()) {
      throw std::invalid_argument{"a player's phone reports to the player's side"};
    }
    uplinks_[player] = std::make_unique<Uplink>(player, transport);
    phones_[player] = std::make_unique<PhoneComposition>(player, side->second.get(), *uplinks_[player]);
    downlinks_[player] = std::make_unique<Downlink>(player, transport);
    downlinks.emplace(player, *downlinks_[player]);
  }
  std::set<PlayerId> players_of_game;
  for (const auto& [player, snake] : board_setup_policy::startLayout().snakes) {
    players_of_game.insert(player);
  }
  if (composed != players_of_game) {
    throw std::invalid_argument{"the players with a phone are the players of the game"};
  }
  for (const auto& [player, side] : players) {
    if (composed.count(player) == 0) {
      throw std::invalid_argument{"a players' side is for a player of the game"};
    }
  }
  host_ = std::make_unique<HostComposition>(shared_screen, std::move(downlinks), randomIntFn());
}

PlatformApplication::~PlatformApplication() = default;

void PlatformApplication::start(const game_boundary::Start& start) { phoneOf(start.player).start(start); }

void PlatformApplication::submit(const game_boundary::Submit& submit) {
  phoneOf(submit.player).submit(submit.target, host_time_);
}

void PlatformApplication::elapse(const game_execution_interface::TimeElapsed& elapsed) {
  if (elapsed.duration < std::chrono::milliseconds{0}) {
    throw std::invalid_argument{"elapsed time must not be negative"};
  }
  host_time_ += elapsed.duration;
}

void PlatformApplication::runDueSteps(std::chrono::milliseconds host_time) { host_->runDueSteps(host_time); }

void PlatformApplication::transmitAtDueOpportunities(const PlayerId& player, std::chrono::milliseconds host_time) {
  phones_.at(player)->transmitAtDueOpportunities(host_time);
}

PhoneComposition& PlatformApplication::phoneOf(const PlayerId& player) const {
  const auto phone = phones_.find(player);
  if (phone == phones_.end()) {
    throw std::invalid_argument{"a player without a phone is no player of the game"};
  }
  return *phone->second;
}

void PlatformApplication::deliver(const LinkMessage& message) {
  std::visit(
      [this, &message](const auto& fact) {
        using TFact = std::decay_t<decltype(fact)>;
        if constexpr (std::is_same_v<TFact, game_boundary::Start>) {
          host_->start(fact, host_time_);
        } else if constexpr (std::is_same_v<TFact, placement_link::GameStarted>) {
          phones_.at(message.phone)->gameStarted(fact);
        } else if constexpr (std::is_same_v<TFact, game_boundary::StartRejected>) {
          phones_.at(message.phone)->startRejected(fact);
        } else if constexpr (std::is_same_v<TFact, game_boundary::HandoverOutlookView>) {
          phones_.at(message.phone)->handoverOutlookUpdated(fact);
        } else if constexpr (std::is_same_v<TFact, game_boundary::FoodView>) {
          phones_.at(message.phone)->foodViewUpdated(fact);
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
