#pragma once

#include <string>
#include <string_view>
#include "Platform.h"
#include "Selector.h"
#include "Lexer.h"
#include "Exceptions.h"

class LXQ_API SelectorParser
{
public:
	static constexpr std::size_t MAX_SELECTOR_LENGTH = 2048;
	static constexpr std::size_t MAX_RECURSION_DEPTH = 64;
	static constexpr std::size_t MAX_REGEX_LENGTH = 512;

private:
	explicit SelectorParser(std::string_view input) noexcept : lx_(input), depth_(0) {}

	struct DepthGuard
	{
		std::size_t &depth;
		explicit DepthGuard(std::size_t &d, std::size_t offset) : depth(d)
		{
			if (++depth > MAX_RECURSION_DEPTH)
			{
				throw lxml2::ParseException("Maximum selector nesting depth exceeded", offset);
			}
		}
		~DepthGuard()
		{
			if (depth > 0)
			{
				--depth;
			}
		}
	};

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
	std::size_t depth_{0};
};