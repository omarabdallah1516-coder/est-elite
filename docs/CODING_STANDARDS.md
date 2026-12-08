# Coding standards

## Language and style

- C++20. Formatting by `.clang-format` (Google base, 4-space indent, 100 columns).
- Static analysis profile in `.clang-tidy`.
- Warnings are errors in every build (`EST_WARNINGS_AS_ERRORS=ON`). Do not silence a
  warning without a comment explaining why.
- Names: `snake_case` for functions and variables, `PascalCase` for types,
  `kPascalCase` for constants, namespaces `est::<module>`.

## Correctness rules

- Units in names when not obvious: `x_mm`, `delay_us`, `temperature_c`.
- Scores are integer tenths in storage and in comparisons.
- Errors are exceptions with context, or explicit `std::optional`/result types.
  No silent defaults, no swallowed errors, no clamping that hides bad measurements.
- No random or synthetic data outside `SIMULATION` or `TEST_FIXTURE` code paths.
- Every rule value cites its source; unverified values are marked as such.

## Tests

- Every module has unit tests; every bug fix adds a regression test.
- Tests must fail when the rule they protect is removed (check this for integrity rules).
- A feature is "verified" only when a test or a recorded hardware measurement shows it.

## Database

- Never edit an applied migration; add a new one.
- Keep each migration under 16,000 bytes (MSVC string-literal limit; enforced by CMake).
- Write timestamps with `est::core::to_iso8601` only.

## Commits

- Small, focused commits with a message that says what and why.
- `main` must always build and pass tests.
