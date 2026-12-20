# TODO

## Open

No open TODO items.

## Recently Completed

* [x] create the C++17 implementation of GNOME File Type Integration (2026-12-20):
    * [x] port the MIME index, clues, identifier, desktop discovery, catalog and ranking, project context, launcher, About history, handler integration, CLI, and GTK4 chooser into `sources/` as C++17 with no Python implementation files;
    * [x] embed the curated application catalog and implement catalog validation, stats, search, show, export, and the Flathub/Debian enrichment commands in C++;
    * [x] add sandboxed shell tests, C++ unit tests, and Xvfb chooser checks under `tests/`;
    * [x] add CMake build rules with `-Wall -Wextra -Wpedantic -Werror`, install/release scripts, site state, and documentation for the C++ project.
