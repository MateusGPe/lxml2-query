#include "QueryResult.h"
#include "css/Parser.h"
#include "Node.h"
#include <unordered_set>

QueryResult::QueryResult(lxq::NativeNodePtr apNode)
{
	if (apNode != nullptr)
	{
		nodes_.push_back(apNode);
	}
}

QueryResult::QueryResult(const NodeSet &nodes)
	: nodes_(nodes.begin(), nodes.end()), nodeSetCache_(nodes)
{
}

QueryResult::QueryResult(NodeSet &&nodes) noexcept
	: nodes_(nodes.begin(), nodes.end()), nodeSetCache_(std::move(nodes))
{
}

const QueryResult::NodeSet &QueryResult::operator()() const
{
	if (!nodeSetCache_)
	{
		nodeSetCache_ = NodeSet(nodes_.begin(), nodes_.end());
	}
	return *nodeSetCache_;
}

std::optional<Node> QueryResult::operator[](std::size_t index) const
{
	if (index >= nodes_.size())
	{
		return std::nullopt;
	}
	return Node(nodes_[index]);
}

QueryResult QueryResult::Find(std::string_view selector) const
{
	return Find(SelectorParser::Create(selector));
}

QueryResult QueryResult::Find(const SelectorPtr &selector) const
{
	std::vector<lxq::NativeNodePtr> ret;
	if (selector)
	{
		std::unordered_set<lxq::NativeNodePtr> seen;
		for (lxq::NativeNodePtr pNode : nodes_)
		{
			if (pNode != nullptr)
			{
				auto matched = selector->MatchAllOrdered(pNode);
				for (lxq::NativeNodePtr m : matched)
				{
					if (seen.insert(m).second)
					{
						ret.push_back(m);
					}
				}
			}
		}
	}
	return QueryResult(std::move(ret));
}

QueryResult QueryResult::Find(lxq::NativeNodePtr node, std::string_view selector)
{
	return Find(node, SelectorParser::Create(selector));
}

QueryResult QueryResult::Find(lxq::NativeNodePtr node, const SelectorPtr &selector)
{
	if (node == nullptr || !selector)
	{
		return QueryResult();
	}
	return QueryResult(selector->MatchAllOrdered(node));
}

std::optional<Node> QueryResult::at(std::size_t i) const
{
	return (*this)[i];
}

std::size_t QueryResult::size() const noexcept
{
	return nodes_.size();
}

std::vector<Node> QueryResult::toVector() const
{
	std::vector<Node> nodes;
	nodes.reserve(nodes_.size());
	for (lxq::NativeNodePtr node : nodes_)
	{
		nodes.emplace_back(node);
	}
	return nodes;
}