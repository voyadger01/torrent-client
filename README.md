# torrent-client

A small C++20 BitTorrent client with a command-line interface, bencode parsing,
tracker requests, peer-wire messaging, piece verification, multi-file output,
and resumable download state.

## Build

Dependencies: CMake 3.30+, a C++20 compiler, OpenSSL, Boost (filesystem and
unit-test-framework components), and the cpp-httplib development package (headers and library where provided).

```sh
cmake -S . -B build -DBUILD_TESTS=ON
cmake --build build -j
ctest --test-dir build --output-on-failure
```

## Commands

```sh
./build/torrent-client info path/to/file.torrent
./build/torrent-client validate path/to/file.torrent
./build/torrent-client files path/to/file.torrent
./build/torrent-client download path/to/file.torrent --download-dir ./downloads --max-peers 20
```

The client stores resume metadata alongside the torrent as `<torrent>.state`.
Completed pieces are re-read and SHA-1 checked before being trusted on restart;
partial block payloads are not persisted and are downloaded again. Multi-file
torrents are placed inside a directory named after the torrent.

## Tests

Unit tests cover strict bencode input validation, torrent metadata and path
validation, peer-aware block selection, block retry and piece hash verification,
resume-state verification, and writes that cross multi-file boundaries.
