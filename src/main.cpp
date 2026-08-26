#include "bencode/value.hpp"
#include "log/logger.hpp"

int main()
{
  Logger::getInstance().init(LOG_DESTINATION::CONSOLE, "gigaflex");
  Logger::info("GOOOOOOOOOOOAAAAALLLLLLLLLLLL");
  BencodeValue a;
}
