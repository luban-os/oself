// luban.oself.shares: so many things and so much room, shared by those they came from. What is over it is taken from whoever
// brought most: a thousand names that came through one neighbour have that neighbour's share (openanet 4.4, openferry 8.4).
export module luban.oself.shares;

import std;

export namespace luban::oself {

class Shares {
public:
    explicit Shares(std::size_t most, std::uint64_t room = std::numeric_limits<std::uint64_t>::max()) : most_(most), room_(room) {}

    // One more that came by `from`; gives the keys of those that had to go for it, which may be itself. One that is held
    // already is the same one, by whomever it comes.
    std::vector<std::string> put(std::string key, std::string from, std::uint64_t size = 1);
    bool                     holds(std::string_view key) const { return by_.contains(key); }
    void                     drop(std::string_view key);
    std::size_t              size() const { return by_.size(); }
    std::uint64_t            room() const { return used_; }
    std::size_t              size_of(std::string_view from) const;

private:
    struct One {
        std::string   from;
        std::uint64_t size { 0 };
    };
    struct Its {
        std::vector<std::string> keys;    // the last one last
        std::uint64_t            room { 0 };
    };
    std::size_t                              most_;
    std::uint64_t                            room_, used_ { 0 };
    std::map<std::string, One, std::less<>> by_;
    std::map<std::string, Its, std::less<>> of_;
};

}  // namespace luban::oself

module :private;

namespace luban::oself {

std::vector<std::string> Shares::put(std::string key, std::string from, std::uint64_t size) {
    if (!by_.try_emplace(key, One{from, size}).second) return {};
    auto& its = of_[std::move(from)];
    its.keys.push_back(std::move(key));
    its.room += size;
    used_ += size;
    std::vector<std::string> gone;
    while (!by_.empty() && (by_.size() > most_ || used_ > room_)) {
        // Of what there is too much of: things, or room.
        const bool many = by_.size() > most_;
        const auto most = std::ranges::max_element(of_, {}, [many](const auto& one) { return many ? static_cast<std::uint64_t>(one.second.keys.size()) : one.second.room; });
        gone.push_back(most->second.keys.back());
        drop(std::string{gone.back()});
    }
    return gone;
}

void Shares::drop(std::string_view key) {
    const auto at = by_.find(key);
    if (at == by_.end()) return;
    const auto its = of_.find(at->second.from);
    std::erase(its->second.keys, key);
    its->second.room -= at->second.size;
    used_ -= at->second.size;
    if (its->second.keys.empty()) of_.erase(its);
    by_.erase(at);
}

std::size_t Shares::size_of(std::string_view from) const {
    const auto at = of_.find(from);
    return at == of_.end() ? 0 : at->second.keys.size();
}

}  // namespace luban::oself
