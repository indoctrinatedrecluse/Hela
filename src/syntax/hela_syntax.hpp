#pragma once

#include "syntax/syntax_profiles.hpp"

#include <zep/syntax.h>

#include <memory>
#include <string>
#include <vector>

namespace Zep {
class ZepSyntaxAdorn_RainbowBrackets;
}

namespace hela::syntax {

/// Zep syntax engine driven by Hela's multi-language lexer and Helheim palette.
class HelaSyntax final : public Zep::ZepSyntax {
public:
    HelaSyntax(Zep::ZepBuffer& buffer, const SyntaxProfile& profile);

    void UpdateSyntax() override;
    Zep::SyntaxResult GetSyntaxAt(const Zep::GlyphIterator& index) const override;

private:
    const SyntaxProfile* m_profile = nullptr;
    std::vector<SyntaxClass> m_classes;
    /// Zep's rainbow-brackets adornment: colors matching brackets by nesting depth and
    /// flags mismatched ones. Kept from the base ZepSyntax and consulted for Bracket runs.
    std::shared_ptr<Zep::ZepSyntaxAdorn_RainbowBrackets> m_rainbow;
};

/// Creates a syntax object for a grammar id, or nullptr when no profile exists.
std::shared_ptr<Zep::ZepSyntax> createHelaSyntax(Zep::ZepBuffer* buffer, const std::string& grammarId);

} // namespace hela::syntax
