#pragma once

#include "Platform.h"
#include <stdexcept>
#include <string>
#include <cstddef>

namespace lxml2
{

class LXQ_API Exception : public std::runtime_error
{
public:
    explicit Exception(const std::string &message)
        : std::runtime_error(message) {}
    explicit Exception(const char *message)
        : std::runtime_error(message) {}
    Exception(const Exception &) = default;
    Exception &operator=(const Exception &) = default;
    Exception(Exception &&) = default;
    Exception &operator=(Exception &&) = default;
    ~Exception() override;
};

class LXQ_API ParseException : public Exception
{
public:
    ParseException(const std::string &message, std::size_t offset = 0)
        : Exception(message + " - at: " + std::to_string(offset)),
          offset_(offset) {}
    ParseException(const ParseException &) = default;
    ParseException &operator=(const ParseException &) = default;
    ParseException(ParseException &&) = default;
    ParseException &operator=(ParseException &&) = default;
    ~ParseException() override;

    [[nodiscard]] std::size_t offset() const noexcept { return offset_; }

private:
    std::size_t offset_{0};
};

class LXQ_API InvalidSelectorException : public Exception
{
public:
    explicit InvalidSelectorException(const std::string &message)
        : Exception("Invalid selector: " + message) {}
    InvalidSelectorException(const InvalidSelectorException &) = default;
    InvalidSelectorException &operator=(const InvalidSelectorException &) = default;
    InvalidSelectorException(InvalidSelectorException &&) = default;
    InvalidSelectorException &operator=(InvalidSelectorException &&) = default;
    ~InvalidSelectorException() override;
};

class LXQ_API DocumentException : public Exception
{
public:
    explicit DocumentException(const std::string &message)
        : Exception("Document error: " + message) {}
    DocumentException(const DocumentException &) = default;
    DocumentException &operator=(const DocumentException &) = default;
    DocumentException(DocumentException &&) = default;
    DocumentException &operator=(DocumentException &&) = default;
    ~DocumentException() override;
};

class LXQ_API XPathException : public Exception
{
public:
    explicit XPathException(const std::string &message, std::string code = "")
        : Exception(code.empty() ? message : ("[" + code + "] " + message)),
          code_(std::move(code)) {}
    XPathException(const XPathException &) = default;
    XPathException &operator=(const XPathException &) = default;
    XPathException(XPathException &&) = default;
    XPathException &operator=(XPathException &&) = default;
    ~XPathException() override;

    [[nodiscard]] const std::string &code() const noexcept { return code_; }

private:
    std::string code_;
};

class LXQ_API XPathTypeException : public XPathException
{
public:
    explicit XPathTypeException(const std::string &message, std::string code = "XPTY0004")
        : XPathException(message, std::move(code)) {}
    XPathTypeException(const XPathTypeException &) = default;
    XPathTypeException &operator=(const XPathTypeException &) = default;
    XPathTypeException(XPathTypeException &&) = default;
    XPathTypeException &operator=(XPathTypeException &&) = default;
    ~XPathTypeException() override;
};

} // namespace lxml2
