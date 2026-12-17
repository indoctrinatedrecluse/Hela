#include "syntax/hela_syntax.hpp"

#include <zep/buffer.h>
#include <zep/syntax_rainbow_brackets.h>
#include <zep/theme.h>

#include <algorithm>
#include <string>

namespace hela::syntax {

namespace {

Zep::NVec4f colorForClass(SyntaxClass cls) {
    switch (cls) {
    case SyntaxClass::Keyword:
        return Zep::NVec4f(0.498f, 0.784f, 0.973f, 1.0f); // #7FC8F8
    case SyntaxClass::Type:
        return Zep::NVec4f(0.914f, 0.706f, 0.298f, 1.0f); // #E9B44C
    case SyntaxClass::Function:
        return Zep::NVec4f(0.827f, 0.906f, 1.0f, 1.0f);  // #D3E7FF
    case SyntaxClass::String:
        return Zep::NVec4f(0.608f, 0.843f, 0.659f, 1.0f); // #9BD7A8
    case SyntaxClass::Number:
        return Zep::NVec4f(0.949f, 0.710f, 0.420f, 1.0f); // #F2B56B
    case SyntaxClass::Comment:
        return Zep::NVec4f(0.431f, 0.506f, 0.608f, 1.0f); // #6E819B, dim
    case SyntaxClass::Directive:
        return Zep::NVec4f(0.706f, 0.549f, 1.0f, 1.0f);  // #B48CFF
    case SyntaxClass::Decorator:
        return Zep::NVec4f(0.949f, 0.757f, 0.306f, 1.0f); // #F2C14E
    case SyntaxClass::Tag:
        return Zep::NVec4f(0.498f, 0.784f, 0.973f, 1.0f);
    case SyntaxClass::Attribute:
        return Zep::NVec4f(0.914f, 0.706f, 0.298f, 1.0f);
    case SyntaxClass::Builtin:
        return Zep::NVec4f(0.435f, 0.827f, 1.0f, 1.0f);  // #6FD3FF
    case SyntaxClass::Punctuation:
        return Zep::NVec4f(0.561f, 0.639f, 0.737f, 1.0f); // #8FA3BC
    case SyntaxClass::Bracket:
        return Zep::NVec4f(0.914f, 0.706f, 0.298f, 1.0f); // gold brackets
    default:
        return Zep::NVec4f(0.906f, 0.937f, 0.980f, 1.0f);
    }
}

} // namespace

namespace {

/// Helheim rainbow palette for nested bracket depth (cycled). Frost blue -> gold ->
/// ember -> verdant -> violet -> glacial cyan, echoing the theme's accent family.
Zep::NVec4f rainbowBracketColor(int depth) {
    static const Zep::NVec4f kPalette[] = {
        Zep::NVec4f(0.498f, 0.784f, 0.973f, 1.0f), // #7FC8F8 frost blue
        Zep::NVec4f(0.914f, 0.706f, 0.298f, 1.0f), // #E9B44C gold
        Zep::NVec4f(0.949f, 0.549f, 0.357f, 1.0f), // #F28C5B ember
        Zep::NVec4f(0.608f, 0.843f, 0.659f, 1.0f), // #9BD7A8 verdant
        Zep::NVec4f(0.706f, 0.549f, 1.000f, 1.0f), // #B48CFF violet
        Zep::NVec4f(0.435f, 0.827f, 1.000f, 1.0f), // #6FD3FF glacial cyan
    };
    constexpr int kCount = static_cast<int>(sizeof(kPalette) / sizeof(kPalette[0]));
    const int index = ((depth % kCount) + kCount) % kCount;
    return kPalette[index];
}

} // namespace

HelaSyntax::HelaSyntax(Zep::ZepBuffer& buffer, const SyntaxProfile& profile)
    : Zep::ZepSyntax(buffer, {}, {}, 0)
    , m_profile(&profile) {
    // Hela renders its own classification, but adopts Zep's rainbow-brackets adornment
    // for depth-colored matching brackets (consulted in GetSyntaxAt for Bracket runs).
    for (const auto& adorn : m_adornments) {
        m_rainbow = std::dynamic_pointer_cast<Zep::ZepSyntaxAdorn_RainbowBrackets>(adorn);
        if (m_rainbow) {
            break;
        }
    }
    if (!m_rainbow) {
        m_rainbow = std::make_shared<Zep::ZepSyntaxAdorn_RainbowBrackets>(*this, m_buffer);
        m_adornments.push_back(m_rainbow);
    }
}

void HelaSyntax::UpdateSyntax() {
    auto& working = m_buffer.GetWorkingBuffer();
    const std::string text(working.begin(), working.end());
    if (m_classes.size() != text.size()) {
        m_classes.assign(text.size(), SyntaxClass::Normal);
    } else {
        std::fill(m_classes.begin(), m_classes.end(), SyntaxClass::Normal);
    }
    if (m_profile) {
        const auto spans = lexSource(*m_profile, text);
        for (const auto& span : spans) {
            const size_t begin = std::min(span.start, text.size());
            const size_t end = std::min(span.end, text.size());
            for (size_t i = begin; i < end; ++i) {
                m_classes[i] = span.cls;
            }
        }
    }
    m_targetChar = 0;
    m_processedChar = text.empty() ? 0 : static_cast<long>(text.size() - 1);
}

Zep::SyntaxResult HelaSyntax::GetSyntaxAt(const Zep::GlyphIterator& index) const {
    Zep::SyntaxResult result;
    const long position = index.Index();
    if (position < 0 || static_cast<size_t>(position) >= m_classes.size()) {
        return result;
    }
    const SyntaxClass cls = m_classes[static_cast<size_t>(position)];
    if (cls == SyntaxClass::Normal) {
        result.foreground = Zep::ThemeColor::Normal;
        return result;
    }
    if (cls == SyntaxClass::Bracket && m_rainbow) {
        // Depth-colored rainbow brackets; a mismatched bracket is flagged in ember red.
        bool found = false;
        const auto adornResult = m_rainbow->GetSyntaxAt(index, found);
        if (found) {
            result.foreground = Zep::ThemeColor::Custom;
            result.background = Zep::ThemeColor::None;
            if (adornResult.background == Zep::ThemeColor::Error) {
                result.customForegroundColor = Zep::NVec4f(0.957f, 0.369f, 0.369f, 1.0f); // #F45E5E
            } else {
                const int depth = static_cast<int>(adornResult.foreground) -
                                  static_cast<int>(Zep::ThemeColor::UniqueColor0);
                result.customForegroundColor = rainbowBracketColor(depth);
            }
            return result;
        }
    }
    result.foreground = Zep::ThemeColor::Custom;
    result.customForegroundColor = colorForClass(cls);
    result.background = Zep::ThemeColor::None;
    return result;
}

std::shared_ptr<Zep::ZepSyntax> createHelaSyntax(Zep::ZepBuffer* buffer, const std::string& grammarId) {
    if (!buffer) {
        return nullptr;
    }
    const SyntaxProfile* profile = profileById(grammarId);
    if (!profile) {
        return nullptr;
    }
    return std::make_shared<HelaSyntax>(*buffer, *profile);
}

} // namespace hela::syntax
