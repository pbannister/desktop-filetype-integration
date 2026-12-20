# File Clue Samples and Limits — verified 2026-12-20

Input to the `TODO.md` item "test the clues against real downloaded files".
The samples live under `dataflow.in/fixtures/` and are representative of the
downloaded formats rather than personal downloads.
`tests/16-file-clues-samples.sh` checks the identification results and
`tests/17-file-clue-limits.sh` checks the bounds and safety properties.

## Extensionless and renamed samples

| Format | Fixture | libmagic | Identified type | Clue evidence | Result |
| --- | --- | --- | --- | --- | --- |
| Office (Word) | `sample-office-extensionless` | OOXML Word | Word document | Container clue `container:word` when the bytes are generic | True positive; libmagic already names the type |
| Office (Word) | `sample-office-renamed.bin` | OOXML Word | Word document | Same container clue on generic bytes | True positive; the conflicting `.bin` name is reported and the bytes win |
| Ebook (EPUB) | `sample-ebook-extensionless` | EPUB | `application/epub+zip` | Container clue `container:epub` on generic bytes | True positive |
| Ebook (EPUB) | `sample-ebook-renamed.dat` | EPUB | `application/epub+zip` | Container clue `container:epub` on generic bytes | True positive; unknown extension supplies no competing type |
| Archive (ZIP) | `sample-archive-extensionless` | ZIP | `application/zip` | No container clue | Correct generic result; no false clue |
| Archive (ZIP) | `sample-archive-renamed.bin` | ZIP | `application/octet-stream` | No container clue | Recorded false negative: `.bin` names a generic binary and wins over the generic ZIP magic; use `--json` to see the ZIP witness |
| Archive (tar.gz) | `sample-archive-tar-extensionless` | gzip | `application/gzip` | No container clue | Recorded false negative: without `.tar.gz` the inner tar is not separated from the gzip stream |
| Script (Python) | `sample-script` | Python script | `text/x-python` | Shebang `shebang:python` | True positive; clue explains the interpreter |
| Script (Python) | `sample-script-renamed.bin` | Python script | `text/x-python` | Shebang `shebang:python` | True positive; the `.bin` conflict is reported and the bytes win |
| Script (shell) | `sample-shell-script` | Shell script | `application/x-shellscript` | Shebang `shebang:shell` | True positive |
| AppImage | `sample-appimage` | ELF shared object | `application/vnd.appimage` | Signature `signature:appimage` | True positive; the bundle type supersedes the ELF base type |
| AppImage | `sample-appimage-renamed.bin` | ELF shared object | `application/vnd.appimage` | Signature `signature:appimage` | True positive; no conflict with the renamed suffix |
| Office look-alike | `sample-office-lookalike.bin` | Word (libmagic guess) | Word document | No container clue | Recorded libmagic false positive: a ZIP with only a `word/` member is guessed as Word; the container clue now requires `[Content_Types].xml` and does not add to that guess |

## Bounds and safety

| Check | Result |
| --- | --- |
| Container clue reads no more than 512 header bytes, a bounded EOCD tail, at most 2,000 ZIP members, and at most 256 bytes of the `mimetype` member | Bounded in `sources/clues/file_clues.cpp` |
| ZIP file above `MAX_CONTAINER_BYTES` (64 MiB) | Skipped after one `stat`; a 256 MiB sparse file is not read |
| ZIP with more than 2,000 members, including one with recognizable `mimetype` and `word/` members | Skipped before `ZipFile` loads the central directory |
| Truncated EOCD, truncated local header, truncated valid ZIP, and non-ZIP bytes | Rejected without an exception; generic content remains a finding |
| Hostile member names (`../`, absolute paths, backslashes) | Never extracted; no sentinel file is created |
| Member containing a shell command with a marker path | Never executed; the marker is not created |
| Compressed `mimetype` bomb (8 MiB declared, small compressed) | Refused by the declared-size check before decompression |
| Source check | `sources/clues/file_clues.cpp` and `sources/util/zip_reader.cpp` contain no process launcher and never write extracted files |
