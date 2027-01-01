# Vitte advanced math lesson project

This project was created by `vitte init` with Vitte `2.1_01.2026`. Its
`vitte.toml` is the compiler-generated manifest. The registry release of Math
is currently `0.1.0` and declares compatibility with `1.0_12.2026`; the actual
`vitte install math` command rejects it for this compiler version. The lesson
shows that real diagnostic.

For source-level examples only, the repository's Math sources can be resolved
with the supported module path environment variable. From the repository root:

```sh
export VITTE_PACKAGE_PATH="$PWD/package"
./.bin/vitte check courses/advanced-math/lesson-01/project/vitte-advanced-math/src/main.vit
./.bin/vitte run courses/advanced-math/lesson-01/project/vitte-advanced-math/src/main.vit
```

This source path is not a registry installation and does not add a dependency
or lockfile entry to this project. The installed Math archive and its registry
digest are checked separately in the lesson audit.
