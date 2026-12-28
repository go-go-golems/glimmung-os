# The mathematics of musl 1.2.5

`sin`, `pow`, `floor` and the other functions for numbers with fractions, under
the MIT licence (`COPYRIGHT`), unchanged. QuickJS calls them.

They come from `src/math` and `src/internal` of
<https://musl.libc.org/releases/musl-1.2.5.tar.gz>, by way of the earlier project.
Only the files that the program `js` needs are here. The names with `__` and those
with `_data` are parts of the others.

The headers that they include are in `runtimes/quickjs/include/`. `build.sh`
checks the files with `SHA256SUMS` and compiles them together with
`vendor/quickjs/`.
