// luban.oself.keys: the key line of a subject (openself 2), and whether a statement is good by it (3.5, 4, 6).
export module luban.oself.keys;

import std;
export import luban.oself.statement;

export namespace luban::oself {

// A subject's inception and rotations, each following the one before it.
class KeyLine {
public:
    static Result<KeyLine> read(std::string_view text);

    const std::string&            name() const { return line_.front().digest; }
    openself::Subject             subject() const { return subject_; }
    const std::string&            key() const { return keys_.back(); }    // the current one
    std::span<const std::string>  keys() const { return keys_; }
    std::span<const Statement>    statements() const { return line_; }
    std::string                   text() const;
    // Whether `other` is this one or goes on from it.
    bool begins(const KeyLine& other) const;

private:
    std::vector<Statement>   line_;
    std::vector<std::string> keys_;
    openself::Subject        subject_ { openself::Subject::person };
};

// The first statement of a subject; `more`: `was`, `parent`. Nothing where it cannot be signed.
std::optional<KeyLine> begin(openself::Subject subject, const Signer& first, std::string_view next_key, std::int64_t now, Json more = Json::object());
// The line with the key it promised; `holds`: after a split, the statements that hold.
std::optional<KeyLine> rotate(const KeyLine& line, const Signer& promised, std::string_view next_key, std::int64_t now, std::span<const std::string> holds = {});

// Whether a statement is good, by the key line of its author; none: it is not known. `seen`: somebody other than its
// author had it before the key that signed it was replaced (4.4).
Result<Statement> check(std::string_view text, const KeyLine* author, std::int64_t now, bool seen = false);
Result<Statement> check(Statement statement, const KeyLine* author, std::int64_t now, bool seen = false);

// Whether two good statements claim one place (6.1).
bool split(const Statement& one, const Statement& other);

}  // namespace luban::oself

module :private;

namespace luban::oself {

namespace {

// The key a statement of a key line states, where it says all it has to.
std::optional<std::string> key_in(const Statement& s) {
    const auto key = text_in(s.body, "key"), next = text_in(s.body, "next");
    return key && next && openself::is_hex(*key, 64) && openself::is_digest(*next) ? key : std::nullopt;
}

std::string digest_of(std::string_view key) {
    const auto raw = bytes32(key);
    return raw ? sha256({reinterpret_cast<const char*>(raw->data()), raw->size()}) : std::string{};
}

bool signed_with(const Statement& s, std::string_view key) { return verify(key, std::format("{}{}", openself::signed_as, s.line), s.signature); }

}  // namespace

Result<KeyLine> KeyLine::read(std::string_view text) {
    auto all = read_all(text);
    if (!all) return std::unexpected(all.error());
    if (all->empty()) return std::unexpected(Fault::malformed);
    KeyLine out;
    for (auto& s : *all) {
        const auto key = key_in(s);
        if (out.line_.empty()) {
            const auto word    = text_in(s.body, "subject");
            const auto subject = word ? openself::subject(*word) : std::nullopt;
            if (s.kind != openself::kind::inception || !key || !subject) return std::unexpected(Fault::malformed);
            out.subject_ = *subject;
        } else {
            const auto& last = out.line_.back();
            if (s.kind != openself::kind::rotation || !key || s.from != out.name() || s.before != std::vector{last.digest} || digest_of(*key) != text_in(last.body, "next"))
                return std::unexpected(Fault::key);
        }
        if (!signed_with(s, *key)) return std::unexpected(Fault::signature);
        out.keys_.push_back(*key);
        out.line_.push_back(std::move(s));
    }
    return out;
}

std::string KeyLine::text() const {
    std::string out;
    for (const auto& s : line_) out += s.text();
    return out;
}

bool KeyLine::begins(const KeyLine& other) const {
    return line_.size() <= other.line_.size() && std::ranges::equal(line_, other.line_ | std::views::take(line_.size()), {}, &Statement::digest, &Statement::digest);
}

std::optional<KeyLine> begin(openself::Subject subject, const Signer& first, std::string_view next_key, std::int64_t now, Json more) {
    Json body {{"subject", openself::name_of(subject)}, {"key", first.key}, {"next", digest_of(next_key)}};
    body.update(more);
    const auto made = signed_by({.kind = std::string{openself::kind::inception}, .when = now, .body = std::move(body)}, first);
    const auto line = made ? KeyLine::read(made->text()) : std::unexpected(Fault::signature);
    return line ? std::optional{*line} : std::nullopt;
}

std::optional<KeyLine> rotate(const KeyLine& line, const Signer& promised, std::string_view next_key, std::int64_t now, std::span<const std::string> holds) {
    Json body {{"key", promised.key}, {"next", digest_of(next_key)}};
    if (!holds.empty()) body["holds"] = holds;
    const auto made = signed_by({.kind = std::string{openself::kind::rotation}, .from = line.name(), .before = {line.statements().back().digest}, .when = now, .body = std::move(body)}, promised);
    const auto out  = made ? KeyLine::read(line.text() + made->text()) : std::unexpected(Fault::signature);
    return out ? std::optional{*out} : std::nullopt;
}

Result<Statement> check(Statement s, const KeyLine* author, std::int64_t now, bool seen) {
    if (!author || s.from != author->name()) return std::unexpected(Fault::author);
    const auto keys = author->keys();
    const auto by   = std::ranges::find_if(keys, [&](const auto& key) { return signed_with(s, key); });
    if (by == keys.end()) return std::unexpected(Fault::signature);
    if (by + 1 != keys.end() && !seen) return std::unexpected(Fault::superseded);
    if (s.until && now > *s.until + openself::apart.count()) return std::unexpected(Fault::expired);
    return s;
}

Result<Statement> check(std::string_view text, const KeyLine* author, std::int64_t now, bool seen) {
    auto s = read(text);
    return s ? check(std::move(*s), author, now, seen) : s;
}

bool split(const Statement& one, const Statement& other) {
    if (one.from != other.from || one.kind != other.kind || one.digest == other.digest) return false;
    if (one.kind == openself::kind::rotation) return one.before == other.before;
    const auto n = number_in(one.body, "n");
    if (!n || n != number_in(other.body, "n")) return false;
    if (one.kind == openself::kind::tip) return text_in(one.body, "tip") != text_in(other.body, "tip");
    return one.kind == openself::kind::card;
}

}  // namespace luban::oself
