---
name: clang-format
description: 'Format modified C++ source files using clang-format before committing or pushing code. Use whenever preparing to commit, push, or format C++ code in the repository.'
user-invocable: true
---

# Clang Format

Use this skill when preparing to commit, push, or format C++ code in this repository.

## Required Behavior

1. **Format modified files and verify CI compliance**:
   - Run `ninja -C build format-fix` (which uses LLVM 22 `clang-format`) or `clang-format-22 -i <file>` on each modified C++ file (`.cc`, `.cppm`, `.h`, `.hpp`) — avoid plain `clang-format` if a system wrapper resolves to a non-22 version.
   - Verify with `ninja -C build format` and `git diff` (the exact check enforced by CI).
2. Ensure the project builds (`cmake --build build`) and tests pass (`(cd build && ctest)`) after formatting.

