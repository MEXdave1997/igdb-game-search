# Game Search

A fast, asynchronous desktop application for searching the [IGDB](https://www.igdb.com/) database, built with **C11** and **Raylib**

<!-- Insert image here -->
![Game Search Screenshot](docs/screenshot_1.png)

## Features

- **Asynchronous API fetching**: Queries to IGDB and image downloads happen on background threads, keeping the UI at a smooth 60 FPS.
- **Dynamic Filtering**: Toggle between relevance-based text search and structured rating/year filters.
- **Async Image Loading**: Cover art is downloaded and cached in the background using `libcurl` and loaded onto the GPU as textures.
- **Pagination**: Navigate through results without cluttering the UI.
- **Cross-platform**: Builds on macOS, Linux, and Windows.

## Architecture

The application is highly modular. The linker enforces the dependency graph, meaning modules only expose what is strictly necessary.

- **`platform/`**: A thin abstraction over OS-level threading (pthreads / Win32), timing, and opening URLs.
- **`app/`**: Core data models (`app_model`) and the thread-safe state queue (`app_state`) that bridges the UI and Worker.
- **`worker/`**: Owns the `igdb-c` library. Parses Apicalypse queries and converts raw JSON into the `app` model.
- **`covers/`**: Owns a separate background thread that downloads cover images via `libcurl` and queues them for GPU upload.
- **`ui/`**: Owns all Raylib/OpenGL calls. It never touches IGDB or the network directly.

## Requirements

- **CMake** 3.20+
- **C11 Compiler** (Clang, GCC, or MSVC)
- **libcurl** development headers
- **Raylib** (fetched automatically via CMake FetchContent)

## Building and Running

### 1. Credentials
You need a Twitch application (Client Type: Confidential) to use the IGDB API. Register one at [dev.twitch.tv](https://dev.twitch.tv/console/apps).

Copy the example environment file and fill in your credentials:
```bash
cp .env.example .env
```
#### Edit .env and add your IGDB_CLIENT_ID and IGDB_CLIENT_SECRET

### 2. Build
```bash
git clone --recursive https://github.com/MEXdave1997/igdb-game-search
cd igdb-game-search

# Configure (use -DUSE_SANITIZERS=ON if you want to debug with ASan)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release

# Build
cmake --build build -j
```

### 3. Run
```bash
./build/bin/game-search
```

## Development

### Dependency Rules
To keep the project modular, the dependency graph is strictly enforced by CMake targets. If you violate these rules, the linker will throw an error:

| Module | May depend on | Must NOT depend on |
|--------|---------------|--------------------|
| `platform` | *Nothing* | Everything |
| `app` | `platform` | `raylib`, `igdb`, `worker`, `ui`, `covers` |
| `worker` | `platform`, `app`, `igdb` | `raylib`, `ui`, `covers` |
| `ui` | `platform`, `app`, `covers`, `raylib` | `worker`, `igdb` |
| `covers` | `platform`, `app`, `raylib`, `libcurl` | `worker`, `igdb` |
| `main` | `ui`, `worker`, `app` | `igdb`, `raylib `, `covers` directly |

### Debugging with AddressSanitizer
Memory bugs in concurrent C code are notoriously hard to trace. If you are extending the app, it is highly recommended building with ASan:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DUSE_SANITIZERS=ON
cmake --build build -j
./build/bin/game-search
```

This will catch user-after-frees, double-frees, and memory leaks, printing a full stack trace to the terminal if any are found.

### IDE/LSP Support
If you use `clangd`, generate the compilation database by configuring with `-DCMAKE_EXPORT_COMPILE_COMMANDS=ON`, then symlink it to the root:

```bash
cmake -S . -B build -DCMAKE_EXPORT_COMPILE_COMMANDS-ON
ln -sf build/compile_commands.json compile_commands.json
```

## Libraries Used
* [Raylib](https://github.com/raysan5/raylib): Simple, portable UI and graphics rendering.
* [igdb-c](https://github.com/MEXdave1997/igdb-c): A minimal C11 client for the IGDB v4 API (included as a git submodule).
* [cJSON](https://github.com/DaveGamble/cJSON): Ultralightweight JSON parser (vendored inside `igdb-c`).
* [libcurl](https://curl.se/libcurl/): For HTTPS requests and image downloading.

## License 
This project is licensed under the MIT License. See the `LICENSE` file for details.
