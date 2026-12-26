// luban.oself.crypto: the primitives of openself, SHA-256 and Ed25519, as libsodium has them. Nothing else in this library
// knows which library that is. What uses libsodium beside it calls `ready` first.
export module luban.oself.crypto;

import std;

export namespace luban::oself {

using Bytes32 = std::array<unsigned char, 32>;

// libsodium with the random numbers of openkal: the ones it finds by itself in an image are in a file that not every
// system has. Once, before anything of it is used.
void ready();

std::string sha256(std::string_view data);                            // 64 lowercase hexadecimal digits
std::string hex(std::span<const unsigned char> bytes);
std::optional<Bytes32> bytes32(std::string_view hex);                  // nothing where it is no such text

// A key pair from its seed (RFC 8032), 32 bytes nobody else has.
Bytes32     public_of(const Bytes32& seed);
std::string sign(const Bytes32& seed, std::string_view text);          // 128 lowercase hexadecimal digits
bool        verify(std::string_view key, std::string_view text, std::string_view signature);

// Whoever holds a key, as whoever writes statements sees them: it signs what it is given and gives the key to nobody.
struct Signer {
    std::string                                   key;      // the public one
    std::function<std::string(std::string_view)> sign;     // 128 digits; empty where it cannot now
};
Signer signer(const Bytes32& seed);    // of a key that is at hand: a test, a program that keeps its own

}  // namespace luban::oself

module :private;

import mcpplibs.mwrap.libsodium;
import mcpplibs.os.random;

namespace luban::oself {

namespace {

namespace sodium = mcpplibs::mwrap::libsodium::macros;

void fill(void* const into, const std::size_t size) {
    if (!mcpplibs::os::random::fill(std::span{static_cast<std::byte*>(into), size})) std::abort();    // nothing that is made without them is safe
}

const unsigned char* raw(std::string_view text) { return reinterpret_cast<const unsigned char*>(text.data()); }

template <std::size_t N>
std::optional<std::array<unsigned char, N>> bytes_of(std::string_view text) {
    std::array<unsigned char, N> out {};
    if (text.size() != 2 * N || text.find_first_not_of("0123456789abcdef") != text.npos) return std::nullopt;
    for (std::size_t i = 0; i < N; ++i) std::from_chars(text.data() + 2 * i, text.data() + 2 * i + 2, out[i], 16);
    return out;
}

}  // namespace

void ready() {
    static const bool made = [] {
        static randombytes_implementation source {
            .implementation_name = [] { return "openkal"; },
            .random = [] { std::uint32_t out = 0; fill(&out, sizeof out); return out; },
            .stir = nullptr, .uniform = nullptr, .buf = fill, .close = nullptr};
        return randombytes_set_implementation(&source) == 0 && sodium_init() >= 0;
    }();
    if (!made) std::abort();
}

std::string hex(std::span<const unsigned char> bytes) {
    std::string out;
    out.reserve(2 * bytes.size());
    for (const auto b : bytes) {
        out += "0123456789abcdef"[b >> 4];
        out += "0123456789abcdef"[b & 15];
    }
    return out;
}

std::optional<Bytes32> bytes32(std::string_view text) { return bytes_of<32>(text); }

std::string sha256(std::string_view data) {
    ready();
    std::array<unsigned char, sodium::crypto_hash_sha256_BYTES> out {};
    crypto_hash_sha256(out.data(), raw(data), data.size());
    return hex(out);
}

Bytes32 public_of(const Bytes32& seed) {
    ready();
    Bytes32 key {};
    std::array<unsigned char, sodium::crypto_sign_SECRETKEYBYTES> secret {};
    crypto_sign_seed_keypair(key.data(), secret.data(), seed.data());
    sodium_memzero(secret.data(), secret.size());
    return key;
}

std::string sign(const Bytes32& seed, std::string_view text) {
    ready();
    Bytes32 key {};
    std::array<unsigned char, sodium::crypto_sign_SECRETKEYBYTES> secret {};
    std::array<unsigned char, sodium::crypto_sign_BYTES> out {};
    crypto_sign_seed_keypair(key.data(), secret.data(), seed.data());
    crypto_sign_detached(out.data(), nullptr, raw(text), text.size(), secret.data());
    sodium_memzero(secret.data(), secret.size());
    return hex(out);
}

bool verify(std::string_view key, std::string_view text, std::string_view signature) {
    ready();
    const auto k = bytes_of<32>(key);
    const auto s = bytes_of<64>(signature);
    return k && s && crypto_sign_verify_detached(s->data(), raw(text), text.size(), k->data()) == 0;
}

Signer signer(const Bytes32& seed) {
    return {.key = hex(public_of(seed)), .sign = [seed](std::string_view text) { return sign(seed, text); }};
}

}  // namespace luban::oself
