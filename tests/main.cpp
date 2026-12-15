#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>
#include "inputs.hpp"

int main(int argc, char** argv)
{
    std::vector<const char*> options{argv[0]};
    for (int index = 1; index < argc; ++index) {
        if (argv[index][0] == '-')
            options.push_back(argv[index]);
        else
            testFiles.push_back(argv[index]);
    }
    doctest::Context context(static_cast<int>(options.size()), options.data());
    if (testFiles.empty())
        context.addFilter("test-case-exclude", "External*");
    return context.run();
}
