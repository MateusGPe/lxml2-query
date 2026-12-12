#pragma once

#include "../include/lxml2-query.h"
#include <regex>
#include <random>
// #include <sstream>

/* std::string generateRandomSelector()
{
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> dist(0, 99);

    std::vector<std::string> types = {"div", "span", "p", "a", "button", "input", "ul", "li", "article", "section"};
    std::vector<std::string> ids = {"#main", "#header", "#content", "#sidebar", "#footer"};
    std::vector<std::string> classes = {".text", ".button", ".link", ".item", ".container", ".highlight", ".error"};
    std::vector<std::string> attributes = {"[data-value=\"123\"]", "[href=\"#\"]", "[type=\"text\"]", "[disabled]", "[data-index]", "[lang=\"en\"]"};
    std::vector<std::string> pseudoClasses = {":contains(a10)", ":first-child()", ":last-child", ":nth-child(3n+1)", ":not(.hidden)", ":empty"};
    std::vector<std::string> combinators = {"  ", " > ", " + ", " ~ ", ", "};

    std::stringstream selector;

    // Type selector (optional)
    if (dist(gen) % 3 != 0)
    { // 2/3 probability
        selector << types[dist(gen) % types.size()];
    }

    // ID selector (optional)
    if (dist(gen) % 4 == 0)
    {
        selector << ids[dist(gen) % ids.size()];
    }

    // Class selectors (optional, multiple)
    int numClasses = dist(gen) % 5; // 0, 1, or 2 classes
    for (int i = 0; i < numClasses; ++i)
    {
        if (dist(gen) % 2 == 0)
        {
            selector << classes[dist(gen) % classes.size()];
        }
    }

    // Attribute selectors (optional, multiple)
    int numAttributes = dist(gen) % 10; // 0 or 1 attribute
    for (int i = 0; i < numAttributes; ++i)
    {
        if (dist(gen) % 2 == 0)
        {
            selector << attributes[dist(gen) % attributes.size()];
        }
    }

    // Pseudo-classes (optional, multiple)
    int numPseudoClasses = dist(gen) % 2; // 0 or 1 pseudo-class
    for (int i = 0; i < numPseudoClasses; ++i)
    {
        if (dist(gen) % 2 == 0)
        {
            selector << pseudoClasses[dist(gen) % pseudoClasses.size()];
        }
    }

    // Combinator and another selector (optional)
    if (dist(gen) % 3 == 0 && !selector.str().empty())
    {
        selector << combinators[dist(gen) % combinators.size()] << generateRandomSelector(); // Recursive call
    }

    if (selector.str().empty())
    {
        return generateRandomSelector();
    }

    return selector.str();
} */

static inline std::string generateRandomSelector()
{
    static std::random_device rd;
    static std::mt19937 gen(rd());
	static std::uniform_int_distribution<std::size_t> dist(0, 99);

	static const std::vector<std::string> types = {"div",  "span",    "p",       "a",      "button", "input", "ul",
	                                               "li",   "article", "section", "header", "footer", "nav",   "aside",
	                                               "main", "form",    "table",   "td",     "th"};
	static const std::vector<std::string> ids = {"#main", "#header", "#content", "#sidebar", "#footer",
	                                             "#nav",  "#search", "#submit",  "#form",    "#item"};
	static const std::vector<std::string> classes = {".text",      ".button", ".link",   ".item",   ".container",
	                                                 ".highlight", ".error",  ".active", ".hidden", ".selected",
	                                                 ".menu",      ".title",  ".image",  ".data",   ".field"};
	static const std::vector<std::string> attributes = {"[data-value=\"123\"]",
	                                                    "[href=\"#\"]",
	                                                    "[type=\"text\"]",
	                                                    "[disabled]",
	                                                    "[data-index]",
	                                                    "[lang=\"en\"s]",
	                                                    "[data-type=\"image\"]",
	                                                    "[aria-hidden=\"true\"]",
	                                                    "[data-status=\"success\"]",
	                                                    "[required]",
	                                                    "[data-id=\"abc\"s]",
	                                                    "[data-name=\"user\"]",
	                                                    "[data-count=\"10\"]",
	                                                    "[data-target=\"#target\"]",
	                                                    "[data-action=\"submit\"]",
	                                                    "[data-url=\"https://example.com\" s]"};
	static const std::vector<std::string> pseudoClasses = {
	    ":contains(a10)", ":first-child()", ":last-child",         ":nth-child(3n+1)",
	    ":not(.hidden)",  ":empty",         ":nth-of-type(2n-10)", ":only-child",
	    ":only-of-type",  ":first-of-type", ":last-of-type",       ":nth-last-child(6n+1)"};
	static const std::vector<std::string> combinators = {"  ", " > ", " + ", " ~ ", ", "};
	static const std::vector<std::string> attributeOperators = {"=", "~=", "|=", "^=", "$=", "*="};

	std::stringstream selector;

	if (dist(gen) % 3 != 0)
	{
		selector << types[dist(gen) % types.size()];
	}

	std::vector<std::string> selectors;

	if (dist(gen) % 4 == 0)
	{
		selectors.push_back(ids[dist(gen) % ids.size()]);
	}

	std::size_t numClasses = dist(gen) % 4;
	std::vector<std::string> shuffledClasses = classes;
	std::sample(classes.begin(), classes.end(), std::back_inserter(shuffledClasses), numClasses, gen);
	for (std::size_t i = 0; i < numClasses; ++i)
	{
		if (dist(gen) % 2 == 0)
		{
			selectors.push_back(shuffledClasses[i]);
		}
	}

	std::size_t numAttributes = dist(gen) % 3;
	std::vector<std::string> shuffledAttributes = attributes;
	std::sample(attributes.begin(), attributes.end(), std::back_inserter(shuffledAttributes), numAttributes, gen);
	for (std::size_t i = 0; i < numAttributes; ++i)
	{
		if (dist(gen) % 2 == 0)
		{
			std::string attr = shuffledAttributes[i];
			size_t equalPos = attr.find('=');
			if (equalPos != std::string::npos)
			{
				std::string operatorStr = attributeOperators[dist(gen) % attributeOperators.size()];
				if (operatorStr != "=")
				{
					attr.replace(equalPos, 1, operatorStr);
				}
			}
			selectors.push_back(attr);
		}
	}

	std::size_t numPseudoClasses = dist(gen) % 3;
	std::vector<std::string> shuffledPseudoClasses = pseudoClasses;
	std::sample(pseudoClasses.begin(), pseudoClasses.end(), std::back_inserter(shuffledPseudoClasses), numPseudoClasses,
	            gen);
	for (std::size_t i = 0; i < numPseudoClasses; ++i)
	{
		if (dist(gen) % 2 == 0)
		{
			selectors.push_back(shuffledPseudoClasses[i]);
		}
	}

	std::shuffle(selectors.begin(), selectors.end(), gen);
	for (const auto &sel : selectors)
	{
		selector << sel;
	}

	if (dist(gen) % 3 == 0 && !selector.str().empty())
	{
		selector << combinators[dist(gen) % combinators.size()] << generateRandomSelector();
	}

	if (selector.str().empty())
	{
		return generateRandomSelector();
	}

	return selector.str();
}
// #include <algorithm>

static inline std::string replaceString(std::string &str, const std::string &from, const std::string &to)
{
    size_t pos = 0;
    while ((pos = str.find(from, pos)) != std::string::npos)
    {
        str.replace(pos, from.size(), to);
        pos += to.size();
    }
    return str;
}

static inline std::string rewriteString(const std::string &input)
{
    static const std::regex pattern(R"(\[class~=([^\]]+)\])");
    std::smatch match;

    if (std::regex_search(input, match, pattern))
    {
        std::string result(input);
        replaceString(result, "[class~=" + match[1].str() + "]", "." + normalizeHtmlText(match[1].str()));
        return result;
    }
    return input;
}

static inline std::string stripSelector(const std::string &input)
{
    std::string result = rewriteString(toLower(normalizeHtmlText(input)));
    size_t pos = 0;

    while ((pos = result.find("()", pos)) != std::string::npos)
    {
        result.erase(pos, 2);
    }

    replaceString(result, "\\0000e9", "é");
    replaceString(result, "\\e9", "é");

    replaceString(result, "(0n+", "(");
    replaceString(result, "(odd)", "(2n+1)");
    replaceString(result, "(even)", "(2n)");

    result.erase(std::remove(result.begin(), result.end(), ' '), result.end());
    result.erase(std::remove(result.begin(), result.end(), '\\'), result.end());
    result.erase(std::remove(result.begin(), result.end(), '\''), result.end());
    result.erase(std::remove(result.begin(), result.end(), '"'), result.end());

    return result;
}

static inline std::string fmtSelector(const std::string &input)
{
    std::string result = normalizeHtmlText(input);

    size_t pos = 0;
    while ((pos = result.find("()", pos)) != std::string::npos)
    {
        result.erase(pos, 2);
    }
    result.erase(std::remove(result.begin(), result.end(), ' '), result.end());
    std::replace(result.begin(), result.end(), '\'', '\"');

    return result;
}

static inline lxq::NativeNodePtr createNode(const char *xml)
{
#ifdef LXQ_BACKEND_LIBXML2
    lxq::NativeDocPtr doc = xmlReadMemory(xml, static_cast<int>(std::strlen(xml)), "test.xml", nullptr, 0);
    if (!doc)
        return nullptr;
    lxq::NativeNodePtr root = xmlDocGetRootElement(doc);
    if (!root)
    {
        xmlFreeDoc(doc);
        return nullptr;
    }
    return root;
#else
    lxq::NativeDocPtr doc = lxq::dom::parseHtmlMemory(xml ? std::string_view(xml) : std::string_view{});
    if (!doc)
        return nullptr;
    lxq::NativeNodePtr html = lxq::dom::docRoot(doc);
    if (!html)
    {
        lxq::dom::freeDoc(doc);
        return nullptr;
    }
    if (xml != nullptr && std::string_view(xml).find("<html") != std::string_view::npos)
    {
        return html;
    }
    for (lxq::NativeNodePtr ch = lxq::dom::firstChild(html); ch != nullptr; ch = lxq::dom::nextSibling(ch))
    {
        if (lxq::dom::nodeType(ch) == lxq::NodeType::Element && lxq::dom::localName(ch) == "body")
        {
            for (lxq::NativeNodePtr bch = lxq::dom::firstChild(ch); bch != nullptr; bch = lxq::dom::nextSibling(bch))
            {
                if (lxq::dom::nodeType(bch) == lxq::NodeType::Element)
                {
                    return bch;
                }
            }
        }
    }
    return html;
#endif
}

static inline void freeNode(lxq::NativeNodePtr node)
{
    if (node)
    {
        lxq::dom::freeDoc(lxq::dom::ownerDoc(node));
    }
}

static inline std::string GetNodeId(lxq::NativeNodePtr current)
{
    return lxq::dom::getAttribute(current, "id").value_or("");
}

static inline lxq::NativeNodePtr GetElementById(lxq::NativeNodePtr node, std::string_view id)
{
    if (node == nullptr)
    {
        return nullptr;
    }

    std::vector<lxq::NativeNodePtr> stack;
    stack.reserve(128);
    stack.push_back(node);

    while (!stack.empty())
    {
        lxq::NativeNodePtr current = stack.back();
        stack.pop_back();

        if (lxq::dom::nodeType(current) == lxq::NodeType::Element)
        {
            if (GetNodeId(current) == id)
            {
                return current;
            }
            for (lxq::NativeNodePtr child = lxq::dom::firstChild(current); child != nullptr; child = lxq::dom::nextSibling(child))
            {
                if (lxq::dom::nodeType(child) == lxq::NodeType::Element)
                {
                    stack.push_back(child);
                }
            }
        }
    }
    return nullptr;
}

template <typename T>
static inline bool CompareVector(const std::vector<T> &vec1, const std::vector<T> &vec2)
{
    std::set<T> set1(vec1.begin(), vec1.end());
    std::set<T> set2(vec2.begin(), vec2.end());

    return set1 == set2;
}

static inline void printXmlNode(lxq::NativeNodePtr node, int indent = 0)
{
    if (node == nullptr)
    {
        return;
    }

    for (int i = 0; i < indent; ++i)
    {
        std::cout << "  ";
    }

    const lxq::NodeType t = lxq::dom::nodeType(node);
    if (t == lxq::NodeType::Element)
    {
        const std::string_view name = lxq::dom::localName(node);
        std::cout << "<" << name << ">";

        lxq::NativeDocPtr doc = lxq::dom::ownerDoc(node);
        for (lxq::NativeAttrPtr attr = lxq::dom::firstAttr(node); attr != nullptr; attr = lxq::dom::nextAttr(attr))
        {
            std::cout << " " << lxq::dom::attrLocalName(attr) << "=\"" << lxq::dom::attrValue(attr, doc) << "\"";
        }

        std::cout << std::endl;

        for (lxq::NativeNodePtr child = lxq::dom::firstChild(node); child != nullptr; child = lxq::dom::nextSibling(child))
        {
            printXmlNode(child, indent + 1);
        }

        for (int i = 0; i < indent; ++i)
        {
            std::cout << "  ";
        }
        std::cout << "</" << name << ">" << std::endl;
    }
    else if (t == lxq::NodeType::Text)
    {
        if (!lxq::dom::isBlankNode(node))
        {
            std::cout << lxq::dom::textData(node) << std::endl;
        }
    }
    else if (t == lxq::NodeType::Comment)
    {
        std::cout << "" << std::endl;
    }
    else if (t == lxq::NodeType::ProcessingInstruction)
    {
        std::cout << "<?" << lxq::dom::localName(node) << " " << lxq::dom::textData(node) << "?>" << std::endl;
    }
    else if (t == lxq::NodeType::CData)
    {
        std::cout << "<![CDATA[" << lxq::dom::textData(node) << "]]>" << std::endl;
    }
}
