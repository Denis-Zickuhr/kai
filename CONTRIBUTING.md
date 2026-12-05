# Contributing to Kai

Thanks for helping. Read [`docs/philosophy.md`](docs/philosophy.md) first: it
says what Kai is and is not, and settles most "should we add X?" questions.
If a change conflicts with it, open an issue before writing code.

## Branches and releases

- `main` — the only release branch. Pull requests target `main`; work on a
  `feat/…` or `fix/…` branch.
- Tags `vX.Y.Z` on `main` are stable releases and tags `vX.Y.Z-beta.N` on
  `main` are pre-releases. The maintainer publishes them with the **Publish
  release** command of [`kai.yml`](kai.yml). There is no CI: run the tests
  before opening a pull request.
- After a stable `vX.Y.Z`, `main` moves to the next minor
  (`X.(Y+1).0-beta.1`).
- The old `beta` branch was merged into `main` for 1.0.0 and is no longer used.

## Building and testing

```bash
./build.sh            # app only → build/bin/kai
./build.sh tests      # app + tests → build-dev/
ctest --test-dir build-dev --output-on-failure
```

The build must have no warnings (`-Wall -Wextra`). Run tests with Kai closed:
the CLI client test talks to a running instance.

## Rules

- C++20, Qt 6. Never block the GUI thread; `core/` and `engine/` don't depend
  on `ui/`.
- Write the test with the change. A bug fix needs a test that fails on the old
  code.
- Every user-facing string goes through `utils::tr("key")`, with the key in
  both `assets/i18n/en.json` and `pt.json` (`test_i18n_sync` checks it).
- Border radii use the design tokens, never hardcoded pixels.
- Short UI text. Explanations belong in `docs/`.
- More detail in [`AGENTS.md`](AGENTS.md).

## Authorship

Commits carry the real author only. Do not add `Co-Authored-By:` trailers or
"generated with" lines for AI tools; AI tools are not authors. By contributing
you agree your work is licensed under the [Apache License 2.0](LICENSE).
