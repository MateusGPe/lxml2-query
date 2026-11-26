#pragma once

#include <string>
#include <string_view>
#include "../Platform.h"
#include "Selector.h"
#include "Lexer.h"
#include "../Exceptions.h"
#include "../Helpers.h"

class LXQ_API SelectorParser
{
public:
	static constexpr std::size_t MAX_SELECTOR_LENGTH = 2048;
	static constexpr std::size_t MAX_RECURSION_DEPTH = 64;
	static constexpr std::size_t MAX_REGEX_LENGTH = 512;

private:
	explicit SelectorParser(std::string_view input, std::size_t initialDepth = 0) noexcept : lx_(input), depth_(initialDepth) {}

	struct DepthGuard : lxml2::DepthGuard
	{
		explicit DepthGuard(std::size_t &d, std::size_t offset)
			: lxml2::DepthGuard(d, MAX_RECURSION_DEPTH, "Maximum selector nesting depth exceeded", offset) {}
	};

public:
	virtual ~SelectorParser() = default;

	[[nodiscard]] static SelectorPtr Create(std::string_view);

protected:
	[[nodiscard]] SelectorPtr ParseSelectorGroup();
	[[nodiscard]] SelectorPtr ParseSelector();
	[[nodiscard]] SelectorPtr ParseSelectorChain(SelectorPtr selector);
	[[nodiscard]] SelectorPtr ParseSimpleSelectorSequence();
	[[nodiscard]] std::string_view ReadParenthesizedContent();
	[[nodiscard]] SelectorPtr ParseForgivingSelectorList();
	[[nodiscard]] SelectorPtr ParseRelativeSelectorList();

	void ParseNth(int &a, int &b);

	[[nodiscard]] SelectorPtr ParsePseudoclassSelector();
	[[nodiscard]] SelectorPtr ParseAttributeSelector();
	[[nodiscard]] SelectorPtr ParseClassSelector();
	[[nodiscard]] SelectorPtr ParseIdSelector();
	[[nodiscard]] SelectorPtr ParseTypeSelector();

protected:
	SelectorLexer lx_;
	std::size_t depth_{0};
};