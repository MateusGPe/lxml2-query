#include "css/AttributeSelector.h"
#include "RegexEngine.h"
#include "Node.h"
#include "Exceptions.h"
#ifdef LXQ_CSS_USE_RE2
#include <re2/re2.h>
#endif
#include <iomanip>
#include <sstream>

AttributeSelector::AttributeSelector(Operator _operator, std::string_view key, std::string_view value, bool sensitive)
    : AttributeSelector(_operator, key, value, sensitive, NsMode::None, "")
{
}

AttributeSelector::AttributeSelector(Operator _operator, std::string_view key, std::string_view value, bool sensitive, NsMode nsMode, std::string_view nsPrefix)
    : key_(toLower(key)),
      value_(sensitive ? toLower(value) : std::string(value)),
      operator_(_operator),
      icase_(sensitive),
      nsMode_(nsMode),
      nsPrefix_(nsPrefix)
{
    if (operator_ == Operator::Regex)
    {
        regex_ = lxml2::css::compileRegex(value, icase_);
    }
}

#ifdef LXQ_CSS_USE_RE2
AttributeSelector::~AttributeSelector() = default;
#endif

bool AttributeSelector::matches(xmlNodePtr node) const
{
    if (!node || node->type != XML_ELEMENT_NODE)
    {
        return false;
    }

    xmlAttr *attr = node->properties;

    while (attr && attr->name)
    {
        bool nsMatch = true;
        if (nsMode_ == NsMode::None)
        {
            nsMatch = (attr->ns == nullptr);
        }
        else if (nsMode_ == NsMode::Prefix)
        {
            nsMatch = (attr->ns != nullptr && attr->ns->prefix != nullptr &&
                       std::string_view(reinterpret_cast<const char *>(attr->ns->prefix)) == nsPrefix_);
        }

        if (!nsMatch || key_ != toLower(normalizeHtmlText(reinterpret_cast<const char *>(attr->name))))
        {
            attr = attr->next;
            continue;
        }

        if (operator_ == Operator::Exists)
        {
            return true;
        }

        std::string value(GetPropNodeValue(node->doc, attr->children));

        if (icase_ && operator_ != Operator::Regex)
        {
            value = toLower(value);
        }

        const std::string_view sv(value);
        const std::string_view target(value_);

        bool matched = false;
        switch (operator_)
        {
        case Operator::Equals:
            matched = (target == sv);
            break;
        case Operator::Includes:
            matched = Includes(sv, target);
            break;
        case Operator::DashMatch:
            if (target == sv)
            {
                matched = true;
            }
            else if (sv.size() > target.size())
            {
                matched = (sv.substr(0, target.size()) == target && sv[target.size()] == '-');
            }
            break;
        case Operator::Prefix:
            matched = (sv.size() >= target.size() && sv.substr(0, target.size()) == target);
            break;
        case Operator::Suffix:
            matched = (sv.size() >= target.size() && sv.substr(sv.size() - target.size()) == target);
            break;
        case Operator::SubString:
            matched = (sv.find(target) != std::string_view::npos);
            break;
        case Operator::Regex:
            matched = lxml2::css::matchOptionalRegex(regex_, sv);
            break;
        default:
            matched = false;
            break;
        }
        if (matched)
        {
            return true;
        }
        attr = attr->next;
    }
    return false;
}

std::string AttributeSelector::toString() const
{
    std::stringstream ss;

    ss << "[";
    if (nsMode_ == NsMode::Any)
    {
        ss << "*|";
    }
    else if (nsMode_ == NsMode::Prefix)
    {
        ss << nsPrefix_ << "|";
    }
    ss << key_;
    switch (operator_)
    {
    case Operator::Exists:
        return ss.str() + "]";
    case Operator::Equals:
        if (key_ == "id" && !icase_ && nsMode_ == NsMode::None)
        {
            return "#" + value_;
        }
        ss << "=";
        break;
    case Operator::Includes:
        if (key_ == "class" && !icase_ && nsMode_ == NsMode::None)
        {
            return "." + value_;
        }
        ss << "~=";
        break;
    case Operator::DashMatch:
        ss << "|=";
        break;
    case Operator::Prefix:
        ss << "^=";
        break;
    case Operator::Suffix:
        ss << "$=";
        break;
    case Operator::SubString:
        ss << "*=";
        break;
    case Operator::Regex:
        ss << "#=";
        break;
    default:
        break;
    }
    ss << std::quoted(value_);
    if (icase_)
    {
        ss << " i";
    }
    return ss.str() + "]";
}
