#pragma once
// Mini-harness de testes headless (sem dependencias externas).
#include <cstdio>
#include <cstdlib>

static int g_checks = 0, g_failed = 0;
#define CHECK(cond)                                                                   \
    do {                                                                              \
        ++g_checks;                                                                   \
        if (!(cond)) { ++g_failed; std::printf("  FALHOU %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)
#define CHECK_MSG(cond, ...)                                                          \
    do {                                                                              \
        ++g_checks;                                                                   \
        if (!(cond)) { ++g_failed; std::printf("  FALHOU %s:%d: %s -> ", __FILE__, __LINE__, #cond); std::printf(__VA_ARGS__); std::printf("\n"); } \
    } while (0)
#define TEST_MAIN_END(name)                                                           \
    std::printf("[%s] %d checagens, %d falhas\n", name, g_checks, g_failed);          \
    return g_failed == 0 ? 0 : 1
