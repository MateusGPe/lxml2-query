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
};

class LXQ_API ParseException : public Exception
{
public:
    ParseException(const std::string &message, std::size_t offset = 0)
        : Exception(message + " - at: " + std::to_string(offset)),
          offset_(offset) {}

    [[nodiscard]] std::size_t offset() const noexcept { return offset_; }

private:
    std::size_t offset_{0};
};

class LXQ_API InvalidSelectorException : public Exception
{
public:
    explicit InvalidSelectorException(const std::string &message)
        : Exception("Invalid selector: " + message) {}
};

class LXQ_API DocumentException : public Exception
{
public:
    explicit DocumentException(const std::string &message)
        : Exception("Document error: " + message) {}
};

} // namespace lxml2
