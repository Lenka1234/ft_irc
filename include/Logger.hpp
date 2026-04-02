#pragma once

#include <iostream>

#define LOG_ENABLED 1

#if LOG_ENABLED

#define LOG(x) \
    do { std::cout << x;} while (0)

#else

#define LOG(x) \
    do {} while (0)

#endif
