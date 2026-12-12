#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace lxq
{
enum class NodeType
{
	Element,
	Attribute,
	Text,
	CData,
	Comment,
	Document,
	HtmlDocument,
	DocumentType,
	ProcessingInstruction,
	Namespace,
	Unknown
};
} // namespace lxq

#if defined(LXQ_BACKEND_LEXBOR)
#include "backend/DomLexbor.h"
#elif defined(LXQ_BACKEND_BROWSER)
#include "backend/DomBrowser.h"
#else
#include "backend/DomLibXml2.h"
#endif

#ifndef LXQ_BACKEND_BROWSER
namespace lxq::dom
{

[[nodiscard]] inline std::optional<bool> liveChecked(NativeNodePtr /*node*/) noexcept
{
	return std::nullopt;
}

[[nodiscard]] inline std::optional<bool> liveSelected(NativeNodePtr /*node*/) noexcept
{
	return std::nullopt;
}

[[nodiscard]] inline std::optional<bool> liveIndeterminate(NativeNodePtr /*node*/) noexcept
{
	return std::nullopt;
}

[[nodiscard]] inline std::optional<bool> liveDisabled(NativeNodePtr /*node*/) noexcept
{
	return std::nullopt;
}

[[nodiscard]] inline std::optional<bool> liveReadOnly(NativeNodePtr /*node*/) noexcept
{
	return std::nullopt;
}

[[nodiscard]] inline std::optional<bool> liveHasValue(NativeNodePtr /*node*/) noexcept
{
	return std::nullopt;
}

[[nodiscard]] inline std::optional<bool> liveOpen(NativeNodePtr /*node*/) noexcept
{
	return std::nullopt;
}

[[nodiscard]] inline bool matchesDynamicPseudo(NativeNodePtr /*node*/, std::string_view /*pseudo*/) noexcept
{
	return false;
}

} // namespace lxq::dom
#endif
