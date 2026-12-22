#pragma once

#include <ios>
#include <streambuf>

namespace snake {

/**
 * @brief Stream buffer that passes everything but NUL bytes on to another
 *
 * FTXUI appends a NUL byte to every frame as a flush marker for the web. Terminals ignore it, but vim's :terminal
 * prints it in the bottom right corner and scrolls the frame by a line.
 */
class NulDroppingBuffer : public std::streambuf {
 public:
  explicit NulDroppingBuffer(std::streambuf* target) : target_{target} {}

 protected:
  int_type overflow(int_type ch) override;
  std::streamsize xsputn(const char* text, std::streamsize count) override;
  int sync() override;

 private:
  std::streambuf* target_;
};

/**
 * @brief Routes std::cout through a NulDroppingBuffer for the lifetime of this object
 */
class NulDroppingCout {
 public:
  NulDroppingCout();
  ~NulDroppingCout();
  NulDroppingCout(const NulDroppingCout&) = delete;
  NulDroppingCout& operator=(const NulDroppingCout&) = delete;
  NulDroppingCout(NulDroppingCout&&) = delete;
  NulDroppingCout& operator=(NulDroppingCout&&) = delete;

 private:
  std::streambuf* original_;
  NulDroppingBuffer buffer_;
};

}  // namespace snake
