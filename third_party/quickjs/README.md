# QuickJS-ng

Vendored source of the JavaScript engine. The files are copied unchanged.

| Item | Value |
|---|---|
| Project | <https://github.com/quickjs-ng/quickjs> |
| Release | v0.18.0 |
| Archive | `quickjs-amalgam.zip` of the release |
| SHA-256 of the archive | `6c05066a6b62b483e2ba0f83d7a16688c6958182b214bfd693529434cef84a9e` |
| Licence | MIT, see [LICENSE](LICENSE) (from the source archive of the release) |

| File | Content |
|---|---|
| `quickjs-amalgam.c` | The engine as one source file. The part for the `std` and `os` modules is compiled only with `QJS_BUILD_LIBC`, which the plugin does not define |
| `quickjs.h` | The interface of the engine |

## Update

1. Download `quickjs-amalgam.zip` of the new release and verify it.
2. Replace `quickjs-amalgam.c` and `quickjs.h`; replace `LICENSE` from the
   source archive.
3. Set the release and the checksum in the table above.
4. Build the plugin and run the suite `lang_js`.
