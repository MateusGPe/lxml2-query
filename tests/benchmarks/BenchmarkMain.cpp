#include "lxml2-query.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <string>
#include <string_view>
#include <vector>

namespace
{

template <typename T>
void doNotOptimize(const T &value)
{
	asm volatile("" : : "r,m"(value) : "memory");
}

std::string buildRealisticHtml(std::size_t sections, std::size_t itemsPerSection)
{
	std::string html;
	html.reserve(sections * itemsPerSection * 180 + 1024);
	html += "<!DOCTYPE html><html><head><title>Benchmark</title></head><body>";
	html += "<header id=\"top\"><nav><ul class=\"nav\">";
	for (std::size_t i = 0; i < 20; ++i)
	{
		html += "<li class=\"item";
		if (i == 0)
		{
			html += " active";
		}
		html += "\" data-active=\"";
		html += (i % 2 == 0) ? "true" : "false";
		html += "\"><a href=\"/nav/";
		html += std::to_string(i);
		html += "\">Nav ";
		html += std::to_string(i);
		html += "</a></li>";
	}
	html += "</ul></nav></header><main id=\"app\">";
	for (std::size_t s = 0; s < sections; ++s)
	{
		html += "<section class=\"section\" id=\"sec-";
		html += std::to_string(s);
		html += "\"><h2 class=\"title\">Section ";
		html += std::to_string(s);
		html += "</h2><div class=\"grid\">";
		for (std::size_t i = 0; i < itemsPerSection; ++i)
		{
			const std::size_t id = s * itemsPerSection + i;
			html += "<div class=\"card";
			if (i % 3 == 0)
			{
				html += " active";
			}
			if (i % 5 == 0)
			{
				html += " hidden";
			}
			html += "\" data-id=\"";
			html += std::to_string(id);
			html += "\"><p>Item description ";
			if (i % 4 == 0)
			{
				html += "with target keyword ";
			}
			html += "<span>detail</span></p><a href=\"/item/";
			html += std::to_string(id);
			html += "\" class=\"";
			html += (i % 2 == 0) ? "active" : "plain";
			html += "\">Link</a><span class=\"price\">";
			html += std::to_string((id % 50) + 1);
			html += ".5</span></div>";
		}
		html += "</div></section>";
	}
	html += "<footer id=\"bottom\"><p>End of document</p></footer></body></html>";
	return html;
}

struct BenchResult
{
	std::string name;
	double medianUs = 0.0;
	double minUs = 0.0;
	std::size_t lastResult = 0;
};

template <typename Fn>
BenchResult runBench(const std::string &name, std::size_t warmupIters, std::size_t samples, std::size_t innerIters, Fn &&fn)
{
	std::size_t last = 0;
	for (std::size_t w = 0; w < warmupIters; ++w)
	{
		last = fn();
		doNotOptimize(last);
	}

	std::vector<double> timesUs;
	timesUs.reserve(samples);
	for (std::size_t s = 0; s < samples; ++s)
	{
		const auto t0 = std::chrono::steady_clock::now();
		for (std::size_t i = 0; i < innerIters; ++i)
		{
			last = fn();
			doNotOptimize(last);
		}
		const auto t1 = std::chrono::steady_clock::now();
		const double elapsedUs =
			std::chrono::duration<double, std::micro>(t1 - t0).count() / static_cast<double>(innerIters);
		timesUs.push_back(elapsedUs);
	}

	std::sort(timesUs.begin(), timesUs.end());
	const double median = timesUs[timesUs.size() / 2];
	const double minVal = timesUs.front();
	return BenchResult{name, median, minVal, last};
}

void printResults(const std::vector<BenchResult> &results)
{
#ifdef LXQ_BACKEND_LEXBOR
	std::cout << "Backend: LEXBOR\n";
#else
	std::cout << "Backend: LIBXML2\n";
#endif
	std::cout << std::left << std::setw(44) << "Benchmark" << std::right << std::setw(14) << "Median (us)"
			  << std::setw(14) << "Min (us)" << std::setw(12) << "Count" << "\n";
	std::cout << std::string(84, '-') << "\n";
	for (const auto &r : results)
	{
		std::cout << std::left << std::setw(44) << r.name << std::right << std::fixed << std::setprecision(2)
				  << std::setw(14) << r.medianUs << std::setw(14) << r.minUs << std::setw(12) << r.lastResult << "\n";
	}
}

std::size_t countElementsRecursive(const Node &node)
{
	std::size_t count = node.IsElement() ? 1 : 0;
	node.ForEachChild([&](const Node &child) { count += countElementsRecursive(child); });
	return count;
}

} // namespace

int main()
{
	const std::string html = buildRealisticHtml(20, 30); // ~600 cards, ~4000+ nodes
	Document doc;
	if (!doc.parseMemory(html))
	{
		std::cerr << "Failed to parse benchmark HTML\n";
		return 1;
	}

	std::vector<BenchResult> results;

	results.push_back(runBench("DOM/parseMemory", 3, 9, 5, [&]() {
		Document d;
		d.parseMemory(html);
		return d.root().has_value() ? 1ULL : 0ULL;
	}));

	results.push_back(runBench("DOM/traverse_ForEachChild", 3, 9, 20, [&]() {
		auto root = doc.root();
		return root ? countElementsRecursive(*root) : 0ULL;
	}));

	results.push_back(runBench("DOM/OuterHtml_root", 3, 9, 5, [&]() {
		auto root = doc.root();
		if (!root)
		{
			return 0ULL;
		}
		auto out = root->OuterHtml();
		return out ? out->size() : 0ULL;
	}));

	// CSS selector parsing
	results.push_back(runBench("CSS/parse_complex", 10, 15, 200, [&]() {
		auto sel = SelectorParser::Create("section.section > div.grid > div.card.active[data-id=\"42\"] + div.card");
		return sel ? 1ULL : 0ULL;
	}));

	// CSS matching (end-to-end string API)
	results.push_back(runBench("CSS/Find_id", 5, 11, 50, [&]() { return doc.Find("#sec-15").size(); }));
	results.push_back(runBench("CSS/FindFirst_id", 5, 11, 50, [&]() { return doc.FindFirst("#sec-15").has_value() ? 1ULL : 0ULL; }));
	results.push_back(runBench("CSS/Find_class", 5, 11, 20, [&]() { return doc.Find(".card").size(); }));
	results.push_back(runBench("CSS/Find_tag", 5, 11, 20, [&]() { return doc.Find("span").size(); }));
	results.push_back(runBench("CSS/Find_compound_attr", 5, 11, 20, [&]() {
		return doc.Find("div.card.active[data-id=\"42\"]").size();
	}));
	results.push_back(runBench("CSS/Find_combinator_adj", 5, 11, 20, [&]() {
		return doc.Find("ul.nav > li.item + li.item").size();
	}));
	results.push_back(runBench("CSS/Find_descendant_deep", 5, 11, 20, [&]() {
		return doc.Find("section div p span").size();
	}));
	results.push_back(runBench("CSS/Find_nth_child", 5, 11, 20, [&]() {
		return doc.Find("div.card:nth-child(2n+1)").size();
	}));
	results.push_back(runBench("CSS/Find_not_class", 5, 11, 20, [&]() {
		return doc.Find("div.card:not(.hidden)").size();
	}));
	results.push_back(runBench("CSS/Find_has_child", 3, 9, 5, [&]() {
		return doc.Find("section:has(> h2.title)").size();
	}));
	results.push_back(runBench("CSS/Find_contains", 5, 11, 20, [&]() {
		return doc.Find("p:contains(\"target\")").size();
	}));

	// Pre-parsed CSS selector
	const auto preParsedCompound = SelectorParser::Create("div.card.active > a.active");
	results.push_back(runBench("CSS/Find_preparsed_compound", 5, 11, 20, [&]() {
		return doc.Find(preParsedCompound).size();
	}));

#ifdef LXQ_HAS_XPATH3
	results.push_back(runBench("XPath/parse_complex", 10, 15, 100, [&]() {
		auto expr = lxml2::xpath::XPathParser::Create("//div[@class='card' and @data-id='42']/a/@href");
		return expr ? 1ULL : 0ULL;
	}));
	results.push_back(runBench("XPath/eval_attr_path", 5, 11, 10, [&]() {
		return doc.EvaluateXPath("//div[contains(@class,'active')]/a/@href").size();
	}));
	results.push_back(runBench("XPath/eval_positional", 5, 11, 10, [&]() {
		return doc.EvaluateXPath("//li[position() mod 2 = 1 and @data-active='true']").size();
	}));
	results.push_back(runBench("XPath/eval_sum_number", 5, 11, 10, [&]() {
		auto val = doc.EvaluateXPath("sum(//span[@class='price']/number())");
		return val.empty() ? 0ULL : 1ULL;
	}));
	results.push_back(runBench("XPath/eval_string_join", 5, 11, 10, [&]() {
		auto val = doc.EvaluateXPath("string-join(//li/text(), ',')");
		return val.stringValue().size();
	}));
	results.push_back(runBench("XPath/eval_for_count", 3, 9, 5, [&]() {
		return doc.EvaluateXPath("for $s in //section return count($s//p)").size();
	}));

	const auto preParsedXPath = lxml2::xpath::XPathParser::Create("//div[contains(@class,'active')]/a/@href");
	results.push_back(runBench("XPath/eval_preparsed_attr_path", 5, 11, 10, [&]() {
		return doc.EvaluateXPath(preParsedXPath).size();
	}));
#endif

	printResults(results);
	return 0;
}
