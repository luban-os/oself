// luban.oself.statement: a statement as text and as what it says (openself 3). Reading one says that it reads, and nothing
// about who wrote it: that is `check` (luban.oself.keys).
export module luban.oself.statement;

import std;
import nlohmann.json;
export import openself;
export import luban.oself.crypto;

export namespace luban::oself {

using Json = nlohmann::ordered_json;
using openself::Fault;
template <class T>
using Result = std::expected<T, Fault>;

// What goes with a statement and is fetched apart.
struct Part {
    std::string   kind;
    std::uint64_t size { 0 };
    std::string   digest;
    bool operator==(const Part&) const = default;
};

struct Statement {
    std::string                  kind;
    std::string                  from;                 // empty in an inception alone
    std::optional<std::uint64_t> term;
    std::vector<std::string>     to;                   // none: to everybody
    std::string                  in;                   // empty: it begins a matter
    std::vector<std::string>     before;
    std::int64_t                 when { 0 };           // milliseconds since 1970
    std::optional<std::int64_t>  until;                // none: it lasts
    Json                         body = Json::object();
    std::vector<Part>            parts;
    // Of one that was read, or signed:
    std::string                  line, signature;      // as they are carried
    std::string                  digest;               // its name

    std::string text() const { return std::format("{}\n{}\n", line, signature); }
};

// One statement, whole and nothing after it.
Result<Statement> read(std::string_view text);
// The statements of a text, one after another.
Result<std::vector<Statement>> read_all(std::string_view text);
// It is signed by whoever `by` is, and what it says is not looked at; nothing where they cannot sign now.
std::optional<Statement> signed_by(Statement what, const Signer& by);
// The same for a first line that is there already.
std::string signed_line(std::string_view line, const Signer& by);

// JSON as every part of openself takes it: an object, no name twice, no deeper than is allowed. Discarded else.
Json read_object(std::string_view text);
// The members as they are needed; nothing where one is missing or of another type.
std::optional<std::int64_t> number_in(const Json& object, const char* name);     // 0 to 2^53 - 1
std::optional<std::string>  text_in(const Json& object, const char* name);

}  // namespace luban::oself

module :private;

namespace luban::oself {

namespace {

bool is_kind(std::string_view word) {
    return !word.empty() && word.size() <= 64 && !word.starts_with('.') && !word.ends_with('.') && !word.contains("..") && word.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-.") == word.npos;
}

// The digests of an array; nothing where it is none, or one is no digest.
std::optional<std::vector<std::string>> digests_in(const Json& array) {
    if (!array.is_array() || array.empty()) return std::nullopt;
    std::vector<std::string> out;
    for (const auto& one : array) {
        if (!one.is_string() || !openself::is_digest(one.get_ref<const std::string&>())) return std::nullopt;
        out.push_back(one.get<std::string>());
    }
    return out;
}

std::optional<std::vector<Part>> parts_in(const Json& array) {
    if (!array.is_array()) return std::nullopt;
    std::vector<Part> out;
    for (const auto& one : array) {
        if (!one.is_object()) return std::nullopt;
        const auto kind = text_in(one, "kind"), digest = text_in(one, "digest");
        const auto size = number_in(one, "size");
        if (!kind || !digest || !size || !openself::is_digest(*digest)) return std::nullopt;
        out.push_back({*kind, static_cast<std::uint64_t>(*size), *digest});
    }
    return out;
}

Result<Statement> read_line(std::string_view line) {
    const auto wrong = std::unexpected(Fault::malformed);
    if (line.size() > openself::longest) return wrong;
    const auto json = read_object(line);
    if (!json.is_object()) return wrong;
    const auto version = text_in(json, "v");
    if (!version) return wrong;
    if (*version != openself::version) return std::unexpected(Fault::version);
    const auto kind = text_in(json, "kind");
    const auto when = number_in(json, "when");
    const auto body = json.find("body");
    if (!kind || !is_kind(*kind) || !when || body == json.end() || !body->is_object()) return wrong;
    Statement out {.kind = *kind, .from = {}, .term = {}, .to = {}, .in = {}, .before = {}, .when = *when, .until = {}, .body = *body, .parts = {}, .line = std::string{line}, .signature = {}, .digest = sha256(line)};
    const auto from = text_in(json, "from");
    if (out.kind == openself::kind::inception ? json.contains("from") || json.contains("before") : !from || !openself::is_name(*from)) return wrong;
    out.from = from.value_or("");
    if (json.contains("term")) {
        const auto term = number_in(json, "term");
        if (!term || *term == 0) return wrong;
        out.term = static_cast<std::uint64_t>(*term);
    }
    if (json.contains("until")) {
        out.until = number_in(json, "until");
        if (!out.until || *out.until < *when || *out.until - *when > openself::lasts.count()) return wrong;
    }
    if (json.contains("in")) {
        const auto in = text_in(json, "in");
        if (!in || !openself::is_digest(*in)) return wrong;
        out.in = *in;
    }
    for (const auto& [name, into] : {std::pair{"to", &out.to}, {"before", &out.before}})
        if (json.contains(name)) {
            auto all = digests_in(json[name]);
            if (!all) return wrong;
            *into = std::move(*all);
        }
    if (json.contains("parts")) {
        auto all = parts_in(json["parts"]);
        if (!all) return wrong;
        out.parts = std::move(*all);
    }
    return out;
}

// The next statement of a text, which is shortened by it.
Result<Statement> next_of(std::string_view& text) {
    const auto first = text.find('\n');
    const auto second = first == text.npos ? text.npos : text.find('\n', first + 1);
    if (second == text.npos || !openself::is_hex(text.substr(first + 1, second - first - 1), 128)) return std::unexpected(Fault::malformed);
    auto out = read_line(text.substr(0, first));
    if (out) out->signature = text.substr(first + 1, second - first - 1);
    text.remove_prefix(second + 1);
    return out;
}

std::string line_of(const Statement& s) {
    Json out {{"v", openself::version}, {"kind", s.kind}};
    if (!s.from.empty()) out["from"] = s.from;
    if (s.term) out["term"] = *s.term;
    if (!s.to.empty()) out["to"] = s.to;
    if (!s.in.empty()) out["in"] = s.in;
    if (!s.before.empty()) out["before"] = s.before;
    out["when"] = s.when;
    if (s.until) out["until"] = *s.until;
    out["body"] = s.body;
    if (!s.parts.empty()) {
        out["parts"] = Json::array();
        for (const auto& p : s.parts) out["parts"].push_back({{"kind", p.kind}, {"size", p.size}, {"digest", p.digest}});
    }
    return out.dump(-1, ' ', false, Json::error_handler_t::replace);
}

// What the parser tells, as a value: no name twice, no deeper than is allowed. Each thing is put where it belongs once, so that
// a stranger's line takes as long as it is long: the parser's own way to be asked at each level looks through all that is around
// it each time.
class Strict {
public:
    Json out;

    bool null() { return put(nullptr); }
    bool boolean(bool value) { return put(value); }
    bool number_integer(std::int64_t value) { return put(value); }
    bool number_unsigned(std::uint64_t value) { return put(value); }
    bool number_float(double value, const std::string&) { return put(value); }
    bool string(std::string& value) { return put(std::move(value)); }
    bool binary(Json::binary_t&) { return false; }
    bool start_object(std::size_t) { return open(Json::object()); }
    bool start_array(std::size_t) { return open(Json::array()); }
    bool end_object() { return open_.pop_back(), true; }
    bool end_array() { return open_.pop_back(), true; }
    bool key(std::string& name) {
        name_ = name;
        return open_.back().names.insert(std::move(name)).second;
    }
    template <class E>
    bool parse_error(std::size_t, const std::string&, const E&) { return false; }

private:
    struct Open {
        Json*                 at;
        std::set<std::string> names;    // of an object
    };
    std::vector<Open> open_;
    std::string       name_;

    Json* place(Json&& value) {
        if (open_.empty()) return out = std::move(value), &out;
        auto& in = *open_.back().at;
        if (in.is_array()) return in.push_back(std::move(value)), &in.back();
        auto& all = in.get_ref<Json::object_t&>();
        all.push_back({std::move(name_), std::move(value)});
        return &all.back().second;
    }
    bool put(Json value) { return place(std::move(value)), true; }
    bool open(Json value) {
        if (open_.size() >= openself::deepest) return false;
        open_.push_back({place(std::move(value)), {}});
        return true;
    }
};

}  // namespace

Json read_object(std::string_view text) {
    Strict all;
    return Json::sax_parse(text, &all) && all.out.is_object() ? std::move(all.out) : Json(Json::value_t::discarded);
}

std::optional<std::int64_t> number_in(const Json& object, const char* name) {
    const auto it = object.find(name);
    if (it == object.end() || !it->is_number_unsigned()) return std::nullopt;
    const auto value = it->get<std::uint64_t>();
    return value > static_cast<std::uint64_t>(openself::greatest) ? std::nullopt : std::optional{static_cast<std::int64_t>(value)};
}

std::optional<std::string> text_in(const Json& object, const char* name) {
    const auto it = object.find(name);
    return it != object.end() && it->is_string() ? std::optional{it->get<std::string>()} : std::nullopt;
}

Result<Statement> read(std::string_view text) {
    auto out = next_of(text);
    if (out && !text.empty()) return std::unexpected(Fault::malformed);
    return out;
}

Result<std::vector<Statement>> read_all(std::string_view text) {
    std::vector<Statement> out;
    while (!text.empty()) {
        auto one = next_of(text);
        if (!one) return std::unexpected(one.error());
        out.push_back(std::move(*one));
    }
    return out;
}

std::string signed_line(std::string_view line, const Signer& by) {
    const auto signature = by.sign(std::format("{}{}", openself::signed_as, line));
    return signature.empty() ? std::string{} : std::format("{}\n{}\n", line, signature);
}

std::optional<Statement> signed_by(Statement what, const Signer& by) {
    const auto text = signed_line(line_of(what), by);
    if (text.empty()) return std::nullopt;
    auto out = read(text);    // what is not taken by others is not given to them
    return out ? std::optional{std::move(*out)} : std::nullopt;
}

}  // namespace luban::oself
