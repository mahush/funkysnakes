#include "orbital_websocket/json_phone.hpp"

#include <type_traits>
#include <utility>
#include <variant>

namespace snake {
namespace orbital {
namespace websocket {

namespace placement_link = placements::placement_link;
using std::chrono::milliseconds;

// The phone's end of its link to the host
class JsonPhone::Uplink : public placement_link::PhoneToHost {
 public:
  explicit Uplink(TakeTextFn send_fn) : send_fn_{std::move(send_fn)} {}

  void forward(const game_boundary::Start& start) override { send_fn_(encode(start)); }

  void forward(const OrderSubmitted& submitted) override { send_fn_(encode(submitted)); }

  void forward(const OrderTransmitted& transmitted) override { send_fn_(encode(transmitted)); }

 private:
  const TakeTextFn send_fn_;
};

// The player's side of what the phone reports
class JsonPhone::PlayersSide : public game_boundary::PlayersEndOutbound {
 public:
  explicit PlayersSide(TakeTextFn report_fn) : report_fn_{std::move(report_fn)} {}

  void startRejected(const game_boundary::StartRejected& rejected) override { report_fn_(encode(rejected)); }

  void submissionOutcome(const game_boundary::SubmissionOutcome& outcome) override {
    report_fn_(std::visit([](const auto& item) { return encode(PhoneReport{item}); }, outcome));
  }

  void orderSubmitted(const OrderSubmitted& submitted) override { report_fn_(encode(submitted)); }

  void orderTransmitted(const OrderTransmitted& transmitted) override { report_fn_(encode(transmitted)); }

  void concluded(const round_authority::RoundConcluded& concluded) override { report_fn_(encode(concluded)); }

  void selectionViewUpdated(const game_boundary::SelectionView& view) override {
    report_fn_(encode(PhoneReport{view}));
  }

  void handoverProspectUpdated(const game_boundary::HandoverProspectView& view) override { report_fn_(encode(view)); }

  void foodViewUpdated(const game_boundary::FoodView& view) override { report_fn_(encode(view)); }

 private:
  const TakeTextFn report_fn_;
};

JsonPhone::JsonPhone(const PlayerId& player, TakeTextFn send_to_host_fn, TakeTextFn report_to_player_fn)
    : player_{player},
      uplink_{std::make_unique<Uplink>(std::move(send_to_host_fn))},
      players_side_{std::make_unique<PlayersSide>(std::move(report_to_player_fn))},
      composition_{player, *players_side_, *uplink_} {}

JsonPhone::~JsonPhone() = default;

std::optional<DecodingError> JsonPhone::receive(const std::string& text) {
  const std::variant<HostToPhoneMessage, DecodingError> decoded = decodeHostToPhone(text);
  if (const auto* error = std::get_if<DecodingError>(&decoded)) {
    return *error;
  }
  std::visit(
      [this](const auto& fact) {
        using TFact = std::decay_t<decltype(fact)>;
        if constexpr (std::is_same_v<TFact, placement_link::GameStarted>) {
          composition_.gameStarted(fact);
        } else if constexpr (std::is_same_v<TFact, game_boundary::StartRejected>) {
          composition_.startRejected(fact);
        } else if constexpr (std::is_same_v<TFact, game_boundary::HandoverProspectView>) {
          composition_.handoverProspectUpdated(fact);
        } else if constexpr (std::is_same_v<TFact, game_boundary::FoodView>) {
          composition_.foodViewUpdated(fact);
        } else {
          composition_.concluded(fact);
        }
      },
      std::get<HostToPhoneMessage>(decoded));
  return std::nullopt;
}

void JsonPhone::start(RoundId round) { composition_.start(game_boundary::Start{player_, round}); }

void JsonPhone::transmitAtDueOpportunities(milliseconds host_time) {
  composition_.transmitAtDueOpportunities(host_time);
}

void JsonPhone::submit(Point target, milliseconds host_time) { composition_.submit(target, host_time); }

}  // namespace websocket
}  // namespace orbital
}  // namespace snake
