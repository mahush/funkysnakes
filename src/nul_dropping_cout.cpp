#include "snake/nul_dropping_cout.hpp"

#include <algorithm>
#include <iostream>

namespace snake {

NulDroppingBuffer::int_type NulDroppingBuffer::overflow(int_type ch) {
  if (traits_type::eq_int_type(ch, traits_type::eof()) || traits_type::to_char_type(ch) == '\0') {
    return traits_type::not_eof(ch);
  }
  return target_->sputc(traits_type::to_char_type(ch));
}

std::streamsize NulDroppingBuffer::xsputn(const char* text, std::streamsize count) {
  const char* begin = text;
  const char* const end = text + count;
  while (begin != end) {
    const char* nul = std::find(begin, end, '\0');
    if (target_->sputn(begin, nul - begin) != nul - begin) {
      return begin - text;
    }
    begin = nul == end ? end : nul + 1;
  }
  return count;
}

int NulDroppingBuffer::sync() { return target_->pubsync(); }

NulDroppingCout::NulDroppingCout() : original_{std::cout.rdbuf()}, buffer_{original_} { std::cout.rdbuf(&buffer_); }

NulDroppingCout::~NulDroppingCout() {
  std::cout.flush();
  std::cout.rdbuf(original_);
}

}  // namespace snake
