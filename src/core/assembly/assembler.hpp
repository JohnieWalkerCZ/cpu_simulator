#pragma once
#include "../config.hpp"
#include "../execution/decoder.hpp"
#include "../wide_int.hpp"
#include <cstdint>
#include <unordered_map>
#include <vector>

enum class OperandType { Register, Immediate };

class Assembler {
  public:
    Assembler(const Config &config);
    std::vector<uint8_t> assemble(const std::string &source,
                                  word_t load_address = 0);

    using SourceLines = std::unordered_map<word_t, size_t, WordHash>;
    const SourceLines &source_lines() const { return source_lines_; }
    size_t error_line() const { return line_number_; }

  private:
    SourceLines source_lines_;
    size_t line_number_ = 0;
    const Config &config_;
    int reg_field_width_;
    int opcode_field_width_;

    std::vector<std::string> tokenize(const std::string &line);
    int get_register_index(const std::string &name) const;
    word_t
    parse_operand(const std::string &op,
                  const std::unordered_map<std::string, word_t> &labels);
    OperandType determine_operand_type(const std::string &token);
    std::vector<OperandType> get_expected_signature(const Instruction &inst);
};
