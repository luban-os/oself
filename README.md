# oself

Who says something, and how that is proved: names, signed statements, cards, and the history of a self.
[openself 0.2](https://github.com/openlifa/openself) as one C++23 library.

[![CI](https://github.com/luban-os/oself/actions/workflows/ci.yml/badge.svg)](https://github.com/luban-os/oself/actions/workflows/ci.yml)
[![License](https://img.shields.io/badge/license-Apache--2.0-green)](LICENSE)

```cpp
import luban.oself;
namespace oself = luban::oself;

auto me   = *oself::begin(openself::Subject::agent, key, next_key, now);    // me.name(): 64 digits, nobody issued them
auto said = *oself::signed_by({.kind = "say", .from = me.name(), .when = now, .until = now + 3'600'000,
                               .body = {{"text", "hello"}}}, key);
oself::check(said.text(), &me, now);                                        // the statement, or why it is not taken
```

| Module | What it answers |
|---|---|
| `luban.oself.statement` | what a statement says; one that is written and signed |
| `luban.oself.keys` | the key line of a subject; whether a statement is good by it; two statements in one place |
| `luban.oself.card` | what a subject says of itself, and which of its cards holds; what was heard before |
| `luban.oself.self` | the history of an agent's self, and how a copy stands to the one that is held |
| `luban.oself.shares` | how much of a bound is whose, where strangers bring things: who brought most loses first |
| `luban.oself.crypto` | SHA-256 and Ed25519, by libsodium |

## What it is not

- It keeps no secret key: whoever writes a statement brings a `Signer`.
- It reads no file, opens no connection, asks no clock and knows no system.
- It judges nobody: a good statement is one that was signed, not one that is true.

## Build and test

```bash
xlings install                          # the tools of xlings.toml
mcpp test                               # natively
mcpp test --target x86_64-openkal       # the same tests as an ok image
```

[AGENTS.md](AGENTS.md) has the rules of the repository.

## License

Apache-2.0.
