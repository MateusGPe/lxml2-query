#pragma once

#include <string>
#include <string_view>
#include "Platform.h"
#include "Selector.h"
#include "Lexer.h"
#include "Exceptions.h"

class LXQ_API SelectorParser
{
private:
	explicit SelectorParser(std::string_view input) noexcept : lx_(input) {}

public:
	virtual ~SelectorParser() = default;

	[[nodiscard]] static SelectorPtr Create(std::string_view);

protected:
	[[nodiscard]] SelectorPtr ParseSelectorGroup();
	[[nodiscard]] SelectorPtr ParseSelector();
	[[nodiscard]] SelectorPtr ParseSimpleSelectorSequence();

	void ParseNth(int &a, int &b);

	[[nodiscard]] SelectorPtr ParsePseudoclassSelector();
	[[nodiscard]] SelectorPtr ParseAttributeSelector();
	[[nodiscard]] SelectorPtr ParseClassSelector();
	[[nodiscard]] SelectorPtr ParseIdSelector();
	[[nodiscard]] SelectorPtr ParseTypeSelector();

protected:
	SelectorLexer lx_;
};