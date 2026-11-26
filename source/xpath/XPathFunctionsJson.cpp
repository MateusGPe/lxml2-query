#include "xpath/detail/XPathFunctionsInternal.h"
#include "Helpers.h"

#include <charconv>
#include <fast_float/fast_float.h>
#include <jsoncons/json.hpp>
#include <sstream>

namespace lxml2::xpath::detail
{
// --- JSON (jsoncons) ---

XdmValue fnParseJson(const std::vector<XdmValue> &args, XPathContext &)
{
    if (args[0].empty()) return {};
    std::string input = requireSingleString(args[0]);

    std::string duplicates = "reject";
    bool hasEscape = false;
    bool escapeVal = false;
    bool hasFallback = false;
    if (args.size() > 1)
    {
        auto opts = requireMap(args[1]);
        if (auto dup = opts->get(XdmAtomicValue("duplicates")))
        {
            duplicates = requireSingleString(*dup);
            if (duplicates != "reject" && duplicates != "use-first" && duplicates != "use-last")
            {
                throw lxml2::XPathException("Invalid 'duplicates' option: " + duplicates, "FOJS0005");
            }
        }
        if (auto lib = opts->get(XdmAtomicValue("liberal")))
        {
            if (lib->size() != 1 || !lib->items()[0].isAtomic() || lib->items()[0].asAtomic().type() != AtomicType::Boolean)
            {
                throw lxml2::XPathException("Invalid 'liberal' option", "FOJS0005");
            }
        }
        if (auto esc = opts->get(XdmAtomicValue("escape")))
        {
            if (esc->size() != 1 || !esc->items()[0].isAtomic() || esc->items()[0].asAtomic().type() != AtomicType::Boolean)
            {
                throw lxml2::XPathException("Invalid 'escape' option", "FOJS0005");
            }
            hasEscape = true;
            escapeVal = esc->items()[0].asAtomic().asBoolean();
        }
        if (auto fb = opts->get(XdmAtomicValue("fallback")))
        {
            if (fb->size() != 1 || !fb->items()[0].isFunction())
            {
                throw lxml2::XPathException("Invalid 'fallback' option", "FOJS0005");
            }
            hasFallback = true;
        }
        if (hasEscape && escapeVal && hasFallback)
        {
            throw lxml2::XPathException("'escape' and 'fallback' options are mutually exclusive", "FOJS0005");
        }
    }

    try
    {
        struct XdmJsonBuilder : public jsoncons::default_json_visitor
        {
            enum class FrameKind { Object, Array };
            struct Frame
            {
                FrameKind kind;
                std::vector<XdmMap::Entry> entries;
                std::vector<XdmValue> members;
                std::string pendingKey;
            };
            std::string duplicates;
            std::vector<Frame> stack;
            XdmValue root;

            explicit XdmJsonBuilder(std::string dup) : duplicates(std::move(dup)) {}

            void emitValue(XdmValue v)
            {
                if (stack.empty())
                {
                    root = std::move(v);
                    return;
                }
                Frame &top = stack.back();
                if (top.kind == FrameKind::Array)
                {
                    top.members.push_back(std::move(v));
                }
                else
                {
                    XdmAtomicValue key(top.pendingKey);
                    auto it = std::find_if(top.entries.begin(), top.entries.end(), [&](const XdmMap::Entry &e) {
                        return e.first.sameKey(key);
                    });
                    if (it == top.entries.end())
                    {
                        top.entries.emplace_back(std::move(key), std::move(v));
                    }
                    else if (duplicates == "reject")
                    {
                        throw lxml2::XPathException("Duplicate JSON key: " + top.pendingKey, "FOJS0003");
                    }
                    else if (duplicates == "use-last")
                    {
                        it->second = std::move(v);
                    }
                }
            }

            bool visit_begin_object(jsoncons::semantic_tag, const jsoncons::ser_context &, std::error_code &) override
            {
                stack.push_back({FrameKind::Object, {}, {}, {}});
                return true;
            }
            bool visit_end_object(const jsoncons::ser_context &, std::error_code &) override
            {
                auto entries = std::move(stack.back().entries);
                stack.pop_back();
                emitValue(XdmValue(XdmItem(std::make_shared<const XdmMap>(std::move(entries)))));
                return true;
            }
            bool visit_begin_array(jsoncons::semantic_tag, const jsoncons::ser_context &, std::error_code &) override
            {
                stack.push_back({FrameKind::Array, {}, {}, {}});
                return true;
            }
            bool visit_end_array(const jsoncons::ser_context &, std::error_code &) override
            {
                auto members = std::move(stack.back().members);
                stack.pop_back();
                emitValue(XdmValue(XdmItem(std::make_shared<const XdmArray>(std::move(members)))));
                return true;
            }
            bool visit_key(const std::string_view &name, const jsoncons::ser_context &, std::error_code &) override
            {
                if (!stack.empty()) stack.back().pendingKey = std::string(name);
                return true;
            }
            bool visit_null(jsoncons::semantic_tag, const jsoncons::ser_context &, std::error_code &) override
            {
                emitValue(XdmValue{});
                return true;
            }
            bool visit_bool(bool value, jsoncons::semantic_tag, const jsoncons::ser_context &, std::error_code &) override
            {
                emitValue(XdmValue::fromBoolean(value));
                return true;
            }
            bool visit_string(const std::string_view &value, jsoncons::semantic_tag, const jsoncons::ser_context &, std::error_code &) override
            {
                emitValue(XdmValue::fromString(std::string(value)));
                return true;
            }
            bool visit_int64(int64_t value, jsoncons::semantic_tag, const jsoncons::ser_context &, std::error_code &) override
            {
                emitValue(XdmValue::fromDouble(static_cast<double>(value)));
                return true;
            }
            bool visit_uint64(uint64_t value, jsoncons::semantic_tag, const jsoncons::ser_context &, std::error_code &) override
            {
                emitValue(XdmValue::fromDouble(static_cast<double>(value)));
                return true;
            }
            bool visit_double(double value, jsoncons::semantic_tag, const jsoncons::ser_context &, std::error_code &) override
            {
                emitValue(XdmValue::fromDouble(value));
                return true;
            }
        } builder(duplicates);

        jsoncons::json_string_reader reader(input, builder);
        reader.read();
        return builder.root;
    }
    catch (const lxml2::XPathException &)
    {
        throw;
    }
    catch (const std::exception &e)
    {
        throw lxml2::XPathException(std::string("Invalid JSON: ") + e.what(), "FOJS0001");
    }
}

jsoncons::ojson xmlNodeToJson(xmlNodePtr node)
{
    if (!node || node->type != XML_ELEMENT_NODE)
    {
        throw lxml2::XPathException("Expected element node in fn:xml-to-json", "FOJS0006");
    }
    std::string_view local(reinterpret_cast<const char *>(node->name));
    auto getText = [node]() -> std::string {
        xmlChar *c = xmlNodeGetContent(node);
        std::string s = c ? reinterpret_cast<const char *>(c) : "";
        if (c) xmlFree(c);
        return s;
    };

    if (local == "null") return jsoncons::ojson::null();
    if (local == "string") return jsoncons::ojson(getText());
    if (local == "boolean")
    {
        std::string t = normalizeHtmlText(getText());
        if (t == "true" || t == "1") return jsoncons::ojson(true);
        if (t == "false" || t == "0") return jsoncons::ojson(false);
        throw lxml2::XPathException("Invalid boolean in fn:xml-to-json: " + t, "FOJS0006");
    }
    if (local == "number")
    {
        std::string t = normalizeHtmlText(getText());
        int64_t iv = 0;
        auto [iptr, iec] = std::from_chars(t.data(), t.data() + t.size(), iv);
        if (iec == std::errc{} && iptr == t.data() + t.size())
        {
            return jsoncons::ojson(iv);
        }
        double d = 0.0;
        auto [ptr, ec] = fast_float::from_chars(t.data(), t.data() + t.size(), d);
        if (ec != std::errc{} || ptr != t.data() + t.size() || !std::isfinite(d))
        {
            throw lxml2::XPathException("Invalid number in fn:xml-to-json: " + t, "FOJS0006");
        }
        return jsoncons::ojson(d);
    }
    if (local == "array")
    {
        jsoncons::ojson arr = jsoncons::ojson::make_array();
        for (xmlNodePtr ch = node->children; ch != nullptr; ch = ch->next)
        {
            if (ch->type == XML_ELEMENT_NODE) arr.push_back(xmlNodeToJson(ch));
        }
        return arr;
    }
    if (local == "map")
    {
        jsoncons::ojson obj = jsoncons::ojson::object();
        for (xmlNodePtr ch = node->children; ch != nullptr; ch = ch->next)
        {
            if (ch->type == XML_ELEMENT_NODE)
            {
                xmlChar *k = xmlGetProp(ch, reinterpret_cast<const xmlChar *>("key"));
                if (!k) throw lxml2::XPathException("Missing @key in fn:xml-to-json map entry", "FOJS0006");
                std::string keyStr(reinterpret_cast<const char *>(k));
                xmlFree(k);
                obj.insert_or_assign(std::move(keyStr), xmlNodeToJson(ch));
            }
        }
        return obj;
    }
    throw lxml2::XPathException("Unexpected element in fn:xml-to-json: " + std::string(local), "FOJS0006");
}

XdmValue fnXmlToJson(const std::vector<XdmValue> &args, XPathContext &)
{
    if (args[0].empty()) return {};
    bool indent = false;
    if (args.size() > 1)
    {
        auto opts = requireMap(args[1]);
        if (auto ind = opts->get(XdmAtomicValue("indent")))
        {
            if (ind->size() != 1 || !ind->items()[0].isAtomic() || ind->items()[0].asAtomic().type() != AtomicType::Boolean)
            {
                throw lxml2::XPathException("Invalid 'indent' option in fn:xml-to-json", "FOJS0005");
            }
            indent = ind->items()[0].asAtomic().asBoolean();
        }
    }
    NodeHandle n = requireSingleNode(args[0]);
    xmlNodePtr target = n.node;
    if (n.kind == NodeHandle::Kind::Document && target != nullptr)
    {
        target = xmlDocGetRootElement(reinterpret_cast<xmlDocPtr>(target));
    }
    jsoncons::ojson j = xmlNodeToJson(target);
    std::string out;
    j.dump(out, indent ? jsoncons::indenting::indent : jsoncons::indenting::no_indent);
    return XdmValue::fromString(std::move(out));
}


} // namespace lxml2::xpath::detail
