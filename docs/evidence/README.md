# Retained verification evidence

These are the current interface's logs and retained screenshots. Full context and limitations are in
[TESTING.md](../TESTING.md).

| File | Meaning |
|---|---|
| `controller-tests.txt` | Current regular controller run: 35 entries passed; opt-in large-file case run separately |
| `qml-tests.txt` | Current rendered-QML run: 11 entries passed, including both Enter keys, folder drafts, selection removal, and a 400-file import |
| `package-smoke.txt` | Current canonical package: native startup and CLI round-trip |
| `installer-tests.txt` | Offline installer build guards, runtime policy checks, native install/reinstall/uninstall, and remaining clean-PC limits |
| `corpus.txt` | Eight corpus files: byte equality, independent decoding, SHA-256 |
| `core-sandbox.txt` | 38 groups passed before hard-link creation was denied; full run incomplete |
| `core-baseline.txt` | Current unrestricted core baseline: all 39 groups passed |
| `controller-large-file.txt` | Current 500 MiB controller acceptance run; not a native-rendering benchmark |
| `native.png` | Actual native Windows empty-window rendering |
| `processing.png` | Actual animated processing test with the 64 MiB fixture |
| `results.png` | Completed-details layout with seeded presentation values, not measured metrics |

The dated, duplicate intermediate UI evidence was removed from the repository
during cleanup. New logs are generated in the build directory; retain only evidence
that supports a documented verification claim.
