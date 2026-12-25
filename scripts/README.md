# Native MySQL client checks

Run these commands from a TarsCpp checkout with Git, Python 3.9+ and a signed-in GitHub CLI (`gh auth status`). The `origin` remote must point to a GitHub repository that allows branch pushes and Actions runs.

```sh
./scripts/test-windows.sh
./scripts/test-linux.sh
./scripts/test-macos.sh
./scripts/test-all.sh
```

The launcher **publishes the current committed HEAD** to a unique temporary branch on origin under `codex/verify-<platform>/`. Review the commits before running it. It never pushes uncommitted changes or updates master. It follows the run by commit and branch, then removes the temporary branch if the remote still points to that commit. If discovery fails, inspect the retained branch in GitHub Actions. Tests run on GitHub-hosted machines. No local Windows VM or Wine installation is required.

For a previous run, pass `--run-id NUMBER` to collect results without pushing. Downloads resume from completed ranges in the same output directory and are checked against the GitHub artifact SHA-256 before extraction. Pass `--logs-only` to skip downloading the SDK and XML. Set `--output DIR` to override `build/native-results/<run-id>/<attempt>/`'s parent directory. The launcher exits nonzero for failed, missing, or skipped requested checks. Results include a JSON summary and per-platform job logs. Artifacts are retained on GitHub for five days.

The dedicated workflow builds the Release SDK with MySQL and TLS enabled and compiles a separate application against the installation. Linux and macOS check static linking and the MySQL client version. Windows uses Visual Studio 2022 x64 and checks both static and shared TarsCpp libraries against the static MySQL C API. It also starts a disposable MySQL instance on loopback and verifies an encrypted query with a temporary account. Run this workflow on fresh hosted runners only. These checks cover the MySQL integration, not the full RPC or utility test suites.
