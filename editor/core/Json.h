#pragma once
#include <nlohmann/json.hpp>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <stop_token>

namespace altang {
using Json = nlohmann::json;
inline constexpr std::size_t packageLimit = 256ull * 1024 * 1024;
inline constexpr std::size_t jsonEventLimit = 2'000'000; // Scalar/key = 1; container start/end = 2.
Json parseJson(std::string_view text, std::size_t limit = packageLimit);
std::size_t jsonEventCount(const Json& value,unsigned depth=0,std::stop_token cancellation={});
std::string canonical(const Json& value);
// Append one validated value at its envelope depth; return its JSON event count.
std::vector<std::string> canonicalKeys(std::vector<std::string> keys);
std::size_t appendCanonical(std::string& output,const Json& value,unsigned depth=0,std::stop_token cancellation={});
std::string base64(std::string_view bytes);
std::string unbase64(std::string_view encoded);
std::string sha256(std::string_view bytes);
std::string contentHash(std::string_view domain, std::string_view version, const Json& value);
std::string readFile(const std::filesystem::path& path, std::size_t limit = packageLimit,std::stop_token cancellation={});
std::string hashFile(const std::filesystem::path& path,std::size_t limit=packageLimit,std::stop_token cancellation={});
// expectedHash: nullopt requires a new path; a value protects an existing target.
void atomicSave(const std::filesystem::path& path, std::string_view bytes,
                const std::optional<std::string>& expectedHash,std::stop_token cancellation={});
}
