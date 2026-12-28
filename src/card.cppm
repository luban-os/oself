// luban.oself.card: what a subject says of itself (openself 5), and what is known of one whose cards come one after another
// (6): the latest of them, and that it said two things in one place.
export module luban.oself.card;

import std;
export import luban.oself.keys;

export namespace luban::oself {

struct Card {
    Statement                statement;
    KeyLine                  keys;
    std::uint64_t            n { 0 };
    std::vector<std::string> reads;
    std::string              called, answers;       // empty: it does not say; it answers itself
    bool                     introduce { false };

    const std::string& name() const { return keys.name(); }
};
// Good by the key line in it, which is all a card needs.
Result<Card> read_card(std::string_view text, std::int64_t now);
Result<Card> read_card(Statement statement, std::int64_t now);

// `more`: what others define, where it can be reached and what a letter is sealed with; the members of 5.2 are not in it.
struct Says {
    std::uint64_t n { 1 };
    std::string   called, answers;
    bool          introduce { false };
    Json          more = Json::object();
};
std::optional<Statement> write_card(const KeyLine& keys, const Says& says, std::int64_t now, std::chrono::milliseconds good_for, const Signer& by);

// One subject, as whoever writes to it knows it.
class Known {
public:
    explicit Known(Card card) : card_(std::move(card)) {}
    // What was kept (`text`); nothing where it does not read. That a card has expired since is no reason to lose it.
    static std::optional<Known> read(std::string_view text);
    std::string                 text() const;

    const Card&        card() const { return card_; }
    const std::string& name() const { return card_.name(); }
    // It said two things in one place, and no rotation ended that: what both were, as the proof.
    const std::optional<std::pair<std::string, std::string>>& split() const { return split_; }

    enum class Took : std::uint8_t { anew, same, older };
    // A card of it, or a tip: the latest holds. Another one in the place of the latest is a split, and is said as one.
    Result<Took>      take(std::string_view card, std::int64_t now);
    Result<Took>      take_tip(std::string_view tip, std::int64_t now);
    // A statement of it. `seen`: somebody else had it before a key was replaced.
    Result<Statement> check(std::string_view text, std::int64_t now, bool seen = false) const;

private:
    bool split_holds() const { return split_ && split_key_ == card_.keys.key(); }
    std::unexpected<Fault> say_split(std::string one, std::string other);

    Card                                             card_;
    std::optional<Statement>                         tip_;
    std::optional<std::pair<std::string, std::string>> split_;
    std::string                                      split_key_;    // the key that signed both
};

// The digests of what was delivered, each for as long as it may come again (4.3).
class Heard {
public:
    // Whether it comes for the first time; it is remembered until `until`.
    bool        anew(std::string_view digest, std::int64_t until, std::int64_t now);
    std::size_t size() const { return until_.size(); }

private:
    std::map<std::string, std::int64_t, std::less<>> until_;
    std::int64_t                                     looked_ { 0 };
};

}  // namespace luban::oself

module :private;

namespace luban::oself {

Result<Card> read_card(Statement s, std::int64_t now) {
    const auto n    = number_in(s.body, "n");
    const auto keys = text_in(s.body, "keys");
    const auto reads = s.body.find("reads");
    if (s.kind != openself::kind::card || !s.until || !n || *n == 0 || !keys || reads == s.body.end() || !reads->is_array()) return std::unexpected(Fault::malformed);
    auto line = KeyLine::read(*keys);
    if (!line) return std::unexpected(line.error());
    auto good = check(std::move(s), &*line, now);
    if (!good) return std::unexpected(good.error());
    Card out {.statement = std::move(*good), .keys = std::move(*line), .n = static_cast<std::uint64_t>(*n), .reads = {}, .called = {}, .answers = {}};
    const auto& body = out.statement.body;
    for (const auto& one : body["reads"])
        if (one.is_string()) out.reads.push_back(one.get<std::string>());
    out.called  = text_in(body, "called").value_or("");
    out.answers = text_in(body, "answers").value_or("");
    if (!out.answers.empty() && !openself::is_name(out.answers)) return std::unexpected(Fault::malformed);
    const auto introduce = body.find("introduce");
    out.introduce        = introduce != body.end() && introduce->is_boolean() && introduce->get<bool>();
    return out;
}

Result<Card> read_card(std::string_view text, std::int64_t now) {
    auto s = read(text);
    return s ? read_card(std::move(*s), now) : std::unexpected(s.error());
}

std::optional<Statement> write_card(const KeyLine& keys, const Says& says, std::int64_t now, std::chrono::milliseconds good_for, const Signer& by) {
    Json body {{"n", says.n}, {"keys", keys.text()}, {"reads", {openself::version}}};
    if (!says.called.empty()) body["called"] = says.called;
    if (!says.answers.empty()) body["answers"] = says.answers;
    if (says.introduce) body["introduce"] = true;
    for (auto it = says.more.begin(); it != says.more.end(); ++it)
        if (!body.contains(it.key())) body[it.key()] = it.value();
    return signed_by({.kind = std::string{openself::kind::card}, .from = keys.name(), .when = now, .until = now + good_for.count(), .body = std::move(body)}, by);
}

std::optional<Known> Known::read(std::string_view text) {
    const auto json = Json::parse(text, nullptr, false);
    const auto card = json.is_object() ? text_in(json, "card") : std::nullopt;
    const auto said = card ? oself::read(*card) : std::unexpected(Fault::malformed);
    if (!said) return std::nullopt;
    auto good = read_card(*said, said->when);
    if (!good) return std::nullopt;
    Known out {std::move(*good)};
    if (const auto tip = text_in(json, "tip"))
        if (auto t = oself::read(*tip)) out.tip_ = std::move(*t);
    if (const auto both = json.find("split"); both != json.end() && both->is_array() && both->size() == 3) {
        out.split_     = {(*both)[0].get<std::string>(), (*both)[1].get<std::string>()};
        out.split_key_ = (*both)[2].get<std::string>();
    }
    return out;
}

std::string Known::text() const {
    Json out {{"card", card_.statement.text()}};
    if (tip_) out["tip"] = tip_->text();
    if (split_) out["split"] = {split_->first, split_->second, split_key_};
    return out.dump();
}

std::unexpected<Fault> Known::say_split(std::string one, std::string other) {
    split_     = {std::move(one), std::move(other)};
    split_key_ = card_.keys.key();
    return std::unexpected(Fault::split);
}

Result<Known::Took> Known::take(std::string_view text, std::int64_t now) {
    auto next = read_card(text, now);
    if (!next) return std::unexpected(next.error());
    if (next->name() != name()) return std::unexpected(Fault::author);
    if (next->statement.digest == card_.statement.digest) return Took::same;
    if (!card_.keys.begins(next->keys)) {
        if (next->keys.begins(card_.keys)) return Took::older;
        return say_split(card_.keys.text(), next->keys.text());    // two rotations after one statement
    }
    const bool rotated = next->keys.key() != card_.keys.key();
    if (split_holds() && !rotated) return std::unexpected(Fault::split);
    if (oself::split(card_.statement, next->statement) && !rotated) return say_split(card_.statement.text(), next->statement.text());
    if (next->n <= card_.n && !rotated) return Took::older;
    card_ = std::move(*next);
    return Took::anew;
}

Result<Known::Took> Known::take_tip(std::string_view text, std::int64_t now) {
    auto next = check(text, now);
    if (!next) return std::unexpected(next.error());
    const auto n = number_in(next->body, "n");
    if (next->kind != openself::kind::tip || !n || !text_in(next->body, "tip")) return std::unexpected(Fault::malformed);
    if (tip_ && oself::split(*tip_, *next)) return say_split(tip_->text(), next->text());
    if (tip_ && number_in(tip_->body, "n").value_or(0) >= *n) return next->digest == tip_->digest ? Took::same : Took::older;
    tip_ = std::move(*next);
    return Took::anew;
}

Result<Statement> Known::check(std::string_view text, std::int64_t now, bool seen) const {
    auto s = oself::read(text);
    if (!s) return s;
    // What a rotation says holds of what was signed before it (6.3).
    for (const auto& r : card_.keys.statements())
        if (const auto holds = r.body.find("holds"); holds != r.body.end() && holds->is_array()) seen = seen || std::ranges::contains(*holds, Json(s->digest));
    auto good = oself::check(std::move(*s), &card_.keys, now, seen);
    if (good && split_holds() && verify(split_key_, std::format("{}{}", openself::signed_as, good->line), good->signature)) return std::unexpected(Fault::split);
    return good;
}

bool Heard::anew(std::string_view digest, std::int64_t until, std::int64_t now) {
    // Looked through once in a while, and not at each.
    if (now - looked_ > 60'000 || now < looked_) {
        std::erase_if(until_, [&](const auto& one) { return one.second + openself::apart.count() < now; });
        looked_ = now;
    }
    return until_.try_emplace(std::string{digest}, until).second;
}

}  // namespace luban::oself
