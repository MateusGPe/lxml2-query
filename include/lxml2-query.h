#pragma once

#include "Platform.h"
#include "Exceptions.h"
#include "AttributeSelector.h"
#include "BinarySelector.h"
#include "Document.h"
#include "Helpers.h"
#include "Node.h"
#include "Parser.h"
#include "QueryResult.h"
#include "Selector.h"
#include "TagSelector.h"
#include "TextSelector.h"
#include "UnarySelector.h"
#ifdef LXQ_HAS_XPATH3
#include "xpath/XPathTypes.h"
#include "xpath/XPathNodeAdapter.h"
#include "xpath/XPathLexer.h"
#include "xpath/XPathAst.h"
#include "xpath/XPathParser.h"
#include "xpath/XPathContext.h"
#include "xpath/XPathFunctions.h"
#endif