#pragma once

#include "Platform.h"
#include "Selector.h"
#include "Node.h"

#include <set>
#include <string>
#include <string_view>
#include <optional>
#include <iterator>
#include <algorithm>
#include <vector>

#include <libxml/tree.h>
#include <libxml/HTMLparser.h>

class LXQ_API QueryResult
{
public:
	using NodeSet = std::set<xmlNodePtr>;

	class iterator
	{
	public:
		using iterator_category = std::forward_iterator_tag;
		using value_type = Node;
		using difference_type = std::ptrdiff_t;

		explicit iterator(NodeSet::const_iterator it) : iter_(it) {}

		iterator &operator++()
		{
			++iter_;
			return *this;
		}
		iterator operator++(int)
		{
			iterator inter = *this;
			++(*this);
			return inter;
		}

		[[nodiscard]] Node operator*() const { return Node(*iter_); }

		[[nodiscard]] bool operator==(const iterator &other) const { return iter_ == other.iter_; }
		[[nodiscard]] bool operator!=(const iterator &other) const { return iter_ != other.iter_; }

		iterator &operator+=(difference_type n)
		{
			std::advance(iter_, n);
			return *this;
		}

		[[nodiscard]] iterator operator+(difference_type n) const
		{
			iterator inter = *this;
			std::advance(inter.iter_, n);
			return inter;
		}

		[[nodiscard]] difference_type operator-(const iterator &other) const { return std::distance(iter_, other.iter_); }

		[[nodiscard]] Node operator[](difference_type n) const { return *(*this + n); }

	private:
		NodeSet::const_iterator iter_;
	};

	QueryResult() = default;
	QueryResult(xmlNodePtr node);
	QueryResult(const NodeSet &nodes) : nodes_(nodes) {}
	QueryResult(NodeSet &&nodes) noexcept : nodes_(std::move(nodes)) {}
	~QueryResult() = default;

	[[nodiscard]] iterator begin() const { return iterator(nodes_.cbegin()); }
	[[nodiscard]] iterator end() const { return iterator(nodes_.cend()); }
	[[nodiscard]] iterator cbegin() const { return iterator(nodes_.cbegin()); }
	[[nodiscard]] iterator cend() const { return iterator(nodes_.cend()); }

	[[nodiscard]] std::optional<Node> front() const
	{
		return nodes_.empty() ? std::nullopt : std::optional<Node>(*nodes_.cbegin());
	}

	[[nodiscard]] std::optional<Node> back() const
	{
		return nodes_.empty() ? std::nullopt : std::optional<Node>(*std::prev(nodes_.cend()));
	}

	[[nodiscard]] bool empty() const noexcept { return nodes_.empty(); }

	[[nodiscard]] const NodeSet &operator()() const noexcept
	{
		return nodes_;
	}

	[[nodiscard]] std::optional<Node> operator[](std::size_t index) const;
	[[nodiscard]] QueryResult Find(std::string_view selector) const;
	[[nodiscard]] QueryResult Find(const SelectorPtr &selector) const;
	[[nodiscard]] static QueryResult Find(xmlNodePtr node, std::string_view selector);
	[[nodiscard]] static QueryResult Find(xmlNodePtr node, const SelectorPtr &selector);
	[[nodiscard]] std::optional<Node> at(std::size_t i) const;
	[[nodiscard]] std::size_t size() const noexcept;

	[[nodiscard]] std::vector<Node> toVector() const;

protected:
	NodeSet nodes_;
};