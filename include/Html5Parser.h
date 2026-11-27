#pragma once

#ifdef LXQ_HAS_HTML5
#include <libxml/tree.h>
#include <string_view>

namespace lxml2
{
/**
 * @brief Parse an HTML5 byte buffer with lexbor and convert it to a libxml2 xmlDocPtr.
 * @return Owned xmlDocPtr (XML_HTML_DOCUMENT_NODE), or nullptr on empty/invalid input.
 */
xmlDocPtr parseHtml5MemoryToXmlDoc(std::string_view input);

/**
 * @brief Read and parse an HTML5 file with lexbor and convert it to a libxml2 xmlDocPtr.
 * @return Owned xmlDocPtr (XML_HTML_DOCUMENT_NODE), or nullptr on I/O or parse failure.
 */
xmlDocPtr parseHtml5FileToXmlDoc(std::string_view filename);
} // namespace lxml2
#endif
