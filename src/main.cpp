#include <iostream>
#include "cli/engine.hpp"

// неймспейсы везде надо сделать

int main()
{
  CLIEngine engine;
  engine.run(std::cin, std::cout);
}
