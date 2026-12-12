#include "lxml2-query.h"

#if defined(LXQ_BACKEND_BROWSER) && defined(__EMSCRIPTEN__)

#include <emscripten/bind.h>
#include <emscripten/val.h>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace lxq::browser::embind
{

namespace
{

template <typename T> std::string optToStringOrEmpty(const std::optional<T> &opt)
{
	return opt.has_value() ? *opt : std::string{};
}

emscripten::val makeJsArrayFromQueryResult(const QueryResult &qr);

class LxqNode
{
public:
	explicit LxqNode(Node node) : node_(node) {}

	[[nodiscard]] emscripten::val toJsVal() const { return node_.ToJsVal(); }
	[[nodiscard]] emscripten::val shadowRoot() const { return node_.ShadowRoot(); }
	[[nodiscard]] std::string text() const { return optToStringOrEmpty(node_.Text()); }
	[[nodiscard]] std::string tagName() const { return optToStringOrEmpty(node_.TagName()); }
	[[nodiscard]] std::string outerHtml() const { return optToStringOrEmpty(node_.OuterHtml()); }
	[[nodiscard]] std::string innerHtml() const { return optToStringOrEmpty(node_.InnerHtml()); }
	[[nodiscard]] bool hasAttribute(const std::string &name) const { return node_.HasAttribute(name); }
	[[nodiscard]] emscripten::val attribute(const std::string &name) const
	{
		auto val = node_.Attribute(name);
		return val.has_value() ? emscripten::val(*val) : emscripten::val::null();
	}
	[[nodiscard]] bool hasClass(const std::string &name) const { return node_.HasClass(name); }
	[[nodiscard]] bool matches(const std::string &selector) const { return node_.Matches(selector); }
	[[nodiscard]] emscripten::val find(const std::string &selector) const
	{
		return makeJsArrayFromQueryResult(node_.Find(selector));
	}
	[[nodiscard]] emscripten::val findFirst(const std::string &selector) const
	{
		auto hit = node_.FindFirst(selector);
		return hit.has_value() ? emscripten::val(LxqNode(*hit)) : emscripten::val::null();
	}
#ifdef LXQ_HAS_XPATH3
	[[nodiscard]] emscripten::val findXPath(const std::string &expr) const
	{
		return makeJsArrayFromQueryResult(node_.FindXPath(expr));
	}
#endif

private:
	Node node_;
};

emscripten::val makeJsArrayFromQueryResult(const QueryResult &qr)
{
	emscripten::val arr = emscripten::val::array();
	for (std::size_t i = 0; i < qr.size(); ++i)
	{
		if (auto n = qr.at(i); n.has_value())
		{
			arr.call<void>("push", LxqNode(*n));
		}
	}
	return arr;
}

BrowserAttachOptions parseAttachOptions(const emscripten::val &options)
{
	BrowserAttachOptions opts;
	if (options.isUndefined() || options.isNull())
	{
		return opts;
	}
	if (options.isTrue() || options.isFalse())
	{
		opts.observe_mutations = options.as<bool>();
		return opts;
	}
	auto readBool = [&](const char *key, bool fallback) -> bool
	{
		emscripten::val v = options[key];
		return (v.isUndefined() || v.isNull()) ? fallback : v.as<bool>();
	};
	opts.observe_mutations = readBool("observeMutations", opts.observe_mutations);
	opts.pierce_shadow_dom = readBool("pierceShadowDom", opts.pierce_shadow_dom);
	opts.auto_sync = readBool("autoSync", opts.auto_sync);
	opts.skip_script_style = readBool("skipScriptStyle", opts.skip_script_style);
	opts.skip_svg = readBool("skipSvg", opts.skip_svg);
	opts.skip_whitespace_text = readBool("skipWhitespaceText", opts.skip_whitespace_text);
	return opts;
}

class LxqDocument
{
public:
	LxqDocument() : doc_(std::make_shared<Document>()) {}
	explicit LxqDocument(Document doc) : doc_(std::make_shared<Document>(std::move(doc))) {}

	[[nodiscard]] static LxqDocument attach(emscripten::val domNode, emscripten::val options)
	{
		return LxqDocument(Document::fromBrowserDom(domNode, parseAttachOptions(options)));
	}

	[[nodiscard]] static LxqDocument parseHtml(const std::string &html)
	{
		Document doc;
		doc.parseMemory(html);
		return LxqDocument(std::move(doc));
	}

	[[nodiscard]] static LxqDocument parseXml(const std::string &xml)
	{
		Document doc;
		doc.parseXmlMemory(xml);
		return LxqDocument(std::move(doc));
	}

	[[nodiscard]] bool isValid() const noexcept { return doc_ && doc_->isValid(); }
	[[nodiscard]] bool isHtml() const noexcept { return doc_ && doc_->isHtml(); }
	[[nodiscard]] bool isStale() const noexcept { return doc_ && doc_->isStale(); }
	bool sync() { return doc_ && doc_->sync(); }
	bool syncIfStale() { return doc_ && doc_->syncIfStale(); }
	void setAutoSync(bool enabled) noexcept
	{
		if (doc_)
		{
			doc_->setAutoSync(enabled);
		}
	}
	[[nodiscard]] bool autoSync() const noexcept { return doc_ && doc_->autoSync(); }
	[[nodiscard]] emscripten::val toJsVal() const { return doc_ ? doc_->toJsVal() : emscripten::val::null(); }
	[[nodiscard]] emscripten::val root() const
	{
		if (!doc_)
		{
			return emscripten::val::null();
		}
		auto r = doc_->root();
		return r.has_value() ? emscripten::val(LxqNode(*r)) : emscripten::val::null();
	}

	[[nodiscard]] emscripten::val find(const std::string &selector) const
	{
		return doc_ ? makeJsArrayFromQueryResult(doc_->Find(selector)) : emscripten::val::array();
	}

	[[nodiscard]] emscripten::val findFirst(const std::string &selector) const
	{
		if (!doc_)
		{
			return emscripten::val::null();
		}
		auto hit = doc_->FindFirst(selector);
		return hit.has_value() ? emscripten::val(LxqNode(*hit)) : emscripten::val::null();
	}

#ifdef LXQ_HAS_XPATH3
	[[nodiscard]] emscripten::val findXPath(const std::string &expr) const
	{
		return doc_ ? makeJsArrayFromQueryResult(doc_->FindXPath(expr)) : emscripten::val::array();
	}

	[[nodiscard]] std::string evaluateXPathString(const std::string &expr) const
	{
		return doc_ ? doc_->EvaluateXPath(expr).stringValue() : std::string{};
	}
#endif

private:
	std::shared_ptr<Document> doc_;
};

} // namespace

} // namespace lxq::browser::embind

EMSCRIPTEN_BINDINGS(lxq_browser)
{
	using lxq::browser::embind::LxqDocument;
	using lxq::browser::embind::LxqNode;

	emscripten::class_<LxqNode>("LxqNode")
	    .function("toJsVal", &LxqNode::toJsVal)
	    .function("shadowRoot", &LxqNode::shadowRoot)
	    .function("text", &LxqNode::text)
	    .function("tagName", &LxqNode::tagName)
	    .function("outerHtml", &LxqNode::outerHtml)
	    .function("innerHtml", &LxqNode::innerHtml)
	    .function("hasAttribute", &LxqNode::hasAttribute)
	    .function("attribute", &LxqNode::attribute)
	    .function("hasClass", &LxqNode::hasClass)
	    .function("matches", &LxqNode::matches)
	    .function("find", &LxqNode::find)
#ifdef LXQ_HAS_XPATH3
	    .function("findXPath", &LxqNode::findXPath)
#endif
	    .function("findFirst", &LxqNode::findFirst);

	emscripten::class_<LxqDocument>("LxqDocument")
	    .class_function("attach", &LxqDocument::attach)
	    .class_function("parseHtml", &LxqDocument::parseHtml)
	    .class_function("parseXml", &LxqDocument::parseXml)
	    .function("isValid", &LxqDocument::isValid)
	    .function("isHtml", &LxqDocument::isHtml)
	    .function("isStale", &LxqDocument::isStale)
	    .function("sync", &LxqDocument::sync)
	    .function("syncIfStale", &LxqDocument::syncIfStale)
	    .function("setAutoSync", &LxqDocument::setAutoSync)
	    .function("autoSync", &LxqDocument::autoSync)
	    .function("toJsVal", &LxqDocument::toJsVal)
	    .function("root", &LxqDocument::root)
	    .function("find", &LxqDocument::find)
#ifdef LXQ_HAS_XPATH3
	    .function("findXPath", &LxqDocument::findXPath)
	    .function("evaluateXPathString", &LxqDocument::evaluateXPathString)
#endif
	    .function("findFirst", &LxqDocument::findFirst);
}

#endif
