/*
 * SPDX-FileCopyrightText: 2026 Abhishek Agarwal
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef BACKENDS_P4FMT_FORMATLEXER_H_
#define BACKENDS_P4FMT_FORMATLEXER_H_

#include <cstddef>
#include <sstream>
#include <vector>

#include "backends/p4fmt/formatTokens.h"
#include "frontends/parsers/p4/abstractP4Lexer.hpp"
#include "frontends/parsers/parserDriver.h"

namespace P4::P4Fmt {

/// Feeds unpreprocessed source to the compiler's parser: hides directives, recovers type names.
class FormatLexer final : public AbstractP4Lexer {
 public:
    explicit FormatLexer(const FormatTokens &source);

    Token yylex(P4ParserDriver &driver) override;

 private:
    using Kind = P4Parser::symbol_kind;

    /// S_END for every index past the last token.
    Kind::symbol_kind_type kind(size_t index) const;

    /// Finds the closer of every ( and [, and of every < that can open a type argument list.
    void pairBrackets();

    /// The index of the bracket that closes the one at open, or tokens.size().
    size_t closing(size_t open) const;

    bool isAngle(size_t index) const;

    /// Like closing() for <, but tokens.size() if open is no < or can only be a comparison.
    size_t closingAngle(size_t open) const;

    /// Whether the brackets at open and close are a cast, so that a type is between them.
    bool isCast(size_t open, size_t close) const;

    /// Marks the names that the tokens around them show to be types.
    void guessTypes();

    std::istringstream input;
    std::vector<Token> tokens;
    std::vector<size_t> closers;
    std::vector<bool> types;
    size_t next = 0;
};

}  // namespace P4::P4Fmt

#endif /* BACKENDS_P4FMT_FORMATLEXER_H_ */
