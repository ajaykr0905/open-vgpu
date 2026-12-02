# Contributing to nodus-gpu

Thank you for contributing to **nodus-gpu** (open-source GPU virtualization and local orchestration by Nodus Compute).

## Local Development

```sh
git clone https://github.com/nodus-compute/nodus-gpu.git
cd nodus-gpu
PYTHONPATH=src python3 -m unittest discover -s tests -v
```

## Pull Requests

1. Open an issue before large architectural changes.
2. Keep the open-source core dependency-free (Python 3.11+ standard library only).
3. Run the affected test suite (`python3 tools/affected_tests.py` or full `unittest discover`) before pushing.
4. Do not commit secrets, credentials, or host-specific paths.
