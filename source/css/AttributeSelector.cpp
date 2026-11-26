#include "css/AttributeSelector.h"
#include "Node.h"
#include "Exceptions.h"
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
        if (value.length() > 512)
        {
            throw lxml2::InvalidSelectorException("Regex pattern exceeds maximum allowed length of 512 characters");
        }
        try
        {
            auto flags = std::regex::ECMAScript;
            if (icase_)
            {
                flags |= std::regex::icase;
            }
            regex_ = std::regex(std::string(value), flags);
        }
        catch (const std::regex_error &e)
        {
            throw lxml2::InvalidSelectorException(std::string("Invalid regular expression '") + std::string(value) + "': " + e.what());
        }
    }
}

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

        switch (operator_)
        {
        case Operator::Exists:
            return true;
        case Operator::Equals:
            return value_ == value;
        case Operator::Includes:
            return Includes(value, value_);
        case Operator::DashMatch:
            if (value_ == value)
            {
                return true;
            }
            if (value.size() < value_.size())
            {
                return false;
            }
            return value.substr(0, value_.size()) == value_ && value[value_.size()] == '-';
        case Operator::Prefix:
            return value.size() >= value_.size() && value.substr(0, value_.size()) == value_;
        case Operator::Suffix:
            return value.size() >= value_.size() && value.substr(value.size() - value_.size()) == value_;
        case Operator::SubString:
            return value.find(value_) != std::string::npos;
        case Operator::Regex:
            if (regex_.has_value())
            {
                return std::regex_search(value, *regex_);
            }
            return false;
        default:
            return false;
        }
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
        if (key_ == "id")
        {
            return "#" + value_;
        }
        ss << "=";
        break;
    case Operator::Includes:
        if (key_ == "class")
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
