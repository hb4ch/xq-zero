#pragma once

#include <iostream>

namespace xqtest {

inline int& checks() {
    static int n = 0;
    return n;
}

inline int& failures() {
    static int n = 0;
    return n;
}

inline void check(bool ok, const char* expr, const char* file, int line) {
    ++checks();
    if (!ok) {
        ++failures();
        std::cerr << file << ':' << line << ": CHECK failed: " << expr << '\n';
    }
}

template <typename A, typename B>
void check_eq(const A& a, const B& b, const char* ea, const char* eb,
              const char* file, int line) {
    ++checks();
    if (!(a == b)) {
        ++failures();
        std::cerr << file << ':' << line << ": CHECK_EQ failed: " << ea
                  << " == " << eb << '\n';
    }
}

inline int finish(const char* name) {
    std::cout << name << ": " << checks() << " checks, " << failures()
              << " failure(s)\n";
    return failures() == 0 ? 0 : 1;
}

}  // namespace xqtest

#define CHECK(expr) \
    ::xqtest::check(static_cast<bool>(expr), #expr, __FILE__, __LINE__)
#define CHECK_EQ(a, b) \
    ::xqtest::check_eq((a), (b), #a, #b, __FILE__, __LINE__)
