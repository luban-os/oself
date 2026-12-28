# AGENTS.md

`luban-os/oself` implements [openself](https://github.com/openlifa/openself) and nothing else ([README.md](README.md)).

- **It holds no key and touches no system.** No file, no clock, no random number: whoever calls says what time it is,
  where the seed comes from, and signs through `Signer`.
- **It says why.** What is not taken is a `Fault` of openself, never a bare no; that an author is not known is not that
  the statement is bad.
- **What it writes others take.** `signed_by` reads what it wrote before it gives it out.
- A rule of the format is changed in openself first, with its vectors, and then here.
- One way only: `crypto` < `statement` < `keys` < `card`; `statement` < `self`.

## Code

- C++23 modules, `import std;`. **A module is one `.cppm`**: the exported interface first, then `module :private;` with
  every implementation. Before the fragment: no preprocessor directive, unnamed namespace, namespace-scope `static` or
  using directive. No platform code.
- What can fail returns `std::expected`. What decides is a function of what it is given, time as well.
- Types are `PascalCase`, functions and variables `snake_case`, constants `kName`, members end in `_`. A comment states
  why, not what the next line does.
- Dependencies are the standards and general libraries `tools/allowed.txt` lists; a C library comes by `mcpplibs.mwrap`.

## Tests, documents, changes

- Tests are mcpplibs.mtest programs (`tests/unit`); a case names the requirement of `tests/ledgers/` it meets with
  `clause{"ID"}`. One image for each processor is built once and runs on Linux, macOS and Windows.
- The README has at most 50 lines, and states what is implemented.
- Every change is a pull request; commits are `<type>: <description>`, English, without attribution lines.
  `python3 -I tools/lint.py` checks what can be checked; the file is the same in the repositories of luban-os.
