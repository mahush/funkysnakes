#include "domain/common/snake_predicates.hpp"

#include <algorithm>

#include "domain/common/snake_authority.hpp"

namespace snake {

bool snakeBitesItself(const Snake& snake) {
  return std::find(snake_authority::tail(snake).begin(),
                   snake_authority::tail(snake).end(),
                   snake_authority::head(snake)) != snake_authority::tail(snake).end();
}

bool firstBitesSecond(const Snake& first, const Snake& second) {
  const Point& attacker_head = snake_authority::head(first);

  if (attacker_head == snake_authority::head(second)) {
    return true;
  }

  return std::find(snake_authority::tail(second).begin(), snake_authority::tail(second).end(), attacker_head) !=
         snake_authority::tail(second).end();
}

bool bothBiteEachOther(const Snake& a, const Snake& b) { return firstBitesSecond(a, b) && firstBitesSecond(b, a); }

}  // namespace snake
