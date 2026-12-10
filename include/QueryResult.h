#pragma once

#include "Platform.h"
#include "DomBackend.h"
#include "css/Selector.h"
#include "Node.h"

#include <set>
#include <string>
#include <string_view>
#include <optional>
#include <iterator>
#include <algorithm>
#include <vector>

class LXQ_API QueryResult
{
public:
	using NodeSet = std::set<lxq::NativeNodePtr>;
	using NodeList = std::vector<lxq::NativeNodePtr>;

	class iterator
	{
	public:
		using iterator_category = std::random_access_iterator_tag;
		using value_type = Node;
		using difference_type = std::ptrdiff_t;
		using pointer = const Node *;
		using reference = Node;

		iterator() : iter_() {}
		explicit iterator(NodeList::const_iterator it) : iter_(it) {}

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
		iterator &operator--()
		{
			--iter_;
			return *this;
		}
		iterator operator--(int)
		{
			iterator inter = *this;
			--(*this);
			return inter;
		}

		[[nodiscard]] Node operator*() const { return Node(*iter_); }

		[[nodiscard]] bool operator==(const iterator &other) const { return iter_ == other.iter_; }
		[[nodiscard]] bool operator!=(const iterator &other) const { return iter_ != other.iter_; }
		[[nodiscard]] bool operator<(const iterator &other) const { return iter_ < other.iter_; }
		[[nodiscard]] bool operator>(const iterator &other) const { return iter_ > other.iter_; }
		[[nodiscard]] bool operator<=(const iterator &other) const { return iter_ <= other.iter_; }
		[[nodiscard]] bool operator>=(const iterator &other) const { return iter_ >= other.iter_; }

		iterator &operator+=(difference_type n)
		{
			iter_ += n;
			return *this;
		}
		iterator &operator-=(difference_type n)
		{
			iter_ -= n;
			return *this;
		}

		[[nodiscard]] iterator operator+(difference_type n) const
		{
			return iterator(iter_ + n);
		}
		[[nodiscard]] iterator operator-(difference_type n) const
		{
			return iterator(iter_ - n);
		}

		[[nodiscard]] difference_type operator-(const iterator &other) const { return iter_ - other.iter_; }

		[[nodiscard]] Node operator[](difference_type n) const { return Node(*(iter_ + n)); }

	private:
		NodeList::const_iterator iter_;
	};

	QueryResult() = default;
	QueryResult(lxq::NativeNodePtr node);
	QueryResult(const NodeSet &nodes);
	QueryResult(NodeSet &&nodes) noexcept;
	QueryResult(const NodeList &nodes) : nodes_(nodes) {}
	QueryResult(NodeList &&nodes) noexcept : nodes_(std::move(nodes)) {}
	~QueryResult() = default;

	[[nodiscard]] iterator begin() const { return iterator(nodes_.cbegin()); }
	[[nodiscard]] iterator end() const { return iterator(nodes_.cend()); }
	[[nodiscard]] iterator cbegin() const { return iterator(nodes_.cbegin()); }
	[[nodiscard]] iterator cend() const { return iterator(nodes_.cend()); }

	[[nodiscard]] std::optional<Node> front() const
	{
		return nodes_.empty() ? std::nullopt : std::optional<Node>(nodes_.front());
	}

	[[nodiscard]] std::optional<Node> back() const
	{
		return nodes_.empty() ? std::nullopt : std::optional<Node>(nodes_.back());
	}

	[[nodiscard]] bool empty() const noexcept { return nodes_.empty(); }

	[[nodiscard]] const NodeSet &operator()() const;

	[[nodiscard]] std::optional<Node> operator[](std::size_t index) const;
	[[nodiscard]] QueryResult Find(std::string_view selector) const;
	[[nodiscard]] QueryResult Find(const SelectorPtr &selector) const;
	[[nodiscard]] static QueryResult Find(lxq::NativeNodePtr node, std::string_view selector);
	[[nodiscard]] static QueryResult Find(lxq::NativeNodePtr node, const SelectorPtr &selector);
	[[nodiscard]] std::optional<Node> at(std::size_t i) const;
	[[nodiscard]] std::size_t size() const noexcept;

	[[nodiscard]] std::vector<Node> toVector() const;

protected:
	NodeList nodes_;
	mutable std::optional<NodeSet> nodeSetCache_;
};
