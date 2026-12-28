// luban.oself.self: the self of an agent as text (openself 7): a head that is written once, and a history that is only ever
// added to, each line saying which one it follows. Where they are kept, and what goes with them, is a system's matter.
export module luban.oself.self;

import std;
export import luban.oself.statement;

export namespace luban::oself {

// A line of a history. It says what changed, by number and name; what was said or done is kept elsewhere.
struct Entry {
    enum class Kind : std::uint8_t {
        fact,       // the system saw it
        meaning     // the agent made it so
    };
    std::uint64_t n { 0 };
    std::string   before;    // the digest of the line before; of the first one, of the head
    std::int64_t  when { 0 };
    Kind          kind { Kind::fact };
    std::string   what;      // a word: `made`, `named`, `learnt`, `forgot`, `skill`, `forked`, `renamed`
    Json          with;      // an object
};
std::string written(const Entry& entry);    // without its line feed

struct Self {
    std::string        number;                // 32 hexadecimal digits
    std::string        origin;                // `made`, `forked`, `brought`
    std::string        parent, parent_tip;    // of one that was forked: whose number, and how far that had come
    std::string        by;
    std::int64_t       when { 0 };
    std::vector<Entry> history;
    std::string        tip;                   // the digest of the last line

    std::string name() const;       // as the history says it was called last
    std::string subject() const;    // its name as a subject (openself 2.3); empty: it has none yet
};

// What does not follow or does not read, and in which line of the history (0: the head).
struct Broken {
    Fault         fault { Fault::malformed };
    std::uint64_t line { 0 };
};

struct Head {
    std::string  number, origin, by;
    std::int64_t when { 0 };
    std::string  parent, parent_tip;
};
std::string written(const Head& head);

// A self from its two texts. A last line without its end was never written, and is left out.
std::expected<Self, Broken> read_self(std::string_view head, std::string_view history);
// The history as far as its lines have ended.
std::string_view            whole_lines(std::string_view history);
// The first line of a history, and the one after what `self` has.
Entry first_entry(std::string_view head, Entry::Kind kind, std::string_view what, Json with, std::int64_t when);
Entry next_entry(const Self& self, Entry::Kind kind, std::string_view what, Json with, std::int64_t when);

// How a copy stands to the one that is held (7.7): it goes on from it; it is a beginning of it, and brings nothing; it has
// gone its own way.
enum class Stands : std::uint8_t { goes_on, begins, apart };
Stands stands(const Self& copy, const Self& held);

}  // namespace luban::oself

module :private;

import nlohmann.json;

namespace luban::oself {

namespace {

constexpr std::string_view kKinds[]   = {"fact", "meaning"};
constexpr std::string_view kOrigins[] = {"made", "forked", "brought"};
constexpr std::string_view kVersions[] = {"0.1", "0.2"};

// The digest of the head as 7.2 takes it: the names in order and nothing between.
std::string digest_of_head(std::string_view head) {
    const auto json = nlohmann::json::parse(head, nullptr, false);
    return sha256(json.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace));
}

std::optional<Entry> read_entry(std::string_view line) {
    const auto json = read_object(line);
    if (!json.is_object()) return std::nullopt;
    const auto n = number_in(json, "n"), when = number_in(json, "when");
    const auto before = text_in(json, "before"), word = text_in(json, "kind"), what = text_in(json, "what");
    const auto with = json.find("with");
    const auto kind = word ? std::ranges::find(kKinds, *word) : std::end(kKinds);
    if (!n || !when || !before || kind == std::end(kKinds) || !what || what->empty() || with == json.end() || !with->is_object()) return std::nullopt;
    return Entry{.n = static_cast<std::uint64_t>(*n), .before = *before, .when = *when, .kind = static_cast<Entry::Kind>(kind - std::begin(kKinds)), .what = *what, .with = *with};
}

std::optional<Self> read_head(std::string_view head) {
    const auto json    = read_object(head);
    const auto version = json.is_object() ? text_in(json, "openself") : std::nullopt;
    if (!version || !std::ranges::contains(kVersions, *version)) return std::nullopt;
    const auto number = text_in(json, "number"), origin = text_in(json, "origin"), by = text_in(json, "by");
    const auto when   = number_in(json, "when");
    if (!number || !openself::is_hex(*number, 32) || !origin || !std::ranges::contains(kOrigins, *origin) || !by || !when) return std::nullopt;
    Self out {.number = *number, .origin = *origin, .parent = {}, .parent_tip = {}, .by = *by, .when = *when, .history = {}, .tip = {}};
    const auto parent = json.find("parent");
    if ((parent != json.end()) != (*origin == "forked")) return std::nullopt;
    if (parent != json.end()) {
        if (!parent->is_object()) return std::nullopt;
        out.parent     = text_in(*parent, "number").value_or("");
        out.parent_tip = text_in(*parent, "tip").value_or("");
        if (!openself::is_hex(out.parent, 32) || !openself::is_digest(out.parent_tip)) return std::nullopt;
    }
    return out;
}

}  // namespace

std::string written(const Entry& e) {
    const Json line {{"n", e.n}, {"before", e.before}, {"when", e.when}, {"kind", kKinds[std::to_underlying(e.kind)]}, {"what", e.what}, {"with", e.with}};
    return line.dump(-1, ' ', false, Json::error_handler_t::replace);
}

std::string written(const Head& h) {
    Json out {{"openself", openself::version}, {"number", h.number}, {"origin", h.origin}, {"by", h.by}, {"when", h.when}};
    if (!h.parent.empty()) out["parent"] = {{"number", h.parent}, {"tip", h.parent_tip}};
    return out.dump(2, ' ', false, Json::error_handler_t::replace) + "\n";
}

std::string Self::name() const {
    for (const auto& e : history | std::views::reverse)
        if (e.what == "made" || e.what == "renamed")
            if (const auto name = text_in(e.with, "name")) return *name;
    return {};
}

std::string Self::subject() const {
    for (const auto& e : history | std::views::reverse)
        if (e.what == "named") return text_in(e.with, "name").value_or("");
    return {};
}

std::string_view whole_lines(std::string_view history) { return history.substr(0, history.rfind('\n') + 1); }

std::expected<Self, Broken> read_self(std::string_view head, std::string_view history) {
    auto out = read_head(head);
    if (!out) return std::unexpected(Broken{});
    auto before = digest_of_head(head);
    history     = whole_lines(history);
    if (history.empty()) return std::unexpected(Broken{Fault::malformed, 1});
    while (!history.empty()) {
        const auto line = history.substr(0, history.find('\n'));
        history.remove_prefix(line.size() + 1);
        const auto n = out->history.size() + 1;
        auto       e = read_entry(line);
        if (!e) return std::unexpected(Broken{Fault::malformed, n});
        if (e->n != n || e->before != before) return std::unexpected(Broken{Fault::follows, n});
        before = sha256(line);
        out->history.push_back(std::move(*e));
    }
    out->tip = std::move(before);
    return std::move(*out);
}

Entry first_entry(std::string_view head, Entry::Kind kind, std::string_view what, Json with, std::int64_t when) {
    return {.n = 1, .before = digest_of_head(head), .when = when, .kind = kind, .what = std::string{what}, .with = std::move(with)};
}

Entry next_entry(const Self& self, Entry::Kind kind, std::string_view what, Json with, std::int64_t when) {
    return {.n = self.history.size() + 1, .before = self.tip, .when = when, .kind = kind, .what = std::string{what}, .with = std::move(with)};
}

Stands stands(const Self& copy, const Self& held) {
    // The line after the held one's last names it; so does its own last where they are the same.
    const auto after = [](const Self& longer, const Self& shorter) {
        const auto n = shorter.history.size();
        return longer.number == shorter.number && (longer.tip == shorter.tip || (longer.history.size() > n && longer.history[n].before == shorter.tip));
    };
    return after(held, copy) ? Stands::begins : after(copy, held) ? Stands::goes_on : Stands::apart;
}

}  // namespace luban::oself
