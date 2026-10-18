# Retained verification evidence

These are the current interface's logs and screenshots, plus explicitly labelled
core and large-file baselines. Full context and limitations are in
[TESTING.md](../TESTING.md).

| File | Meaning |
|---|---|
| `controller-tests.txt` | Latest regular controller run: 28 entries passed, including restoration naming; optional large-file case skipped |
| `qml-tests.txt` | Latest rendered-QML run: 7 entries passed, including PDF restoration through the window and animated cancellation |
| `package-smoke.txt` | Current canonical package: native startup and CLI round-trip |
| `corpus.txt` | Eight corpus files: byte equality, independent decoding, SHA-256 |
| `core-sandbox.txt` | 37 groups passed before hard-link creation was denied; full run incomplete |
| `core-baseline.txt` | Earlier unrestricted baseline: all 38 groups passed |
| `controller-large-file.txt` | Earlier 500 MiB controller acceptance run; not a native-rendering benchmark |
| `native.png` | Actual native Windows empty-window rendering |
| `processing.png` | Actual animated processing test with the 64 MiB fixture |
| `results.png` | Completed-details layout with seeded presentation values, not measured metrics |

The dated, duplicate intermediate UI evidence was removed from the repository
during cleanup. New logs are generated in the build directory; retain only evidence
that supports a documented verification claim.
