#include "lxml2-query.h"

#include <chrono>
#include <emscripten/bind.h>
#include <emscripten/val.h>
#include <sstream>
#include <string>

namespace
{

emscripten::val runLiveDomSuite(emscripten::val rootEl, emscripten::val shadowHost, emscripten::val benchRoot)
{
	emscripten::val res = emscripten::val::object();
	res.set("ok", false);

	auto fail = [&](const std::string &msg)
	{
		res.set("error", msg);
		return res;
	};

	// 1. Attach live document & verify CSS + extended CSS (:contains, :has)
	Document doc = Document::fromBrowserDom(emscripten::val::global("document"), true);
	if (!doc.isValid() || !doc.isHtml())
	{
		return fail("fromBrowserDom(document) invalid");
	}
	if (doc.isStale())
	{
		return fail("doc should not be stale immediately after attach");
	}

	auto activeLinks = doc.Find("nav#main-nav ul > li[data-active='true'] > a");
	if (activeLinks.size() != 1u)
	{
		return fail("CSS query expected 1 active link, got " + std::to_string(activeLinks.size()));
	}
	auto hasLink = doc.Find("li:has(a[href='/about'])");
	if (hasLink.size() != 1u)
	{
		return fail("CSS :has() expected 1 match");
	}
	auto containsLink = doc.Find("a:contains('About')");
	if (containsLink.size() != 1u || containsLink.at(0)->Attribute("href") != "/about")
	{
		return fail("CSS :contains() mismatch");
	}

	// 2. O(1) live JS handle round-trip
	emscripten::val cppJsNode = lxq::browser::getNodeVal(activeLinks.at(0)->getRaw());
	emscripten::val expectedJsNode =
	    rootEl.call<emscripten::val>("querySelector", std::string("li[data-active='true'] > a"));
	if (!cppJsNode.strictlyEquals(expectedJsNode))
	{
		return fail("getNodeVal() strict equality failed");
	}

	// 3. XPath 3.1 on live DOM + SVG namespace
	auto xpLinks = doc.FindXPath("//li[@data-active='true']/a");
	if (xpLinks.size() != 1u || xpLinks.at(0)->Text() != "Home")
	{
		return fail("XPath //li[@data-active='true']/a failed");
	}
	auto countVal = doc.EvaluateXPath("count(//nav[@id='main-nav']//li)");
	if (countVal.stringValue() != "2")
	{
		return fail("XPath count() expected 2, got " + countVal.stringValue());
	}
	auto joined = doc.EvaluateXPath("string-join(//nav[@id='main-nav']//li/a, '|')");
	if (joined.stringValue() != "Home|About")
	{
		return fail("XPath string-join() expected Home|About, got " + joined.stringValue());
	}
	auto svgCircle = doc.FindXPath("//*[local-name()='circle' and @r='15']");
	if (svgCircle.size() != 1u || svgCircle.at(0)->NamespaceUri() != "http://www.w3.org/2000/svg")
	{
		return fail("XPath SVG namespace query failed");
	}

	// 4. ShadowRoot attach + Node::ShadowRoot() + Node::ToJsVal() + pierced attach
	emscripten::val shadowRoot = shadowHost["shadowRoot"];
	Document shadowDoc = Document::fromBrowserDom(shadowRoot, false);
	if (!shadowDoc.isValid())
	{
		return fail("ShadowRoot attach failed");
	}
	auto shadowHit = shadowDoc.FindFirst("span.shadow-label");
	if (!shadowHit.has_value() || shadowHit->Text() != "Shadow Hello")
	{
		return fail("ShadowRoot query failed");
	}
	auto hostNode = doc.FindFirst("#shadow-host");
	if (!hostNode.has_value() || !hostNode->ShadowRoot().strictlyEquals(shadowRoot) ||
	    !hostNode->ToJsVal().strictlyEquals(shadowHost))
	{
		return fail("Node::ShadowRoot() / Node::ToJsVal() mismatch");
	}
	{
		lxq::browser::BrowserAttachOptions opts;
		opts.observe_mutations = true;
		opts.pierce_shadow_dom = true;
		opts.auto_sync = true;
		Document piercedDoc = Document::fromBrowserDom(emscripten::val::global("document"), opts);
		auto piercedHit = piercedDoc.FindFirst("#shadow-host > span.shadow-label");
		if (!piercedHit.has_value() || piercedHit->Text() != "Shadow Hello")
		{
			return fail("Pierced ShadowRoot query failed");
		}
	}

	// 4b. Live form properties & dynamic UI pseudo-classes
	if (doc.Find("#live-cb:checked").size() != 1u || doc.Find("#live-cb:indeterminate").size() != 1u)
	{
		return fail("Live checkbox :checked / :indeterminate failed");
	}
	if (doc.Find("#opt-b:checked").size() != 1u || doc.Find("#opt-a:checked").size() != 0u)
	{
		return fail("Live option :checked failed");
	}
	if (doc.Find("#fs-input:disabled").size() != 1u || doc.Find("#live-details:open").size() != 1u)
	{
		return fail("Live fieldset :disabled or details :open failed");
	}
	if (doc.Find("#live-text:placeholder-shown").size() != 1u || doc.Find("#live-text:invalid").size() != 1u)
	{
		return fail("Live :placeholder-shown / :invalid failed");
	}
	if (doc.Find("#live-text:focus").size() != 1u || doc.Find("#live-form:focus-within").size() != 1u)
	{
		return fail("Live :focus / :focus-within failed");
	}

	// 4c. Same-turn MutationObserver takeRecords() + autoSync
	{
		lxq::browser::BrowserAttachOptions opts;
		opts.observe_mutations = true;
		opts.auto_sync = true;
		Document sameTurnDoc = Document::fromBrowserDom(rootEl, opts);
		emscripten::val tempSpan =
		    emscripten::val::global("document").call<emscripten::val>("createElement", std::string("span"));
		tempSpan.set("className", std::string("same-turn-added"));
		tempSpan.set("textContent", std::string("Immediate"));
		rootEl.call<void>("appendChild", tempSpan);
		if (!sameTurnDoc.isStale())
		{
			return fail("isStale() should detect same-turn mutation via takeRecords()");
		}
		auto immediateHit = sameTurnDoc.FindFirst("span.same-turn-added");
		if (!immediateHit.has_value() || immediateHit->Text() != "Immediate" || sameTurnDoc.isStale())
		{
			return fail("autoSync failed on same-turn mutation");
		}
		rootEl.call<void>("removeChild", tempSpan);
	}

	// 5. DOMParser parseMemory & parseXmlMemory
	Document parsedHtml;
	if (!parsedHtml.parseMemory("<div class='box'><span>Parsed</span></div>"))
	{
		return fail("parseMemory failed");
	}
	if (parsedHtml.FindFirst(".box > span")->Text() != "Parsed")
	{
		return fail("parseMemory query mismatch");
	}

	Document parsedXml;
	if (!parsedXml.parseXmlMemory("<catalog><item id='99'>Widget</item></catalog>") || parsedXml.isHtml())
	{
		return fail("parseXmlMemory failed");
	}
	if (parsedXml.FindXPath("//item[@id='99']").at(0)->Text() != "Widget")
	{
		return fail("parseXmlMemory XPath mismatch");
	}

	// 6. Benchmark 2,000-node attach + CSS + XPath
	const auto t0 = std::chrono::steady_clock::now();
	Document benchDoc = Document::fromBrowserDom(benchRoot, false);
	const auto t1 = std::chrono::steady_clock::now();
	auto cssHits = benchDoc.Find("div.row[data-even='true'] > span.val");
	const auto t2 = std::chrono::steady_clock::now();
	auto xpHits = benchDoc.FindXPath("//div[@data-even='true']/span[@class='val']");
	const auto t3 = std::chrono::steady_clock::now();

	if (cssHits.size() != 1000u || xpHits.size() != 1000u)
	{
		return fail("Benchmark expected 1000 hits, got CSS=" + std::to_string(cssHits.size()) +
		            " XP=" + std::to_string(xpHits.size()));
	}

	const double packMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
	const double cssMs = std::chrono::duration<double, std::milli>(t2 - t1).count();
	const double xpMs = std::chrono::duration<double, std::milli>(t3 - t2).count();
	res.set("packMs", packMs);
	res.set("cssMs", cssMs);
	res.set("xpMs", xpMs);

	// 7. Attach a doc for MutationObserver test (returned via global handle for async microtask test)
	auto *obsDoc = new Document(Document::fromBrowserDom(rootEl, true));
	res.set("obsDocPtr", reinterpret_cast<uintptr_t>(obsDoc));
	res.set("ok", true);
	return res;
}

emscripten::val checkMutationAndSync(uintptr_t ptr)
{
	emscripten::val res = emscripten::val::object();
	auto *doc = reinterpret_cast<Document *>(ptr);
	if (doc == nullptr)
	{
		res.set("ok", false);
		res.set("error", "null doc ptr");
		return res;
	}
	const bool staleBefore = doc->isStale();
	const bool synced = doc->syncIfStale();
	const bool staleAfter = doc->isStale();
	auto added = doc->FindFirst("li.dynamically-added");
	const bool foundNew = added.has_value() && added->Text() == "Dynamic Item";
	delete doc;

	res.set("staleBefore", staleBefore);
	res.set("synced", synced);
	res.set("staleAfter", staleAfter);
	res.set("foundNew", foundNew);
	res.set("ok", staleBefore && synced && !staleAfter && foundNew);
	return res;
}

} // namespace

EMSCRIPTEN_BINDINGS(lxq_browser_e2e)
{
	emscripten::function("runLiveDomSuite", &runLiveDomSuite);
	emscripten::function("checkMutationAndSync", &checkMutationAndSync);
}
