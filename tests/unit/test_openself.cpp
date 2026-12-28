// oself against openself: its vectors, and what they cannot say of an implementation.
import std;
import luban.oself;
import openself.conformance;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace oself = luban::oself;
using oself::Fault;

namespace {

class Oself final : public openself::conformance::Implementation {
public:
    template <class T>
    using Result = openself::conformance::Result<T>;

    std::string sign(std::string_view line, std::span<const unsigned char, 32> seed) override {
        oself::Bytes32 own {};
        std::ranges::copy(seed, own.begin());
        return oself::signed_line(line, oself::signer(own));
    }
    Result<std::string> keys(std::string_view text) override {
        return oself::KeyLine::read(text).transform([](const auto& line) { return line.name(); });
    }
    Result<std::string> statement(std::string_view text, std::string_view keys, std::int64_t now) override {
        const auto line = oself::KeyLine::read(keys);
        return oself::check(text, line ? &*line : nullptr, now).transform([](const auto& s) { return s.digest; });
    }
    Result<std::string> card(std::string_view text, std::int64_t now) override {
        return oself::read_card(text, now).transform([](const auto& card) { return card.name(); });
    }
    bool split(std::string_view one, std::string_view other) override { return oself::split(oself::read(one).value(), oself::read(other).value()); }
    Result<std::string> history(std::string_view self, std::string_view history) override {
        return oself::read_self(self, history).transform([](const auto& is) { return is.tip; }).transform_error([](const auto& broken) { return broken.fault; });
    }
};

constexpr std::int64_t kNow = 1'800'000'000'000, kHour = 3'600'000;

oself::Signer key_of(unsigned char n) {
    oself::Bytes32 seed {};
    seed.fill(n);
    return oself::signer(seed);
}

oself::KeyLine somebody(unsigned char n) { return oself::begin(openself::Subject::agent, key_of(n), key_of(n + 1).key, kNow).value(); }

std::string card_of(const oself::KeyLine& line, std::uint64_t n, unsigned char key, std::string called = "dev") {
    return oself::write_card(line, {.n = n, .called = std::move(called), .answers = {}}, kNow, std::chrono::hours{24}, key_of(key)).value().text();
}

std::string said_by(const oself::KeyLine& line, unsigned char key, std::string_view text, std::optional<std::int64_t> until = kNow + kHour) {
    return oself::signed_by({.kind = "say", .from = line.name(), .when = kNow, .until = until, .body = {{"text", text}}}, key_of(key)).value().text();
}

std::string_view fault_of(const auto& result) { return result ? "none" : openself::name_of(result.error()); }

}  // namespace

UTest Openself__TheVectorsHold{"Openself.TheVectorsHold", clause{"OSELF-CONFORMANCE"}, [] {
    Oself      it;
    const auto report = openself::conformance::check(it);
    expect(report.ok()) << (report.failed | std::views::join_with('\n') | std::ranges::to<std::string>());
    expect(gt(report.held, 60) && eq(report.left_out, 0));
}};

UTest Statement__WhatIsWrittenReadsAsItWas{"Statement.WhatIsWrittenReadsAsItWas", clause{"OSELF-STATEMENT"}, [] {
    const auto line = somebody(1);
    const oself::Statement what {.kind = "propose", .from = line.name(), .term = 3, .to = {std::string(64, 'a')}, .in = std::string(64, 'b'), .before = {std::string(64, 'c'), std::string(64, 'd')},
                                 .when = kNow, .until = kNow + kHour, .body = {{"text", "à bientôt\n\"\\"}, {"n", 7}}, .parts = {{"text/plain", 5, std::string(64, 'e')}}};
    const auto made = oself::signed_by(what, key_of(1));
    expect(fatal(made.has_value()));
    const auto read = oself::check(made->text(), &line, kNow);
    expect(fatal(read.has_value())) << fault_of(read);
    expect(read->kind == what.kind && read->from == what.from && read->term == what.term && read->to == what.to && read->in == what.in && read->before == what.before);
    expect(read->when == what.when && read->until == what.until && read->body == what.body && read->parts == what.parts && read->digest == made->digest);
    expect(!oself::signed_by({.kind = "Not A Kind", .from = line.name(), .when = kNow}, key_of(1))) << "what others refuse is not written";
    expect(!oself::signed_by(what, {.key = key_of(1).key, .sign = [](std::string_view) { return std::string{}; }})) << "whoever cannot sign now writes nothing";
    const auto both = oself::read_all(made->text() + made->text());
    expect(both && both->size() == 2u) << "a text may hold more than one";
    expect(eq(fault_of(oself::read(made->text() + made->text())), "malformed")) << "and one is one";
}};

UTest Keys__ALineGoesOnByThePromisedKeyAlone{"Keys.ALineGoesOnByThePromisedKeyAlone", clause{"OSELF-KEYS"}, [] {
    const auto line  = somebody(1);
    const auto later = oself::rotate(line, key_of(2), key_of(3).key, kNow + kHour);
    expect(fatal(later.has_value()));
    expect(later->name() == line.name() && later->key() == key_of(2).key && line.begins(*later) && !later->begins(line) && line.begins(line));
    expect(!oself::rotate(line, key_of(3), key_of(4).key, kNow)) << "nobody promised that one";
    expect(!oself::rotate(line, key_of(1), key_of(4).key, kNow)) << "whoever has the current key alone does not take the name";
    const auto before = said_by(line, 1, "hello", std::nullopt);
    expect(oself::check(before, &line, kNow).has_value());
    expect(eq(fault_of(oself::check(before, &*later, kNow)), "superseded"));
    expect(oself::check(before, &*later, kNow, true).has_value()) << "somebody else had it before";
    expect(eq(fault_of(oself::check(before, nullptr, kNow)), "author")) << "that it is not known is not that it is bad";
}};

UTest Card__TheLatestHolds{"Card.TheLatestHolds", clause{"OSELF-CARD"}, [] {
    using Took      = oself::Known::Took;
    const auto line = somebody(1);
    oself::Known known {oself::read_card(card_of(line, 3, 1), kNow).value()};
    expect(known.take(card_of(line, 3, 1), kNow) == Took::same);
    expect(known.take(card_of(line, 2, 1, "older"), kNow) == Took::older && known.card().called == "dev");
    expect(known.take(card_of(line, 4, 1, "newer"), kNow) == Took::anew && known.card().called == "newer");
    expect(eq(fault_of(known.take(card_of(somebody(9), 5, 9), kNow)), "author"));
    // With another key, whatever its number; and one with the key before it brings nothing any more.
    const auto later = oself::rotate(line, key_of(2), key_of(3).key, kNow).value();
    expect(known.take(card_of(later, 1, 2, "rotated"), kNow) == Took::anew && known.card().called == "rotated");
    expect(known.take(card_of(line, 9, 1), kNow) == Took::older && known.card().called == "rotated");
    const auto again = oself::Known::read(known.text());
    expect(again && again->text() == known.text() && again->card().called == "rotated") << "what is kept reads as it was";
}};

// A node that was copied whole: both go on under one name, until its next key says which of them it is.
UTest Card__TwoOfOnePlaceAreRefusedUntilTheNextKeySays{"Card.TwoOfOnePlaceAreRefusedUntilTheNextKeySays", clause{"OSELF-SPLIT"}, [] {
    const auto line = somebody(1);
    oself::Known known {oself::read_card(card_of(line, 3, 1, "one"), kNow).value()};
    const auto   mine = said_by(line, 1, "before the split was seen", std::nullopt), its = said_by(line, 1, "of the copy", std::nullopt);
    expect(known.check(mine, kNow).has_value());
    expect(eq(fault_of(known.take(card_of(line, 3, 1, "the copy"), kNow)), "split"));
    expect(known.split().has_value() && known.split()->first != known.split()->second) << "both are kept as the proof";
    for (const auto n : {4u, 5u}) expect(eq(fault_of(known.take(card_of(line, n, 1), kNow)), "split")) << "neither goes on";
    expect(eq(fault_of(known.check(mine, kNow)), "split"));
    known = oself::Known::read(known.text()).value();
    expect(eq(fault_of(known.check(mine, kNow)), "split")) << "that is not forgotten";
    const auto digest = oself::read(mine)->digest;
    const auto later  = oself::rotate(line, key_of(2), key_of(3).key, kNow, std::array{digest}).value();
    expect(known.take(card_of(later, 4, 2, "one"), kNow) == oself::Known::Took::anew);
    expect(known.check(said_by(later, 2, "after"), kNow).has_value());
    expect(known.check(mine, kNow).has_value()) << "the rotation says that it holds";
    expect(eq(fault_of(known.check(its, kNow)), "superseded")) << "and of the copy's nothing does";
    // Two rotations after one statement: whoever has both keys is as much the subject as it is.
    const auto other = oself::rotate(line, key_of(2), key_of(7).key, kNow + 1).value();
    expect(eq(fault_of(known.take(card_of(other, 9, 2), kNow)), "split"));
}};

UTest Card__TwoTipsOfOneLengthAreASplit{"Card.TwoTipsOfOneLengthAreASplit", clause{"OSELF-SPLIT"}, [] {
    const auto line = somebody(1);
    oself::Known known {oself::read_card(card_of(line, 1, 1), kNow).value()};
    const auto tip = [&](std::uint64_t n, char last) { return oself::signed_by({.kind = "tip", .from = line.name(), .when = kNow, .body = {{"n", n}, {"tip", std::string(64, last)}}}, key_of(1)).value().text(); };
    expect(known.take_tip(tip(5, 'a'), kNow) == oself::Known::Took::anew && known.take_tip(tip(4, 'b'), kNow) == oself::Known::Took::older);
    expect(known.take_tip(tip(6, 'c'), kNow) == oself::Known::Took::anew);
    expect(eq(fault_of(known.take_tip(tip(6, 'd'), kNow)), "split"));
}};

UTest Heard__WhatComesAgainIsKnownAsLongAsItMay{"Heard.WhatComesAgainIsKnownAsLongAsItMay", clause{"OSELF-HEARD"}, [] {
    oself::Heard heard;
    expect(heard.anew("a", kNow + kHour, kNow) && !heard.anew("a", kNow + kHour, kNow + 1));
    for (int i = 0; i < 1000; ++i) expect(heard.anew(std::to_string(i), kNow + kHour, kNow));
    expect(heard.anew("later", kNow + 3 * kHour, kNow + 2 * kHour) && heard.size() == 1u) << "what has expired is forgotten";
}};

UTest Self__AHistoryGoesOnAndIsTold{"Self.AHistoryGoesOnAndIsTold", clause{"OSELF-SELF"}, [] {
    const auto head = oself::written(oself::Head{.number = std::string(32, '1'), .origin = "made", .by = "person:alice", .when = kNow, .parent = {}, .parent_tip = {}});
    std::string history = oself::written(oself::first_entry(head, oself::Entry::Kind::fact, "made", {{"name", "dev"}}, kNow)) + "\n";
    const auto held = oself::read_self(head, history).value();
    expect(eq(held.name(), "dev") && held.subject().empty());
    history += oself::written(oself::next_entry(held, oself::Entry::Kind::fact, "named", {{"name", std::string(64, 'f')}}, kNow)) + "\n";
    const auto longer = oself::read_self(head, history).value();
    expect(eq(longer.subject(), std::string(64, 'f')) && eq(longer.name(), "dev") && eq(longer.history.size(), 2u));
    expect(oself::stands(longer, held) == oself::Stands::goes_on && oself::stands(held, longer) == oself::Stands::begins && oself::stands(held, held) == oself::Stands::begins);
    const auto apart = oself::read_self(head, oself::written(held.history.front()) + "\n" + oself::written(oself::next_entry(held, oself::Entry::Kind::fact, "renamed", {{"name", "other"}}, kNow)) + "\n").value();
    expect(oself::stands(apart, longer) == oself::Stands::apart);
    const auto broken = oself::read_self(head, history + "{}\n");
    expect(!broken && broken.error().line == 3u && broken.error().fault == Fault::malformed);
}};

// Whatever comes from outside, reading it says so and nothing else happens.
UTest Statement__NoTextEndsTheReader{"Statement.NoTextEndsTheReader", clause{"OSELF-STATEMENT"}, [] {
    const auto      line = somebody(1);
    const auto      good = said_by(line, 1, "hello"), card = card_of(line, 1, 1);
    std::mt19937_64 random {20261227};
    int             taken = 0;
    for (int i = 0; i < 20'000; ++i) {
        std::string text = i % 2 == 0 ? good : card;
        for (auto n = random() % 4 + 1; n > 0 && !text.empty(); --n) {
            const auto at = random() % text.size();
            switch (random() % 4) {
                case 0: text[at] = static_cast<char>(random()); break;
                case 1: text.erase(at, random() % 40 + 1); break;
                case 2: text.insert(at, text.substr(random() % text.size(), random() % 40)); break;
                default: text.insert(at, 1, "{}[]\",:\n0"[random() % 9]);
            }
        }
        if (text == good || text == card) continue;
        taken += oself::check(text, &line, kNow).has_value() + oself::read_card(text, kNow).has_value() + oself::KeyLine::read(text).has_value();
        static_cast<void>(oself::read_self(text, text));
        static_cast<void>(oself::Known::read(text));
    }
    expect(eq(taken, 0)) << "one that was changed is not good";
}};

// A stranger's line costs whoever reads it as much as it is long, whatever is in it.
UTest Statement__AWideLineIsReadInItsOwnTime{"Statement.AWideLineIsReadInItsOwnTime", clause{"OSELF-STATEMENT"}, [] {
    const auto many = [](std::string_view first, std::string_view last, auto&& one) {
        std::string out {first};
        for (int i = 0; out.size() + 20 < openself::longest; ++i) out += std::format("{}{}", i == 0 ? "" : ",", one(i));
        return out + std::string{last};
    };
    const auto of = [](std::string line) { return line + "\n" + std::string(128, '0') + "\n"; };
    for (const auto& line : {many("{\"a\":[", "]}", [](int) { return "{}"; }), many("{\"a\":[", "]}", [](int) { return "[]"; }), many("{", "}", [](int i) { return std::format("\"{}\":0", i); }),
                             many("{", "}", [](int i) { return std::format("\"{}\":{{}}", i); })}) {
        const auto began = std::chrono::steady_clock::now();
        expect(!oself::read_object(line).is_discarded());
        expect(eq(fault_of(oself::read(of(line))), "malformed"));
        const auto took = std::chrono::steady_clock::now() - began;
        expect(took < std::chrono::milliseconds{250}) << line.substr(0, 20) << ' ' << std::chrono::duration_cast<std::chrono::milliseconds>(took);
    }
}};

// So many names as one makes, they are one neighbour's; and room is shared as things are.
UTest Oself__WhoBringsMostLosesFirst{"Oself.WhoBringsMostLosesFirst", clause{"OSELF-SHARES"}, [] {
    oself::Shares shares{100};
    for (int i = 0; i < 10; ++i) expect(shares.put(std::format("honest {}", i), "neighbour").empty());
    for (int i = 0; i < 10'000; ++i) static_cast<void>(shares.put(std::format("made {}", i), "the one that brought them"));
    expect(eq(shares.size(), 100uz) && eq(shares.size_of("neighbour"), 10uz));
    expect(eq(shares.put("made too many", "the one that brought them"), std::vector<std::string>{"made too many"}));
    expect(shares.put("honest 3", "somebody else").empty() && eq(shares.size_of("somebody else"), 0uz));    // it is held already

    oself::Shares room{1000, 100};
    expect(room.put("small", "one", 10).empty());
    for (const auto* large : {"a", "b"}) expect(room.put(large, "other", 45).empty());
    expect(eq(room.put("more", "one", 20), std::vector<std::string>{"b"}) && eq(room.room(), 75u));
    room.drop("a");
    expect(eq(room.room(), 30u) && !room.holds("a") && room.holds("small"));
    expect(eq(room.put("larger than all there is", "one", 200).size(), 1uz) && room.holds("small"));
}};
