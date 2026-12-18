/*
 * SPDX-FileCopyrightText: 2026 Abhishek Agarwal
 * SPDX-License-Identifier: Apache-2.0
 */

#include "backends/p4fmt/formatLexer.h"

#include <algorithm>
#include <string>
#include <vector>

#include "backends/p4fmt/preprocessor.h"
#include "frontends/parsers/p4/p4lexer.hpp"

namespace P4::P4Fmt {

namespace {

/// P4Lexer ends a directive at the first newline, even inside a comment, so blank them out here.
std::string withoutDirectives(const FormatTokens &source) {
    std::string text(source.source);
    for (const auto &directive : scanDirectives(source)) {
        if (text[directive.begin] != '#') continue;  // The parser reads a @pragma line itself.
        std::replace_if(
            text.begin() + directive.begin, text.begin() + directive.end,
            [](char c) { return c != '\n'; }, ' ');
    }
    return text;
}

}  // namespace

FormatLexer::FormatLexer(const FormatTokens &source) : input(withoutDirectives(source)) {}

FormatLexer::Token FormatLexer::yylex(P4ParserDriver &driver) {
    if (tokens.empty()) {
        // Read everything first: only the tokens after a name tell whether it is a type.
        P4Lexer lexer(input);
        do {
            tokens.push_back(lexer.yylex(driver));
        } while (tokens.back().kind() != Kind::S_END);
        pairBrackets();
        guessTypes();
    }
    const auto index = std::min(next++, tokens.size() - 1);
    const auto &token = tokens[index];
    if (token.kind() != Kind::S_IDENTIFIER) return token;

    using SymbolKind = P4ParserDriver::SymbolKind;
    const auto name = token.value.as<cstring>();
    const auto symbol = driver.lookupIdentifier(name);
    const bool isType =
        symbol == SymbolKind::Identifier ? types[index] : symbol != SymbolKind::TemplateIdentifier;
    return isType ? P4Parser::make_TYPE_IDENTIFIER(name, token.location) : token;
}

P4Parser::symbol_kind::symbol_kind_type FormatLexer::kind(size_t index) const {
    return index < tokens.size() ? tokens[index].kind() : Kind::S_END;
}

void FormatLexer::pairBrackets() {
    const auto none = tokens.size();
    closers.assign(none, none);
    std::vector<size_t> parens;
    std::vector<size_t> brackets;
    for (size_t i = 0; i < none; ++i) {
        const bool round = kind(i) == Kind::S_L_PAREN || kind(i) == Kind::S_R_PAREN;
        auto &open = round ? parens : brackets;
        if (kind(i) == Kind::S_L_PAREN || kind(i) == Kind::S_L_BRACKET) {
            open.push_back(i);
        } else if ((kind(i) == Kind::S_R_PAREN || kind(i) == Kind::S_R_BRACKET) && !open.empty()) {
            closers[open.back()] = i;
            open.pop_back();
        }
    }

    // The first < or > that a type argument list reaches from each token, read from the end.
    std::vector<size_t> next(none + 1, none);
    for (auto i = none; i-- > 0;) {
        switch (kind(i)) {
            case Kind::S_L_ANGLE:
            case Kind::S_L_ANGLE_ARGS: {
                auto close = next[i + 1];
                while (close < none && isAngle(close)) {
                    close = closers[close] < none ? next[closers[close] + 1] : none;
                }
                closers[i] = close;
                next[i] = i;
                break;
            }
            case Kind::S_R_ANGLE:
            case Kind::S_R_ANGLE_SHIFT:
                next[i] = i;
                break;
            case Kind::S_L_PAREN:
            case Kind::S_L_BRACKET:
                if (closers[i] < none) next[i] = next[closers[i] + 1];
                break;
            case Kind::S_BIT:
            case Kind::S_BOOL:
            case Kind::S_COMMA:
            case Kind::S_DONTCARE:
            case Kind::S_DOT:
            case Kind::S_ERROR:
            case Kind::S_IDENTIFIER:
            case Kind::S_INT:
            case Kind::S_INTEGER:
            case Kind::S_LIST:
            case Kind::S_STRING:
            case Kind::S_TUPLE:
            case Kind::S_VARBIT:
            case Kind::S_VOID:
                next[i] = next[i + 1];
                break;
            default:
                break;  // No type argument list goes past this token.
        }
    }
}

size_t FormatLexer::closing(size_t open) const {
    return open < closers.size() ? closers[open] : tokens.size();
}

bool FormatLexer::isAngle(size_t index) const {
    return kind(index) == Kind::S_L_ANGLE || kind(index) == Kind::S_L_ANGLE_ARGS;
}

size_t FormatLexer::closingAngle(size_t open) const {
    return isAngle(open) ? closing(open) : tokens.size();
}

bool FormatLexer::isCast(size_t open, size_t close) const {
    if (kind(open) != Kind::S_L_PAREN || kind(close) != Kind::S_R_PAREN) return false;
    switch (kind(open - 1)) {
        case Kind::S_IDENTIFIER:
        case Kind::S_FOR:
        case Kind::S_IF:
        case Kind::S_R_ANGLE:
        case Kind::S_R_BRACKET:
        case Kind::S_SELECT:
        case Kind::S_SWITCH:
            return false;  // The brackets of a call or a statement.
        default:
            break;
    }
    switch (kind(close + 1)) {
        case Kind::S_COMPLEMENT:
        case Kind::S_FALSE:
        case Kind::S_IDENTIFIER:
        case Kind::S_INTEGER:
        case Kind::S_INVALID:
        case Kind::S_L_BRACE:
        case Kind::S_L_PAREN:
        case Kind::S_NOT:
        case Kind::S_STRING_LITERAL:
        case Kind::S_TRUE:
            return true;
        default:
            return false;  // (x) + 1 is not a cast, and neither is (x).
    }
}

void FormatLexer::guessTypes() {
    const auto isName = [this](size_t i) {
        switch (kind(i)) {
            case Kind::S_IDENTIFIER:
            case Kind::S_ACTIONS:
            case Kind::S_APPLY:
            case Kind::S_ENTRIES:
            case Kind::S_KEY:
            case Kind::S_LIST:
            case Kind::S_PRIORITY:
            case Kind::S_STATE:
            case Kind::S_TYPE:
                return true;
            default:
                return false;
        }
    };
    const auto endsArgument = [this](size_t i) {
        return kind(i) == Kind::S_COMMA || kind(i) == Kind::S_R_ANGLE ||
               kind(i) == Kind::S_R_ANGLE_SHIFT;
    };

    types.assign(tokens.size(), false);
    for (size_t i = 1; i < tokens.size(); ++i) {
        if (kind(i) != Kind::S_IDENTIFIER && kind(i) != Kind::S_VALUESET) continue;
        if (kind(i - 1) == Kind::S_AT) continue;  // The name of an annotation.

        auto after = i + 1;
        const auto close = closingAngle(after);
        const bool isTemplate = close < tokens.size();
        if (isTemplate) {
            // The grammar accepts a plain name for every type argument but the first.
            if (kind(after + 1) == Kind::S_IDENTIFIER && endsArgument(after + 2)) {
                types[after + 1] = true;
            }
            after = close + 1;
        }
        if (kind(i) == Kind::S_VALUESET) continue;

        while (kind(after) == Kind::S_L_BRACKET) after = closing(after) + 1;
        if (isName(after)) {
            types[i] = true;  // T x
        } else if (kind(after) == Kind::S_L_PAREN && isName(closing(after) + 1)) {
            types[i] = true;  // T(...) x
        } else if (isCast(i - 1, after)) {
            types[i] = true;  // (T)x
        } else if (isTemplate && endsArgument(after)) {
            types[i] = true;  // A<B<T>>
        }
    }
}

}  // namespace P4::P4Fmt
