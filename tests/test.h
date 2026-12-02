/*
 * test.h - minimalistický testovací framework (bez závislostí).
 *
 *   TEST(name) { CHECK(x); CHECK_EQ(a, b); CHECK_STR(s, "..."); }
 *   RUN(name);   - v sadě testů
 *
 * Neúspěšná kontrola vypíše soubor, řádek a obě hodnoty a test pokračuje,
 * aby bylo vidět všechny rozdíly najednou.
 */
#ifndef TEST_H
#define TEST_H

#include <stdbool.h>

void test_fail(const char *file, int line, const char *expr);
void test_fail_eq(const char *file, int line, const char *a_expr, const char *b_expr, long long a,
                  long long b);
void test_fail_str(const char *file, int line, const char *a_expr, const char *a, const char *b);
void test_run(const char *name, void (*fn)(void));
bool test_streq(const char *a, const char *b);

#define TEST(name) static void name(void)
#define RUN(name)  test_run(#name, name)

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            test_fail(__FILE__, __LINE__, #cond);                                                  \
        }                                                                                          \
    } while (0)

#define CHECK_EQ(a, b)                                                                             \
    do {                                                                                           \
        const long long a_ = (long long)(a);                                                       \
        const long long b_ = (long long)(b);                                                       \
        if (a_ != b_) {                                                                            \
            test_fail_eq(__FILE__, __LINE__, #a, #b, a_, b_);                                      \
        }                                                                                          \
    } while (0)

#define CHECK_STR(a, b)                                                                            \
    do {                                                                                           \
        if (!test_streq((a), (b))) {                                                               \
            test_fail_str(__FILE__, __LINE__, #a, (a), (b));                                       \
        }                                                                                          \
    } while (0)

#endif
