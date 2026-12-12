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
