#include <iostream>
#include "cli/engine.hpp"

int main()
{
  CLIEngine engine;
  engine.run(std::cin, std::cout);
}
