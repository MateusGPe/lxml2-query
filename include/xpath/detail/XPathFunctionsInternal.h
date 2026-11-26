#pragma once

#include "xpath/XPathFunctions.h"
#include "xpath/XPathCollation.h"
#include "xpath/XPathContext.h"
#include "xpath/XPathNodeAdapter.h"
#include "Helpers.h"

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace lxml2::xpath::detail
{

using BuiltinImpl = XdmValue (*)(const std::vector<XdmValue> &, XPathContext &);

std::string requireSingleString(const XdmValue &v);
XdmAtomicValue requireSingleAtom(const XdmValue &v);
NodeHandle requireSingleNode(const XdmValue &v);
NodeHandle contextNodeOrThrow(XPathContext &ctx);
std::shared_ptr<const XdmFunction> requireFunction(const XdmValue &v);
std::shared_ptr<const XdmMap> requireMap(const XdmValue &v);
std::shared_ptr<const XdmArray> requireArray(const XdmValue &v);
XPathCollation resolveCollation(const std::vector<XdmValue> &args, std::size_t idx, XPathContext &ctx);
double roundHalfToPosInf(double d) noexcept;
int compareSortKeys(const std::vector<XdmAtomicValue> &ka, const std::vector<XdmAtomicValue> &kb, const XPathCollation &col);

// String & Regex (XPathFunctionsString.cpp)
XdmValue fnString(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue fnConcat(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue fnStringJoin(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue fnNormalizeSpace(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue fnNormalizeUnicode(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue fnUpperCase(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue fnLowerCase(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue fnStringLength(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue fnSubstring(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue fnCompare(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue fnContains(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue fnStartsWith(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue fnEndsWith(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue fnSubstringBefore(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue fnSubstringAfter(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue fnTranslate(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue fnMatches(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue fnReplace(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue fnTokenize(const std::vector<XdmValue> &args, XPathContext &ctx);

// JSON (XPathFunctionsJson.cpp)
XdmValue fnParseJson(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue fnXmlToJson(const std::vector<XdmValue> &args, XPathContext &ctx);

// math:*, map:*, array:* (XPathFunctionsCollections.cpp)
XdmValue mathPi(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue mathExp(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue mathExp10(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue mathLog(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue mathLog10(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue mathSqrt(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue mathSin(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue mathCos(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue mathTan(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue mathAsin(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue mathAcos(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue mathAtan(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue mathPow(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue mathAtan2(const std::vector<XdmValue> &args, XPathContext &ctx);

XdmValue mapMerge(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue mapSize(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue mapKeys(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue mapContains(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue mapGet(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue mapPut(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue mapEntry(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue mapRemove(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue mapForEach(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue mapFind(const std::vector<XdmValue> &args, XPathContext &ctx);

XdmValue arraySize(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue arrayGet(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue arrayPut(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue arrayAppend(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue arraySubarray(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue arrayRemove(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue arrayInsertBefore(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue arrayHead(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue arrayTail(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue arrayReverse(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue arrayJoin(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue arrayFlatten(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue arrayFilter(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue arrayFoldLeft(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue arrayFoldRight(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue arrayForEach(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue arrayForEachPair(const std::vector<XdmValue> &args, XPathContext &ctx);
XdmValue arraySort(const std::vector<XdmValue> &args, XPathContext &ctx);

} // namespace lxml2::xpath::detail
