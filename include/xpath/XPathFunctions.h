#pragma once

#include "Platform.h"
#include "xpath/XPathTypes.h"

#include <cstddef>
#include <memory>
#include <string_view>

namespace lxml2::xpath
{

class XPathContext;

/**
 * Looks up a built-in XPath 3.1 function (fn:*, map:*, array:*, xs:*).
 * Returns nullptr if no built-in matches (name, arity).
 */
[[nodiscard]] LXQ_API std::shared_ptr<const XdmFunction> findBuiltinFunction(
    std::string_view name,
    std::size_t arity);

} // namespace lxml2::xpath
