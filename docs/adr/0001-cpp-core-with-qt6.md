# ADR 0001: C++20 core with a Qt 6 / QML desktop

Date: 2026-12-08. Status: accepted.

**Context.** The system needs exact, testable calculations, low-latency hardware I/O and a
professional desktop UI on Windows, with Linux later. The earlier prototype used Python
and PyQt5 (Qt 5 is end-of-life).

**Decision.** Pure C++20 libraries for all calculations and data; Qt 6 with QML for the UI;
CMake and vcpkg for builds. Python only for offline analysis.

**Consequences.** One language from solver to UI and native performance. More code than a
Python app; mitigated by strict module boundaries and tests. A Rust core was rejected for
now because the Qt bridge adds build complexity.
