#pragma once

#include <optional>
#include <string_view>

namespace hela::search {

/// Computes a fuzzy subsequence match score for `query` against `candidate`.
/// Returns std::nullopt if `query` is not a case-insensitive subsequence of `candidate`.
std::optional<int> fuzzyScore(std::string_view query, std::string_view candidate);

} // namespace hela::search
