#include "Json.h"
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <ostream>
#include <streambuf>
#include <mutex>
#include <set>
#include <stdexcept>

namespace altang {
namespace {void base64Require(bool ok,const char* code){if(!ok)throw std::runtime_error(code);}}
std::string base64(std::string_view bytes){
    constexpr char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";std::string result;result.reserve((bytes.size()+2)/3*4);
    for(std::size_t i=0;i<bytes.size();i+=3){const unsigned a=static_cast<unsigned char>(bytes[i]),b=i+1<bytes.size()?static_cast<unsigned char>(bytes[i+1]):0,c=i+2<bytes.size()?static_cast<unsigned char>(bytes[i+2]):0;result+=alphabet[a>>2];result+=alphabet[((a&3)<<4)|(b>>4)];result+=i+1<bytes.size()?alphabet[((b&15)<<2)|(c>>6)]:'=';result+=i+2<bytes.size()?alphabet[c&63]:'=';}return result;
}
std::string unbase64(std::string_view encoded){
    base64Require(encoded.size()%4==0&&encoded.size()<=(64ull*1024*1024+2)/3*4,"MODEL_SOURCE_BASE64_SIZE");const std::string alphabet="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";std::string bytes;bytes.reserve(encoded.size()/4*3);
    for(std::size_t i=0;i<encoded.size();i+=4){unsigned value=0;int padding=0;for(int j=0;j<4;j++){const auto ch=encoded[i+j];if(ch=='='){base64Require(i+4==encoded.size()&&j>=2,"MODEL_SOURCE_BASE64_PADDING");++padding;value<<=6;}else{const auto index=alphabet.find(ch);base64Require(!padding&&index!=std::string::npos,"MODEL_SOURCE_BASE64_ALPHABET");value=(value<<6)|static_cast<unsigned>(index);}}bytes+=static_cast<char>((value>>16)&255);if(padding<2)bytes+=static_cast<char>((value>>8)&255);if(padding<1)bytes+=static_cast<char>(value&255);}
    base64Require(bytes.size()<=64ull*1024*1024&&base64(bytes)==encoded,"MODEL_SOURCE_BASE64_CANONICAL");return bytes;
}
namespace {
void require(bool condition, const char* code) { if (!condition) throw std::runtime_error(code); }
std::wstring utf16(const std::string& text) {
    if (text.empty()) return {};
    require(text.size() <= INT_MAX, "STRING_LIMIT");
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0);
    require(count != 0, "INVALID_UTF8");
    std::wstring result(static_cast<std::size_t>(count), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), result.data(), count);
    return result;
}
std::string number(double value) {
    require(std::isfinite(value), "NUMBER_FINITE");
    if (value == 0) return "0";
    const bool negative = value < 0;
    value = std::abs(value);
    char buffer[64];
    const auto converted = std::to_chars(buffer, buffer + sizeof(buffer), value);
    require(converted.ec == std::errc{}, "NUMBER_CONVERSION");
    std::string raw(buffer, converted.ptr);
    const auto e = raw.find_first_of("eE");
    const auto mantissa = raw.substr(0, e);
    const int exponent = e == std::string::npos ? 0 : std::stoi(raw.substr(e + 1));
    const auto dot = mantissa.find('.');
    int decimal = static_cast<int>(dot == std::string::npos ? mantissa.size() : dot) + exponent;
    std::string digits;
    for (char ch : mantissa) if (ch != '.') digits += ch;
    while (digits.size() > 1 && digits.front() == '0') { digits.erase(digits.begin()); --decimal; }
    while (digits.size() > 1 && digits.back() == '0') digits.pop_back();
    std::string result = negative ? "-" : "";
    if (value >= 1e-6 && value < 1e21) {
        if (decimal <= 0) result += "0." + std::string(static_cast<std::size_t>(-decimal), '0') + digits;
        else if (decimal >= static_cast<int>(digits.size())) result += digits + std::string(static_cast<std::size_t>(decimal) - digits.size(), '0');
        else result += digits.substr(0, decimal) + "." + digits.substr(decimal);
    } else {
        result += digits.substr(0, 1);
        if (digits.size() > 1) result += "." + digits.substr(1);
        const int scientific = decimal - 1;
        result += "e" + std::string(scientific >= 0 ? "+" : "-") + std::to_string(std::abs(scientific));
    }
    return result;
}
void safeData(const Json& value, unsigned depth, std::size_t& items,std::stop_token cancellation={}) {
    require(!cancellation.stop_requested(),"JSON_CANCELLED");
    require(depth <= 128, "JSON_DEPTH_LIMIT");
    require(!value.is_binary() && !value.is_discarded(), "JSON_DATA_TYPE");
    items += value.is_structured() ? 2 : 1;
    require(items <= jsonEventLimit, "JSON_ITEMS_LIMIT");
    if (value.is_number()) {
        require(std::isfinite(value.get<double>()), "NUMBER_FINITE");
        if (value.is_number_integer()) require(std::abs(value.get<double>()) <= 9007199254740991.0, "UNSAFE_INTEGER");
    } else if (value.is_object()) {
        for (auto it = value.begin(); it != value.end(); ++it) {
            require(++items <= jsonEventLimit, "JSON_ITEMS_LIMIT");
            require(it.key() != "__proto__" && it.key() != "prototype" && it.key() != "constructor", "UNSAFE_KEY");
            safeData(it.value(), depth + 1, items,cancellation);
        }
    } else if (value.is_array()) for (const auto& child : value) safeData(child, depth + 1, items,cancellation);
}
std::size_t safeData(const Json& value) { std::size_t items = 0; safeData(value, 0, items); return items; }
class AppendBuffer final:public std::streambuf{
    std::string& output_;
public:explicit AppendBuffer(std::string& output):output_(output){}
private:std::streamsize xsputn(const char* bytes,std::streamsize count)override{output_.append(bytes,static_cast<std::size_t>(count));return count;}
    int_type overflow(int_type ch)override{if(traits_type::eq_int_type(ch,traits_type::eof()))return traits_type::not_eof(ch);output_.push_back(traits_type::to_char_type(ch));return ch;}
};
void encode(const Json& value,std::string& result,std::stop_token cancellation={}) {
    require(!cancellation.stop_requested(),"JSON_CANCELLED");
    if(value.is_number()){result+=number(value.get<double>());return;}
    if(value.is_array()){
        result+='[';bool first=true;for(const auto& child:value){if(!first)result+=',';first=false;encode(child,result,cancellation);}result+=']';return;
    }
    if(value.is_object()){
        std::vector<std::pair<std::wstring,std::string>> keys;
        for(auto it=value.begin();it!=value.end();++it)keys.emplace_back(utf16(it.key()),it.key());
        std::sort(keys.begin(),keys.end());result+='{';bool first=true;
        for(const auto& [wide,key]:keys){if(!first)result+=',';first=false;result+=Json(key).dump();result+=':';encode(value.at(key),result,cancellation);}result+='}';return;
    }
    if(value.is_string()&&value.get_ref<const std::string&>().size()>=4096){const auto size=value.get_ref<const std::string&>().size();require(result.size()<=result.max_size()-2&&size<=result.max_size()-result.size()-2,"STRING_LIMIT");result.reserve(result.size()+size+2);AppendBuffer buffer(result);std::ostream stream(&buffer);stream.exceptions(std::ios::badbit|std::ios::failbit);stream<<value;}
    else result+=value.dump();
}
struct WinHandle {
    HANDLE value{INVALID_HANDLE_VALUE};
    ~WinHandle() { if (value != INVALID_HANDLE_VALUE) CloseHandle(value); }
};
}

Json parseJson(std::string_view text, std::size_t limit) {
    require(text.size() <= limit, "JSON_BYTES_LIMIT");
    std::vector<std::set<std::string>> objects;
    std::size_t items = 0;
    auto callback = [&](int depth, Json::parse_event_t event, Json& parsed) {
        require(depth <= 128, "JSON_DEPTH_LIMIT");
        require(++items <= jsonEventLimit, "JSON_ITEMS_LIMIT");
        if (event == Json::parse_event_t::object_start) objects.emplace_back();
        if (event == Json::parse_event_t::key) require(objects.back().insert(parsed.get<std::string>()).second, "DUPLICATE_KEY");
        if (event == Json::parse_event_t::object_end) objects.pop_back();
        return true;
    };
    auto value = Json::parse(text, callback);
    safeData(value);
    return value;
}
std::size_t jsonEventCount(const Json& value,unsigned depth,std::stop_token cancellation) {std::size_t items=0;safeData(value,depth,items,cancellation);return items;}
std::vector<std::string> canonicalKeys(std::vector<std::string> keys){
    std::vector<std::pair<std::wstring,std::string>> sorted;sorted.reserve(keys.size());
    for(auto& key:keys)sorted.emplace_back(utf16(key),std::move(key));
    std::sort(sorted.begin(),sorted.end());keys.clear();for(auto& entry:sorted)keys.push_back(std::move(entry.second));return keys;
}
std::size_t appendCanonical(std::string& output,const Json& value,unsigned depth,std::stop_token cancellation){std::size_t items=0;safeData(value,depth,items,cancellation);encode(value,output,cancellation);return items;}
std::string canonical(const Json& value) { std::string output;appendCanonical(output,value);return output; }
std::string sha256(std::string_view bytes) {
    require(bytes.size() <= ULONG_MAX, "HASH_BYTES_LIMIT");
    std::array<unsigned char, 32> hash{};
    const auto status = BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0,
        reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())), static_cast<ULONG>(bytes.size()), hash.data(), static_cast<ULONG>(hash.size()));
    require(status >= 0, "SHA256_FAILED");
    constexpr char hex[] = "0123456789abcdef";
    std::string result;
    for (auto byte : hash) { result += hex[byte >> 4]; result += hex[byte & 15]; }
    return result;
}
std::string contentHash(std::string_view domain, std::string_view version, const Json& value) {
    return sha256("alkkagi-editor-e0/1\n" + std::string(domain) + '\n' + std::string(version) + '\n' + canonical(value));
}
std::string readFile(const std::filesystem::path& path, std::size_t limit,std::stop_token cancellation) {
    require(!cancellation.stop_requested(),"FILE_READ_CANCELLED");const auto size=std::filesystem::file_size(path);require(size<=limit,"FILE_BYTES_LIMIT");
    std::ifstream file(path,std::ios::binary);require(bool(file),"FILE_OPEN_FAILED");std::string bytes(static_cast<std::size_t>(size),'\0');
    for(std::size_t offset=0;offset<bytes.size();){require(!cancellation.stop_requested(),"FILE_READ_CANCELLED");const auto count=std::min<std::size_t>(65536,bytes.size()-offset);file.read(bytes.data()+offset,static_cast<std::streamsize>(count));require(file.gcount()==static_cast<std::streamsize>(count),"FILE_READ_FAILED");offset+=count;}
    require(file.peek()==std::char_traits<char>::eof()&&!file.bad(),"FILE_CHANGED_DURING_READ");require(!cancellation.stop_requested(),"FILE_READ_CANCELLED");return bytes;
}
std::string hashFile(const std::filesystem::path& path,std::size_t limit,std::stop_token cancellation){
    require(!cancellation.stop_requested(),"FILE_HASH_CANCELLED");const auto size=std::filesystem::file_size(path);require(size<=limit,"FILE_BYTES_LIMIT");std::ifstream file(path,std::ios::binary);require(bool(file),"FILE_OPEN_FAILED");
    struct Hash{BCRYPT_HASH_HANDLE value{};~Hash(){if(value)BCryptDestroyHash(value);}} hash;
    require(BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE,&hash.value,nullptr,0,nullptr,0,0)>=0,"SHA256_FAILED");
    std::array<char,65536> buffer;std::uintmax_t total=0;
    while(file){require(!cancellation.stop_requested(),"FILE_HASH_CANCELLED");file.read(buffer.data(),buffer.size());const auto count=file.gcount();if(count>0){total+=static_cast<std::uintmax_t>(count);require(total<=limit,"FILE_BYTES_LIMIT");require(BCryptHashData(hash.value,reinterpret_cast<PUCHAR>(buffer.data()),static_cast<ULONG>(count),0)>=0,"SHA256_FAILED");}}
    require(!file.bad()&&total==size,"FILE_CHANGED_DURING_READ");require(!cancellation.stop_requested(),"FILE_HASH_CANCELLED");std::array<unsigned char,32> bytes{};require(BCryptFinishHash(hash.value,bytes.data(),static_cast<ULONG>(bytes.size()),0)>=0,"SHA256_FAILED");
    constexpr char hex[]="0123456789abcdef";std::string result;result.reserve(64);for(const auto byte:bytes){result+=hex[byte>>4];result+=hex[byte&15];}return result;
}
void atomicSave(const std::filesystem::path& requestedPath, std::string_view bytes, const std::optional<std::string>& expectedHash,std::stop_token cancellation) {
    require(bytes.size() <= packageLimit, "SAVE_BYTES_LIMIT");
    static std::mutex saveMutex;
    const std::lock_guard lock(saveMutex);
    require(!cancellation.stop_requested(),"SAVE_CANCELLED");
    const auto path = std::filesystem::absolute(requestedPath).lexically_normal();
    // A held Windows file handle excludes writers/deleters while the old bytes are checked.
    const bool exists = std::filesystem::exists(path);
    require(exists == expectedHash.has_value(), "SAVE_CONFLICT");
    WinHandle existing;
    if (exists) {
        existing.value = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        require(existing.value != INVALID_HANDLE_VALUE, "SAVE_TARGET_BUSY");
        require(hashFile(path,packageLimit,cancellation) == *expectedHash, "SAVE_CONFLICT");
    }
    const auto contentHash=sha256(bytes);
    std::filesystem::path temporary;
    WinHandle output;
    for (unsigned attempt = 0; attempt < 128; ++attempt) {
        temporary = path; temporary += L".altang-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(attempt) + L".tmp";
        output.value = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (output.value != INVALID_HANDLE_VALUE) break;
        require(GetLastError() == ERROR_FILE_EXISTS, "SAVE_TEMP_CREATE_FAILED");
    }
    require(output.value != INVALID_HANDLE_VALUE, "SAVE_TEMP_BUSY");
    try {
        for(std::size_t offset=0;offset<bytes.size();){require(!cancellation.stop_requested(),"SAVE_CANCELLED");DWORD written=0;const auto count=static_cast<DWORD>(std::min<std::size_t>(65536,bytes.size()-offset));require(WriteFile(output.value,bytes.data()+offset,count,&written,nullptr)&&written==count,"SAVE_WRITE_FAILED");offset+=written;}
        require(FlushFileBuffers(output.value), "SAVE_FLUSH_FAILED");
        CloseHandle(output.value); output.value = INVALID_HANDLE_VALUE;
        require(hashFile(temporary,packageLimit,cancellation) == contentHash, "SAVE_VERIFY_FAILED");
        require(!cancellation.stop_requested(),"SAVE_CANCELLED");
        if (existing.value != INVALID_HANDLE_VALUE) { CloseHandle(existing.value); existing.value = INVALID_HANDLE_VALUE; }
        // ReplaceFile supplies atomic replacement. Recheck directly before replacement; external-process TOCTOU remains reported.
        if (exists) {
            require(hashFile(path,packageLimit,cancellation) == *expectedHash, "SAVE_CONFLICT");
            require(ReplaceFileW(path.c_str(), temporary.c_str(), nullptr, REPLACEFILE_WRITE_THROUGH, nullptr, nullptr), "SAVE_REPLACE_FAILED");
        } else require(MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH), "SAVE_NEW_FILE_CONFLICT");
    } catch (...) { if(output.value!=INVALID_HANDLE_VALUE){CloseHandle(output.value);output.value=INVALID_HANDLE_VALUE;}std::error_code error;std::filesystem::remove(temporary,error);throw; }
}
}
