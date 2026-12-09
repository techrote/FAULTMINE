# Windows physical path correction

Experimental / Draft / HOLD. The f86a118 qualification failed after the complete
8631-file extracted inventory passed: the next canonical source lookup used an
absolute path of exactly260 characters. The failed run remains recorded in
windows-f86-packaging-negative.json. Its package was not promoted.

The correction introduces filesystem_path at the physical IO boundary. On
Windows it resolves ordinary logical paths to absolute normalized extended
Unicode drive or UNC paths, without changing machine registry settings. It
rejects device namespaces, embedded nulls and the32767-character ceiling.
POSIX paths retain their prior behavior. Canonical score, genome, entropy,
project and pixel serialization is unchanged. Logical source paths are retained
in LoadedSource and native ScoreBundle records.

The five CLI output/source boundaries, shared score and manual-parent bundles,
generated-source ledger inspection, exact score review export, native WIC entry
and native project text streams use the physical adapter. Existing source
identity, symlink, provenance, output lease and bounded-allocation checks remain
in place. The existing external decoder laboratory remains separate.

The next exact-source Windows qualification includes all five real CLI tools
under ordinary unprefixed Unicode paths beyond350 characters, short/long
canonical byte comparisons, read-only replay and changed-source rejection.
Native score tests perform the complete score/source-ledger/WIC/project-text/
manual-continuation/export workflow at the same long logical path scope and
check that returned provenance remains logical. The fresh extraction path from
the failed gate is retained; it is not shortened to obtain a pass. The package
also invokes the shipped inventory program through Windows PowerShell itself,
in addition to the hosted PowerShell Core test.

Local parent qualification before publication: strict C++20 syntax checking with
-Wall -Wextra -Wpedantic -Werror passed for the portable IO and CLI changes;
Python AST and workflow YAML parsing passed. These checks do not establish
Windows runtime success. The resulting CI run, downloaded artifact and its
external qualification receipt are the authority for that result.

Microsoft platform reference:
https://learn.microsoft.com/en-us/windows/win32/fileio/maximum-file-path-limitation
