#pragma once

#include <cstdio>
#include <cstdlib>

#define CHECK(condition)                                                                 \
    do {                                                                                 \
        if (!(condition)) {                                                              \
            std::fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); \
            std::exit(1);                                                                \
        }                                                                                \
    } while (false)

#define CHECK_THROWS(type, expression)                                                   \
    do {                                                                                 \
        bool caught = false;                                                             \
        try {                                                                            \
            (void)(expression);                                                          \
        } catch (const type&) {                                                          \
            caught = true;                                                               \
        }                                                                                \
        CHECK(caught && #type);                                                          \
    } while (false)
