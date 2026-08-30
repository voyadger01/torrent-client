#include "engine.hpp"
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <limits>
#include "torrent/exception.hpp"
#include "torrent/torrent_file.hpp"

CLIEngine::CLIEngine() noexcept:
  parser()
{
  registerCommands();
}

void CLIEngine::registerCommands() noexcept
{
  commands_["info"] = [this](auto &in, auto &out) {
    cmdInfo(in, out);
  };
  commands_["help"] = [this](auto &in, auto &out) {
    cmdHelp(in, out);
  };
}

void CLIEngine::run(std::istream &in, std::ostream &out)
{
  std::string cmd;
  while (in >> cmd) {
    try {
      commands_.at(cmd)(in, out);
    } catch (const std::out_of_range &) {
      out << "<INVALID COMMAND>\n";
      in.ignore(std::numeric_limits< std::streamsize >::max(), '\n');
    } catch (const std::exception &e) {
      out << "EXCEPTION: " << e.what();
      in.ignore(std::numeric_limits< std::streamsize >::max(), '\n');
    }
  }
}

void CLIEngine::cmdInfo(std::istream &in, std::ostream &out)
{
  std::string filename;
  in >> filename;
  TorrentParser parser;
  TorrentFile file = parser.parseFromFile(filename);
  out << "\nTorrent file: " << filename << "\n\n";
  out << "Name: " << file.getName() << "\n";
  out << "Size: " << file.getSizeStr() << " (" << file.getTotalLength() << " bytes)\n";
  out << "Piece length: " << file.getPieceLengthStr() << " (" << file.getPieceLength() << " bytes)\n";
  out << "Pieces: " << file.getPiecesArray().size() << "\n";
  out << "Info hash: " << file.getInfoHash() << "\n\n";
  out << "Announce: " << file.getAnnounce() << "\n";
  auto announceList = file.getAnnounceList();
  if (!announceList.empty()) {
    out << "Announce list:\n";
    for (size_t i = 0; i < announceList.size(); ++i) {
      out << "  " << (i + 1) << ". " << announceList[i] << "\n";
    }
  }
  out << "\n";
  if (!file.getCreator().empty()) {
    out << "Creator: " << file.getCreator() << "\n";
  }
  if (!file.getComment().empty()) {
    out << "Comment: " << file.getComment() << "\n";
  }
  if (!file.getEncoding().empty()) {
    out << "Encoding: " << file.getEncoding() << "\n";
  }
  auto creationDate = file.getCreationDate();
  if (creationDate > 0) {
    out << "Creation date: " << file.getCreationDateStr() << '\n';
  }

  if (file.isMultiFile()) {
    auto files = file.getFiles();
    out << "Files (" << files.size() << "):\n";
    for (size_t i = 0; i < files.size(); ++i) {
      const auto &fileInfo = files[i];
      out << "  " << (i + 1) << ". " << fileInfo.getPathString() << " (" << fileInfo.getFileSize() << ")\n";
    }
  }
  out << "\n";
}
void CLIEngine::cmdHelp(std::istream &, std::ostream &out)
{
  out << "Available commands: \n"
         "help - prints all commands\n"
         "info <filename> - prints info section of torrent file\n"; // жалко выглядит((
}
