// MCP.1.0 / MCP-T015. Standalone feasibility probe, independent of frontend builds.
#include <simdjson.h>
#include <iostream>
#include <set>
#include <string>
#include <string_view>

namespace {
using namespace simdjson;
using namespace simdjson::ondemand;
constexpr size_t byteLimit = 16 * 1024;
constexpr unsigned depthLimit = 12;

enum class Result { Ok, Duplicate, Depth, Size, Invalid, Id };

Result inspect(value item, unsigned depth, bool id = false);

Result members(object fields, unsigned depth) {
    // Decoded views remain valid until the next document on this parser.
    std::set<std::string_view> names;
    for (auto field : fields) {
        const auto name = field.unescaped_key().value();
        if (!names.insert(name).second) return Result::Duplicate;
        const auto status = inspect(field.value().value(), depth, depth == 1 && name == "id");
        if (status != Result::Ok) return status;
    }
    return Result::Ok;
}

Result inspect(value item, unsigned depth, bool id) {
    const auto type = item.type().value();
    if (id && type != json_type::string && type != json_type::number) return Result::Id;
    switch (type) {
    default: return Result::Invalid;
    case json_type::object:
        if (depth >= depthLimit) return Result::Depth;
        return members(item.get_object().value(), depth + 1);
    case json_type::array:
        if (depth >= depthLimit) return Result::Depth;
        for (auto child : item.get_array()) {
            const auto status = inspect(child.value(), depth + 1);
            if (status != Result::Ok) return status;
        }
        break;
    case json_type::string:
        if (item.get_string().value().size() > 128 && id) return Result::Id;
        break;
    case json_type::number:
        if (id) {
            // Never coerce identifiers through a floating-point representation.
            int64_t number;
            if (item.get_int64().get(number)) return Result::Id;
        } else {
            (void)item.get_number().value();
        }
        break;
    case json_type::boolean:
        (void)item.get_bool().value();
        break;
    case json_type::null:
        if (!item.is_null().value()) return Result::Invalid;
        break;
    }
    return Result::Ok;
}

Result check(parser &reader, std::string_view input) {
    if (input.size() > byteLimit) return Result::Size;
    try {
        const padded_string bytes(input);
        auto doc = reader.iterate(bytes).value();
        const auto status = members(doc.get_object().value(), 1);
        if (status != Result::Ok) return status;
        return doc.at_end() ? Result::Ok : Result::Invalid;
    } catch (const simdjson_error &) {
        return Result::Invalid;
    }
}
}

int main() {
    parser reader;
    if (reader.allocate(byteLimit, depthLimit + 2)) return 2;
    unsigned total = 0, failures = 0;
    auto test = [&](const char *name, const std::string &input, Result expected) {
        ++total;
        if (check(reader, input) != expected) {
            std::cerr << "FAIL " << name << '\n';
            ++failures;
        }
    };
    test("call", R"({"jsonrpc":"2.0","id":9007199254740993,"method":"tools/call","params":{"name":"calculate_rpn","arguments":{"tokens":["3","4","+"]}}})", Result::Ok);
    test("envelope", R"({"id":1,"id":2})", Result::Duplicate);
    test("arguments", R"({"params":{"arguments":{"tokens":[],"tok\u0065ns":[]}}})", Result::Duplicate);
    test("metadata", R"({"params":{"_meta":{"version":1,"version":2}}})", Result::Duplicate);
    test("array member", R"({"x":[{"a":1,"a":2}]})", Result::Duplicate);
    test("unicode", R"({"λ":1,"\u03bb":2})", Result::Duplicate);
    test("embedded null", R"({"a":1,"a\u0000":2})", Result::Ok);
    test("different scopes", R"({"x":[{"x":true},{"x":false},null,1.5]})", Result::Ok);
    test("trailing", "{} {}", Result::Invalid);
    test("array root", "[]", Result::Invalid);
    test("broken scalar", R"({"x":[tru]})", Result::Invalid);
    test("bad escape", R"({"x":"\uD800"})", Result::Invalid);
    test("bad UTF-8", "{\"x\":\"\xff\"}", Result::Invalid);
    test("truncated", R"({"x":[1)", Result::Invalid);
    ++total;
    {
        const padded_string input(std::string_view(R"({"id":9007199254740993})"));
        auto doc = reader.iterate(input).value();
        if (doc["id"].get_int64().value() != 9007199254740993LL) {
            std::cerr << "FAIL exact integer id\n";
            ++failures;
        }
    }
    test("large id", R"({"id":9223372036854775808})", Result::Id);
    test("fractional id", R"({"id":1.25})", Result::Id);
    for (unsigned n : {128, 129})
        test("decoded id bytes", "{\"id\":\"" + std::string(n, 'a') + "\"}", n == 128 ? Result::Ok : Result::Id);
    for (unsigned n : {11, 12, 8000})
        test("depth", "{\"x\":" + std::string(n, '[') + "0" + std::string(n, ']') + "}",
             n == 11 ? Result::Ok : Result::Depth);
    test("body", "{}" + std::string(byteLimit - 2, ' '), Result::Ok);
    test("oversized", "{}" + std::string(byteLimit - 1, ' '), Result::Size);
    test("recovery", "{}", Result::Ok);
    std::cout << total - failures << "/" << total << " parser fixtures passed\n";
    return failures != 0;
}
