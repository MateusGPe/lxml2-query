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

namespace detail
{
[[nodiscard]] inline bool asciiEqNoCase(std::string_view a, std::string_view b) noexcept
{
	if (a.size() != b.size())
	{
		return false;
	}
	for (size_t i = 0; i < a.size(); ++i)
	{
		unsigned char ca = static_cast<unsigned char>(a[i]);
		unsigned char cb = static_cast<unsigned char>(b[i]);
		if (ca >= 'A' && ca <= 'Z')
		{
			ca = static_cast<unsigned char>(ca + ('a' - 'A'));
		}
		if (cb >= 'A' && cb <= 'Z')
		{
			cb = static_cast<unsigned char>(cb + ('a' - 'A'));
		}
		if (ca != cb)
		{
			return false;
		}
	}
	return true;
}
} // namespace detail

[[nodiscard]] inline bool hasAttributeCaseAware(NativeNodePtr node, std::string_view key,
                                                bool caseInsensitiveName) noexcept
{
	if (node == nullptr || nodeType(node) != NodeType::Element || key.empty())
	{
		return false;
	}
	for (NativeAttrPtr a = firstAttr(node); a != nullptr; a = nextAttr(a))
	{
		const std::string_view aname = attrLocalName(a);
		if (caseInsensitiveName ? detail::asciiEqNoCase(aname, key) : (aname == key))
		{
			return true;
		}
	}
	return false;
}

[[nodiscard]] inline bool attrValueEquals(NativeNodePtr node, std::string_view key, std::string_view expected,
                                          bool caseInsensitiveName)
{
	if (node == nullptr || nodeType(node) != NodeType::Element || key.empty())
	{
		return false;
	}
	NativeDocPtr doc = ownerDoc(node);
	for (NativeAttrPtr a = firstAttr(node); a != nullptr; a = nextAttr(a))
	{
		const std::string_view aname = attrLocalName(a);
		if (caseInsensitiveName ? detail::asciiEqNoCase(aname, key) : (aname == key))
		{
			return attrValue(a, doc) == expected;
		}
	}
	return false;
}

[[nodiscard]] inline std::optional<int> compareDocumentOrderFast(NativeNodePtr /*a*/, NativeNodePtr /*b*/) noexcept
{
	return std::nullopt;
}

template <typename Fn> inline void forEachDescendant(NativeNodePtr origin, Fn &&fn)
{
	if (origin == nullptr)
	{
		return;
	}
	NativeNodePtr cur = firstChild(origin);
	while (cur != nullptr)
	{
		fn(cur);
		if (nodeType(cur) == NodeType::Element)
		{
			if (NativeNodePtr child = firstChild(cur))
			{
				cur = child;
				continue;
			}
		}
		while (cur != origin && cur != nullptr && nextSibling(cur) == nullptr)
		{
			cur = parent(cur);
		}
		if (cur == origin || cur == nullptr)
		{
			break;
		}
		cur = nextSibling(cur);
	}
}

} // namespace lxq::dom
#endif
